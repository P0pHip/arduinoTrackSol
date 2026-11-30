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

// ── Pilotage avec traçage ─────────────────────────────────────────────
// Toutes les commandes moteur passent par ici : chaque CHANGEMENT de sens
// est écrit dans le journal avec son origine. Si le moteur bouge sans
// ligne "MOT ..." correspondante, ce n'est pas le code qui l'a commandé.
//   EO : B = back()  = LpwmEO (GPIO2, LED bleue) = vers l'Est
//        F = front() = RpwmEO (GPIO15)           = vers l'Ouest
//   IH : B = back()  = vers le plat (FDC_IH)  /  F = front() = vers FDC_IV
static char etatEO = 'S', etatIH = 'S';

void piloterMoteur(BTS7960& m, char sens, const char* origine) {
  if      (sens == 'F') m.front();
  else if (sens == 'B') m.back();
  else                  m.stop();

  bool  estEO = (&m == &motorEO);
  char& etat  = estEO ? etatEO : etatIH;
  if (etat == sens) return;
  etat = sens;

  const char* libelle;
  if (sens == 'S')  libelle = "STOP";
  else if (estEO)   libelle = (sens == 'B') ? "EST (GPIO2)" : "OUEST (GPIO15)";
  else              libelle = (sens == 'B') ? "PLAT" : "VERTICAL";
  ajouterLog(String("MOT ") + (estEO ? "EO" : "IH") + " -> " + libelle
             + " [" + origine + "]");
}

// ── Initialisation ────────────────────────────────────────────────────
void setupMoteurs() {
  motorEO.begin(); motorEO.enable(); motorEO.pwm = vitMotEO;
  motorIH.begin(); motorIH.enable(); motorIH.pwm = vitMotIH;
  // Stop explicite : GPIO15 (RpwmEO) a un pull-up au boot sur ESP32,
  // ce qui peut démarrer le moteur EO avant que begin() prenne la main.
  piloterMoteur(motorEO, 'S', "setup");
  piloterMoteur(motorIH, 'S', "setup");
}

// ── Applique les vitesses runtime aux objets moteurs ─────────────────
void applyMotorSettings() {
  motorEO.pwm = vitMotEO;
  motorIH.pwm = vitMotIH;
}

// ── Arrêt d'urgence ───────────────────────────────────────────────────
void arreterMoteurs() {
  piloterMoteur(motorEO, 'S', "arret");
  piloterMoteur(motorIH, 'S', "arret");
}

// ── Durées maximales de mouvement (filet de sécurité) ────────────────
// Si un fin de course ne répond pas (fil coupé, contact HS, inversion),
// le moteur s'arrête au bout de ce délai au lieu de forcer en butée
// mécanique indéfiniment. Surchargeables dans config_*.h.
#ifndef TIMEOUT_COURSE_MS
  #define TIMEOUT_COURSE_MS   600000UL   // mise à plat / retour Est : 10 min
#endif
#ifndef TIMEOUT_TRACK_MS
  #define TIMEOUT_TRACK_MS     60000UL   // un pas de suivi : 1 min
#endif

// ── Mouvements de sécurité ────────────────────────────────────────────

// Inclinaison → position à plat (FDC_IH déclenché = position repos)
void miseAPlat() {
  ajouterLog("Mise a plat...");
  unsigned long t0 = millis();
  while (digitalRead(PIN_FDC_IH) == HIGH) {
    if (millis() - t0 > TIMEOUT_COURSE_MS) {
      ajouterLog("TIMEOUT mise a plat : FDC_IH jamais atteint, verifier le fin de course !");
      break;
    }
    // Passage en MANUEL depuis la page web pendant un retour de nuit :
    // on rend la main (en alerte vent, alerteVent=true, on continue).
    if (!modeAuto && !alerteVent) {
      ajouterLog("Mouvement interrompu : passage en MANUEL.");
      break;
    }
    tickServeur();
    piloterMoteur(motorIH, 'B', "miseAPlat");
    delay(10);
  }
  piloterMoteur(motorIH, 'S', "miseAPlat");
  delay(300);
}

// Rotation → orientation Est (FDC_EST déclenché = position matin)
void retourEst() {
  ajouterLog("Retour vers l'Est...");
  unsigned long t0 = millis();
  while (digitalRead(PIN_FDC_EST) == HIGH) {
    if (millis() - t0 > TIMEOUT_COURSE_MS) {
      ajouterLog("TIMEOUT retour Est : FDC_EST jamais atteint, verifier le fin de course !");
      break;
    }
    // Passage en MANUEL depuis la page web pendant un retour de nuit :
    // on rend la main (en alerte vent, alerteVent=true, on continue).
    if (!modeAuto && !alerteVent) {
      ajouterLog("Mouvement interrompu : passage en MANUEL.");
      break;
    }
    tickServeur();
    piloterMoteur(motorEO, 'B', "retourEst");
    delay(10);
  }
  piloterMoteur(motorEO, 'S', "retourEst");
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
// Bande morte : on ne démarre un mouvement que si un capteur dépasse l'autre
// d'au moins TRACK_DEADBAND_PCT % (et d'au moins TRACK_DEADBAND_LUX lux).
// Sans elle, deux capteurs quasi égaux (lumière diffuse, fin de journée,
// capteurs saturés) font bouger le moteur sur le simple bruit de mesure.
// En butée Ouest, seul le sens Est reste possible → à-coups vers l'Est.
// Valeurs surchargeables dans config_master.h / config_slave.h.
#ifndef TRACK_DEADBAND_PCT
  #define TRACK_DEADBAND_PCT  10
#endif
#ifndef TRACK_DEADBAND_LUX
  #define TRACK_DEADBAND_LUX  20
#endif

// true si a est nettement plus fort que b (lectures valides uniquement :
// BH1750::readLightLevel() renvoie une valeur négative en cas d'erreur I²C).
static bool nettementPlusFort(float a, float b) {
  if (a < 0 || b < 0) return false;
  float seuil = (a > b ? a : b) * TRACK_DEADBAND_PCT / 100.0f;
  if (seuil < TRACK_DEADBAND_LUX) seuil = TRACK_DEADBAND_LUX;
  return (a - b) > seuil;
}

// Déplace un moteur jusqu'à équilibrer lux1 et lux2, dans la limite des FDC.
// Démarre seulement hors bande morte, s'arrête dès que l'écart s'inverse
// (hystérésis naturelle). tickServeur() est appelé à chaque itération pour
// ne pas bloquer le web server.
void trackSun(BTS7960& motor, int& fdc1, int& fdc2, float& lux1, float& lux2) {
  unsigned long t0 = millis();
  if (nettementPlusFort(lux1, lux2)) {
    // lux1 nettement plus forte → avancer vers fdc1
    while (fdc1 == HIGH && modeAuto && !alerteVent) {
      tickServeur();
      piloterMoteur(motor, 'B', "trackSun");
      lireCapteurs();         // met à jour lux1, lux2, fdc1, fdc2
      if (lux1 < 0 || lux2 < 0 || lux1 <= lux2) break;
      if (millis() - t0 > TIMEOUT_TRACK_MS) { ajouterLog("TIMEOUT pas de suivi"); break; }
    }
  } else if (nettementPlusFort(lux2, lux1)) {
    // lux2 nettement plus forte → avancer vers fdc2
    while (fdc2 == HIGH && modeAuto && !alerteVent) {
      tickServeur();
      piloterMoteur(motor, 'F', "trackSun");
      lireCapteurs();
      if (lux1 < 0 || lux2 < 0 || lux1 >= lux2) break;
      if (millis() - t0 > TIMEOUT_TRACK_MS) { ajouterLog("TIMEOUT pas de suivi"); break; }
    }
  }
  // sinon : écart dans la bande morte → on ne bouge pas
  piloterMoteur(motor, 'S', "trackSun");
}
