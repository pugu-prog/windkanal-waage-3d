// Pruefsketch Traegerplatine: sucht alle I2C-Geraete. OHNE HARDWARE UNGETESTET.
// Erwartet: Hauptbus 0x25 (SDP810), 0x70 (TCA9548A), 0x77 (BME280)
//           Kanal 0...4 zusaetzlich 0x2A (NAU7802 Nr. 1...5)
#include <Wire.h>
const int PIN_SDA = 8, PIN_SCL = 9;
const uint8_t TCA = 0x70;

bool kanal(uint8_t maske) {                 // Bit n = Kanal n, 0 = alle aus
  Wire.beginTransmission(TCA);
  Wire.write(maske);
  return Wire.endTransmission() == 0;
}

void suche() {
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
}

void loop() {
  delay(3000);
  Serial.println("--- I2C-Suche ---");
  if (!kanal(0)) Serial.println("TCA9548A (0x70) antwortet nicht!");
  Serial.print("Hauptbus:"); suche();
  for (uint8_t n = 0; n < 5; n++) {
    if (!kanal(1 << n)) continue;
    Serial.printf("Kanal %u (Zelle %u):", n, n + 1); suche();
  }
  kanal(0);
}
