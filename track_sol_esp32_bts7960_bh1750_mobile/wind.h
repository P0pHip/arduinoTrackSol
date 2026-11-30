#pragma once

// Ce fichier n'est actif que sur le tracker MAÎTRE (IS_MASTER = true dans config.h).
// L'esclave ne compile pas ce code mais possède les endpoints HTTP
// /alerte_vent et /reset_alerte_vent dans webserver.cpp.

#if IS_MASTER

// Dernière vitesse de vent mesurée (km/h), exposée pour l'affichage web.
extern int valeurVent;

// Initialise le pin ADC du capteur de vent.
void setupVent();

// À appeler à CHAQUE tour de loop() (non bloquant : échantillonne toutes
// les 5 ms et conclut toutes les WIND_SAMPLE_MS). Lit le capteur, déclenche la mise en sécurité et notifie l'esclave si besoin.
void verifierVent();

// Envoie une requête HTTP POST à l'esclave.
// enAlerte = true  → POST /alerte_vent
// enAlerte = false → POST /reset_alerte_vent
void notifierEsclave(bool enAlerte);

#endif // IS_MASTER
