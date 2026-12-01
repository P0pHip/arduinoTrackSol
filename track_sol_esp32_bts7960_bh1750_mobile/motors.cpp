#include <Arduino.h>
#include <BTS7960.h>
#include "config.h"
#include "state.h"
#include "logger.h"
#include "sensors.h"
#include "webserver_routes.h"  // uniquement pour tickServeur()
#include "motors.h"
#include "settings.h"

// ── Définition des objets moteurs ─────────────────────────────────────
BTS7960 motorEO(LenEO, RenEO, LpwmEO, RpwmEO);
BTS7960 motorIH(LenIH, RenIH, LpwmIH, RpwmIH);

// ── Initialisation ────────────────────────────────────────────────────
void setupMoteurs() {
  motorEO.begin(); motorEO.enable(); motorEO.pwm = vitMotEO;
  motorIH.begin(); motorIH.enable(); motorIH.pwm = vitMotIH;
  // Stop explicite : GPIO15 (RpwmEO) a un pull-up au boot sur ESP32,
  // ce qui peut démarrer le moteur EO avant que begin() prenne la main.
  motorEO.stop();
  motorIH.stop();
}

// ── Garde fins de course pour les commandes manuelles ────────────────
// Sens vérifiés sur retourEst()/miseAPlat()/trackSun() et les boutons web :
//   EO_B = back()  → Est      EO_F = front() → Ouest
//   IH_B = back()  → Haut     IH_F = front() → Bas
bool finDeCourseAtteinte(const String& cmd) {
  int pin = -1;
  if      (cmd == "EO_B") pin = PIN_FDC_EST;
  else if (cmd == "EO_F") pin = PIN_FDC_OUEST;
  else if (cmd == "IH_B") pin = PIN_FDC_IH;
  else if (cmd == "IH_F") pin = PIN_FDC_IV;
  return pin >= 0 && digitalRead(pin) == LOW;
}

// ── Applique les vitesses runtime aux objets moteurs ─────────────────
void applyMotorSettings() {
  motorEO.pwm = vitMotEO;
  motorIH.pwm = vitMotIH;
}

// ── Arrêt d'urgence ───────────────────────────────────────────────────
void arreterMoteurs() {
  motorEO.stop();
  motorIH.stop();
}

// ── Mouvements de sécurité ────────────────────────────────────────────

// Inclinaison → position à plat (FDC_IH déclenché = position repos)
void miseAPlat() {
  ajouterLog("Mise a plat...");
  while (digitalRead(PIN_FDC_IH) == HIGH) {
    tickServeur();
    motorIH.back();
    delay(10);
  }
  motorIH.stop();
  delay(300);
}

// Rotation → orientation Est (FDC_EST déclenché = position matin)
void retourEst() {
  ajouterLog("Retour vers l'Est...");
  while (digitalRead(PIN_FDC_EST) == HIGH) {
    tickServeur();
    motorEO.back();
    delay(10);
  }
  motorEO.stop();
  delay(300);
}

// Séquence complète : forcer le mode manuel, arrêter, plat, Est
void mettreEnSecurite() {
  ajouterLog("Mise en securite : arret + plat.");
  modeAutoAvantAlerte = modeAuto;   // mémorise le mode pour restauration après alerte
  modeAuto            = false;
  actionCourante       = "SECURITE";
  arreterMoteurs();
  miseAPlat();
  ajouterLog("Position securite atteinte.");
  actionCourante = "REPOS";
}

// ── Tracking solaire ──────────────────────────────────────────────────
// Déplace un moteur jusqu'à équilibrer lux1 et lux2, dans la limite des FDC.
// tickServeur() est appelé à chaque itération pour ne pas bloquer le web server.
void trackSun(BTS7960& motor, int& fdc1, int& fdc2, float& lux1, float& lux2) {
  if (lux1 > lux2) {
    // lux1 est plus forte → avancer vers fdc1
    while (fdc1 == HIGH && modeAuto && !alerteVent) {
      tickServeur();
      motor.back();
      lireCapteurs();         // met à jour lux1, lux2, fdc1, fdc2
      if (lux1 <= lux2) break;
    }
  } else {
    // lux2 est plus forte → avancer vers fdc2
    while (fdc2 == HIGH && modeAuto && !alerteVent) {
      tickServeur();
      motor.front();
      lireCapteurs();
      if (lux1 >= lux2) break;
    }
  }
  motor.stop();
}
