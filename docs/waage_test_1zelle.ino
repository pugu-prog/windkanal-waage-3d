// Windkanal-Waage, Prototyp mit 1 Zelle: ESP32-S3-DevKitC-1 + NAU7802 + 1-kg-Zelle
// Bibliothek (Bibliotheksverwalter): "Adafruit NAU7802 Library" 1.0.8 (mit Adafruit BusIO)
// Serieller Monitor: 115200 Baud, Zeilenende "Neue Zeile".  Hilfe: h
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_NAU7802.h>

const int PIN_SDA = 8;
const int PIN_SCL = 9;
const int FENSTER = 20;      // gleitender Mittelwert: 20 Werte = ca. 2 s bei 10 SPS
const int N_JOB = 50;        // Tara / Kalibrieren: 50 Werte = ca. 5 s
const int N_STAT = 600;      // Statistik: 600 Werte = ca. 60 s

Adafruit_NAU7802 nau;
Preferences speicher;

int32_t ring[FENSTER];
int ringPos = 0, ringN = 0;
double nullwert = 0;         // Tara in Counts
double faktor = 0;           // Counts pro Gramm, 0 = nicht kalibriert
bool ausgabe = true;
unsigned long letzterWert = 0, letzteMeldung = 0;

enum Job { KEIN, TARA, KALIB, STAT };
Job job = KEIN;
int jobN = 0, jobSoll = 0;
double jobMittel = 0, jobM2 = 0, kalibMasse = 0;
int32_t jobMin = 0, jobMax = 0;
String zeile;

String zahl(double x, int stellen) {       // Dezimalkomma (Excel)
  String s = String(x, stellen);
  s.replace(".", ",");
  return s;
}

void werteVerwerfen(int n) {
  unsigned long start = millis();
  while (n > 0 && millis() - start < 5000) {
    if (nau.available()) { nau.read(); n--; }
    delay(1);
  }
}

void hilfe() {
  Serial.println("# t         Tara (Zelle unbelastet lassen)");
  Serial.println("# k 200,0   Kalibrieren mit aufgelegter Masse in g (vorher Tara)");
  Serial.println("# f 2147    Kalibrierfaktor in Counts/g von Hand setzen");
  Serial.println("# s         Statistik ueber 60 s (Rauschen)");
  Serial.println("# a         laufende Ausgabe an/aus");
  Serial.println("# i         Einstellungen anzeigen");
}

void info() {
  Serial.println("# Nullwert: " + zahl(nullwert, 1) + " Counts, Faktor: " + zahl(faktor, 2) + " Counts/g");
  Serial.println("zeit_s;roh;mittel;streuung_counts;masse_g;masse_mittel_g");
}

void starteJob(Job j, int n) {
  job = j; jobN = 0; jobSoll = n; jobMittel = 0; jobM2 = 0;
  Serial.println("# Messe " + String(n) + " Werte, nichts beruehren ...");
}

void befehl(String s) {
  s.trim();
  if (s.length() == 0) return;
  char c = s.charAt(0);
  String arg = s.substring(1);
  arg.trim();
  arg.replace(",", ".");
  double x = arg.toFloat();
  if (job != KEIN) { Serial.println("# Bitte warten, Messung laeuft."); return; }
  if (c == 't') starteJob(TARA, N_JOB);
  else if (c == 'k') {
    if (x <= 0) { Serial.println("# Masse fehlt, z. B.: k 200,0"); return; }
    kalibMasse = x; starteJob(KALIB, N_JOB);
  } else if (c == 'f') {
    if (x == 0) { Serial.println("# Faktor fehlt, z. B.: f 2147"); return; }
    faktor = x; speicher.putDouble("faktor", faktor); info();
  } else if (c == 's') starteJob(STAT, N_STAT);
  else if (c == 'a') ausgabe = !ausgabe;
  else if (c == 'i') info();
  else hilfe();
}

void jobWert(int32_t roh) {              // Welford: Mittelwert und Streuung
  if (jobN == 0) { jobMin = roh; jobMax = roh; }
  if (roh < jobMin) jobMin = roh;
  if (roh > jobMax) jobMax = roh;
  jobN++;
  double d = roh - jobMittel;
  jobMittel += d / jobN;
  jobM2 += d * (roh - jobMittel);
  if (jobN < jobSoll) return;

  double sd = sqrt(jobM2 / (jobN - 1));
  if (job == TARA) {
    nullwert = jobMittel;
    Serial.println("# Tara fertig. Nullwert " + zahl(nullwert, 1) + ", Streuung " + zahl(sd, 1) + " Counts");
  } else if (job == KALIB) {
    double neu = (jobMittel - nullwert) / kalibMasse;
    if (fabs(neu) < 100) {
      Serial.println("# FEHLER: Signal zu klein. Masse aufgelegt? Verdrahtung? Faktor bleibt.");
    } else {
      faktor = neu;
      speicher.putDouble("faktor", faktor);
      Serial.println("# Faktor " + zahl(faktor, 2) + " Counts/g (gespeichert)");
      if (fabs(faktor) < 1500 || fabs(faktor) > 3000)
        Serial.println("# Hinweis: erwartet ca. 2150 bei 1-kg-Zelle mit 1 mV/V. Pruefen.");
      if (faktor < 0) Serial.println("# Hinweis: negativ = Belastungsrichtung oder A+/A- vertauscht.");
    }
  } else if (job == STAT) {
    Serial.println("# Statistik " + String(jobN) + " Werte: Mittel " + zahl(jobMittel, 1) +
                   ", SD " + zahl(sd, 1) + ", Spitze-Spitze " + String(jobMax - jobMin) + " Counts");
    if (faktor != 0)
      Serial.println("# in g: Mittel " + zahl((jobMittel - nullwert) / faktor, 3) + ", SD " +
                     zahl(sd / fabs(faktor), 3) + ", Spitze-Spitze " +
                     zahl((jobMax - jobMin) / fabs(faktor), 3));
  }
  job = KEIN;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("# Windkanal-Waage, Test 1 Zelle");
  Wire.begin(PIN_SDA, PIN_SCL);
  while (!nau.begin(&Wire)) {
    Serial.println("# FEHLER: NAU7802 (0x2A) nicht gefunden. VIN, GND, SDA=8, SCL=9 pruefen.");
    delay(2000);
  }
  // AVDD 3,0 V: laut Datenblatt mindestens 0,3 V unter der Versorgung (3,3 V)
  bool ok = nau.setLDO(NAU7802_3V0);
  ok &= nau.setGain(NAU7802_GAIN_128);
  ok &= nau.setRate(NAU7802_RATE_10SPS);
  werteVerwerfen(10);
  ok &= nau.calibrate(NAU7802_CALMOD_INTERNAL);
  delay(1000);               // interne Kalibrierung sicher abwarten
  werteVerwerfen(10);
  if (!ok) Serial.println("# WARNUNG: Einstellen/interne Kalibrierung meldet Fehler.");

  speicher.begin("waage", false);
  faktor = speicher.getDouble("faktor", 0);
  hilfe();
  info();
  letzterWert = millis();
  starteJob(TARA, N_JOB);
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { befehl(zeile); zeile = ""; }
    else if (zeile.length() < 40) zeile += c;
  }

  if (!nau.available()) {
    if (millis() - letzterWert > 2000 && millis() - letzteMeldung > 2000) {
      Serial.println("# FEHLER: keine neuen Werte vom NAU7802.");
      letzteMeldung = millis();
    }
    delay(1);
    return;
  }
  int32_t roh = nau.read();
  letzterWert = millis();

  ring[ringPos] = roh;
  ringPos = (ringPos + 1) % FENSTER;
  if (ringN < FENSTER) ringN++;

  if (job != KEIN) { jobWert(roh); return; }
  if (!ausgabe) return;

  double summe = 0;
  for (int i = 0; i < ringN; i++) summe += ring[i];
  double mittel = summe / ringN;
  double q = 0;
  for (int i = 0; i < ringN; i++) q += (ring[i] - mittel) * (ring[i] - mittel);
  double sd = ringN > 1 ? sqrt(q / (ringN - 1)) : 0;

  String z = zahl(millis() / 1000.0, 1) + ";" + String(roh) + ";" + zahl(mittel, 1) + ";" + zahl(sd, 1) + ";";
  if (faktor != 0) z += zahl((roh - nullwert) / faktor, 3) + ";" + zahl((mittel - nullwert) / faktor, 3);
  else z += ";";
  Serial.println(z);
}
