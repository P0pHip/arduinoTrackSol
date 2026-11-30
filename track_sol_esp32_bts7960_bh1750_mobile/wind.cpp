#include <Arduino.h>
#include "config.h"

#if IS_MASTER

#include <HTTPClient.h>
#include "state.h"
#include "logger.h"
#include "motors.h"
#include "settings.h"
#include "wind.h"

int valeurVent = 0;

void setupVent() {
  pinMode(WIND_PIN, INPUT);
  ajouterLog("[MAITRE] Capteur de vent actif, pin=" + String(WIND_PIN)
             + ", seuil=" + String(seuilVent) + " km/h"
             + ", fenetre=" + String(WIND_SAMPLE_MS) + "ms");
}

void notifierEsclave(bool enAlerte) {
  HTTPClient http;
  String url = String("http://") + SLAVE_IP
               + (enAlerte ? "/alerte_vent" : "/reset_alerte_vent");

  http.begin(url);
  http.setTimeout(1500);
  int code = http.POST("");
  http.end();

  ajouterLog("Esclave notifie : " + url + " -> HTTP " + String(code));
}

// Mesure NON BLOQUANTE de la vitesse du vent.
// Capteur reed : chaque impulsion (front descendant vers 0) = 1 tour = 2.4 km/h à 1 tr/s.
// Un échantillon toutes les 5 ms (même détection qu'avant : analogRead < 100),
// et une vitesse calculée à la fin de chaque fenêtre de WIND_SAMPLE_MS.
// L'ancienne version bloquait le loop 1 s toutes les 0,5 s : page web lente,
// et un STOP en manuel pouvait arriver jusqu'à 1 s en retard.
// Renvoie true quand une nouvelle valeur est disponible dans valeurVent.
static bool echantillonnerVent() {
  static bool          init           = false;
  static int           impulsions     = 0;
  static bool          dernierEtatBas = false;
  static unsigned long tDebutFenetre  = 0;
  static unsigned long tDernierEch    = 0;

  unsigned long t = millis();
  if (!init) { init = true; tDebutFenetre = t; tDernierEch = t; }

  if (t - tDernierEch >= 5) {
    tDernierEch = t;
    bool bas = (analogRead(WIND_PIN) < 100);
    if (bas && !dernierEtatBas) impulsions++;   // front descendant = 1 tour
    dernierEtatBas = bas;
  }

  unsigned long duree = t - tDebutFenetre;
  if (duree >= WIND_SAMPLE_MS) {
    valeurVent    = (int)(impulsions * 2.4f * (1000.0f / duree));
    impulsions    = 0;
    tDebutFenetre = t;
    return true;
  }
  return false;
}

void verifierVent() {
  if (!echantillonnerVent()) return;   // pas encore de nouvelle mesure (km/h)

  static unsigned long tVentCalme = 0;

  if (valeurVent > seuilVent) {
    tVentCalme = 0;               // toute rafale remet le compteur à zéro
    if (!alerteVent) {
      alerteVent = true;
      ajouterLog("ALERTE VENT ! " + String(valeurVent)
                 + " km/h > seuil=" + String(seuilVent) + " km/h");
      notifierEsclave(true);      // esclave prévenu AVANT que le maître bouge
      mettreEnSecurite();
    }

  } else if (alerteVent) {
    if (tVentCalme == 0) {
      tVentCalme = millis();
      ajouterLog("Vent retombe (" + String(valeurVent)
                 + " km/h). Attente stabilisation " + String(delaiRepriseMin) + " min...");
    } else if (millis() - tVentCalme >= (unsigned long)delaiRepriseMin * 60000UL) {
      alerteVent = false;
      modeAuto   = modeAutoAvantAlerte;   // restaure le mode d'avant l'alerte
      tVentCalme = 0;
      ajouterLog("Vent stable depuis " + String(delaiRepriseMin) + " min. Reprise mode "
                 + String(modeAuto ? "AUTO" : "MANUEL") + ".");
      notifierEsclave(false);
    }
  }
}

#endif // IS_MASTER
