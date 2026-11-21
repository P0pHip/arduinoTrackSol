/*
 * Test d'un capteur BH1750 seul, branché directement sur l'ESP32 (sans TCA9548A)
 * Câblage : VCC → 3V3, GND → GND, SDA → GPIO21, SCL → GPIO22, ADDR non relié
 * Ouvrir le Moniteur Série à 115200 bauds
 * Voir README.md pour l'interprétation des résultats
 */

#include <Wire.h>
#include <BH1750.h>

#define PIN_SDA          21
#define PIN_SCL          22
#define INTERVAL_MESURE  1000   // ms entre deux lectures
#define INTERVAL_RETRY   3000   // ms entre deux tentatives si capteur absent

BH1750 capteur;
bool   capteurPret = false;

// Scan du bus : affiche toutes les adresses qui répondent, renvoie l'adresse BH1750 trouvée (0 sinon)
uint8_t scannerI2C() {
  uint8_t adresseBH = 0;
  int nb = 0;
  Serial.print("Scan I2C :");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", addr);
      nb++;
      if (addr == 0x23 || addr == 0x5C) adresseBH = addr;
    }
  }
  if (nb == 0) Serial.print(" rien ne repond");
  Serial.println();
  return adresseBH;
}

// Cherche le capteur et l'initialise ; réessayé tant qu'il n'est pas trouvé
void initialiserCapteur() {
  uint8_t adresse = scannerI2C();
  if (adresse == 0) {
    Serial.println("-> BH1750 introuvable (ni 0x23 ni 0x5C). Verifier cablage / alimentation.");
    return;
  }
  if (adresse == 0x5C) Serial.println("-> BH1750 en 0x5C : broche ADDR tiree a VCC (le tracker attend 0x23).");

  capteurPret = capteur.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, adresse);
  Serial.println(capteurPret ? "-> BH1750 pret en 0x" + String(adresse, HEX)
                             : "-> BH1750 repond au scan mais begin() a echoue.");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("=== Test BH1750 seul (SDA=" + String(PIN_SDA) + " SCL=" + String(PIN_SCL) + ") ===");
  Wire.begin(PIN_SDA, PIN_SCL);
  initialiserCapteur();
  Serial.println("--------------------------------");
}

void loop() {
  if (!capteurPret) {
    delay(INTERVAL_RETRY);
    initialiserCapteur();
    return;
  }

  float lux = capteur.readLightLevel();
  if (lux < 0) {
    Serial.println("Erreur de lecture (" + String(lux, 1) + ") -> nouvelle recherche du capteur");
    capteurPret = false;
    return;
  }
  Serial.println(String(lux, 1) + " lx");
  delay(INTERVAL_MESURE);
}
