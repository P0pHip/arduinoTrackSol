# Compte rendu — à-coups vers l'Est en butée Ouest (30/11/2026)

Branche : `fix/a-coups-est-diagnostic` (partie de `dev`).
Tracker concerné : **maître** (NodeMCU ESP-32S).

> Rien de ce qui suit n'a été compilé ni testé sur le tracker : à flasher
> et vérifier sur place.

## 1. Le problème constaté

Le tracker suit bien le soleil de l'Est vers l'Ouest. Une fois arrivé en
butée Ouest, il fait des **à-coups vers l'Est**, en même temps que la
**LED bleue** de la carte s'allume.

Capture de la page web à ce moment-là : la pastille **Est** était rouge
(fin de course Est enfoncé) et la pastille **Ouest** verte (libre), alors
que le tracker était physiquement à l'Ouest.

## 2. Ce qu'on sait

### La carte ESP-32S n'est pas en cause

- Le module ESP-32S (Ai-Thinker) est l'équivalent du WROOM-32 : même puce,
  mêmes GPIO.
- La NodeMCU 38 broches a la même disposition que l'ESP32 DevKit 38 broches
  du schéma : les fils tombent sur les bons GPIO.
- **Seule différence : la LED bleue est câblée sur GPIO2.**

### La LED bleue = la commande « vers l'Est »

GPIO2 est aussi `LpwmEO`, l'entrée « Est » du BTS7960 de rotation
(`back()` dans le code). Donc :

| Ce qu'on observe | Ce que ça veut dire |
|---|---|
| LED allumée + moteur vers l'Est | c'est l'ESP qui commande l'Est (code, ou redémarrage) |
| Moteur vers l'Est **sans** LED | ce n'est pas l'ESP : câblage ou BTS7960 |

### Le brochage du maître est cohérent

Le schéma électrique, le README et `config_master.example.h` concordent.
Aucune broche en double ni conflit.

| Fonction | GPIO maître |
|---|---|
| BTS Est-Ouest RPWM / LPWM / R_EN / L_EN | 15 / 2 / 4 / 16 |
| BTS inclinaison RPWM / LPWM / R_EN / L_EN | 17 / 5 / 19 / 18 |
| I²C SDA / SCL (TCA9548A) | 21 / 22 |
| FDC Nord (à plat) / Sud (vertical) | 32 / 33 |
| FDC Est / Ouest | 27 / 26 |
| Anémomètre | 34 |

## 3. Ce qui a été modifié dans le firmware

| # | Problème | Correction | Fichier |
|---|---|---|---|
| 1 | Le suivi bougeait sur le simple bruit des capteurs (Est ≈ Ouest). En butée Ouest, seul le sens Est est possible → à-coups vers l'Est | **Bande morte** : on ne bouge que si un capteur dépasse l'autre de 10 % et d'au moins 20 lx. Les lectures BH1750 en erreur sont ignorées | `motors.cpp` |
| 2 | Impossible de savoir qui commande le moteur | **Mouchard** : chaque changement de sens s'écrit dans le journal, ex. `MOT EO -> EST (GPIO2) [trackSun]` | `motors.cpp`, `webserver_routes.cpp` |
| 3 | Impossible de savoir si l'ESP redémarre | **Cause du redémarrage** notée au boot (`BROWNOUT`, `WATCHDOG`, `PLANTAGE`…) | `.ino` |
| 4 | Le journal de la page web se figeait après 25 lignes | La page réaffiche tout le journal à chaque changement | `html_page.cpp` |
| 5 | Le journal se remplissait en 25 s | Lux notés toutes les 30 s, fins de course seulement quand ils changent | `sensors.cpp` |
| 6 | La mesure du vent bloquait le programme 1 s toutes les 0,5 s (page lente, STOP manuel en retard) | Mesure non bloquante, même détection qu'avant | `wind.cpp` |
| 7 | Pas de durée maximale : un fin de course HS = moteur qui force en butée sans fin | Arrêt au bout de 10 min (mise à plat, retour Est) ou 1 min (pas de suivi), avec message `TIMEOUT` | `motors.cpp` |
| 8 | Passer en MANUEL n'arrêtait pas le retour de nuit | Le mouvement s'interrompt en MANUEL (sauf alerte vent) | `motors.cpp` |
| 9 | **Mode manuel : le moteur démarre ~5 s après l'appui et ne s'arrête pas au relâché** (dangereux). Cause : l'ESP traite les requêtes une par une et le programme était bloqué 1 s sur 1,5 s par la mesure du vent ; la page envoyait une commande toutes les 300 ms + l'état chaque seconde → file d'attente, le STOP passait après les commandes de marche | Mesure du vent non bloquante (n° 6). Page : une seule commande en vol à la fois, état suspendu pendant l'appui, STOP envoyé 3 fois au relâché, STOP aussi si le doigt glisse hors du bouton / appli en arrière-plan, bouton central **■ Stop** actif | `wind.cpp`, `html_page.cpp` |

Nouveaux réglages facultatifs (valeurs par défaut dans `motors.cpp`, à
ajouter dans `config_master.h` seulement pour les changer) :
`TRACK_DEADBAND_PCT`, `TRACK_DEADBAND_LUX`, `TIMEOUT_COURSE_MS`,
`TIMEOUT_TRACK_MS`.

## 4. Pour flasher

1. Sur l'ordinateur du réseau des ESP32 :
   `git fetch origin` puis `git switch fix/a-coups-est-diagnostic`.
2. Garder le `config.h` et le `config_master.h` locaux (ils ne sont pas
   dans le dépôt).
3. Augmenter `FW_VERSION` dans `config.h`.
4. Compiler, puis mise à jour OTA du maître (page Admin → OTA).
5. Vérifier en bas de la page web que la nouvelle version s'affiche.

## 5. Lire le journal pendant un à-coup

| Ce qu'on voit dans le journal | Conclusion |
|---|---|
| `MOT EO -> EST (GPIO2) [...]` au moment de l'à-coup | c'est le code ; l'origine entre crochets dit quelle fonction |
| `Redemarrage : BROWNOUT` qui revient | la tension chute (moteur qui démarre) → l'ESP redémarre |
| `TIMEOUT ...` | un fin de course n'a jamais été vu |
| À-coup sans aucune ligne `MOT` ni redémarrage | câblage ou BTS7960 (parasites sur l'entrée Est) |

## 6. À vérifier sur place

Cocher au fur et à mesure.

- [ ] **Fins de course Est / Ouest inversés ?** Appuyer à la main sur la
      butée Ouest : c'est la pastille **Ouest** qui doit passer au rouge.
      Idem pour l'Est. *(La capture montrait l'inverse.)*
- [ ] **Durée d'une course complète Est → Ouest :** ____ min.
      Si plus de 10 min, augmenter `TIMEOUT_COURSE_MS`.
- [ ] **VCC des BTS7960 en 3,3 V plutôt qu'en 5 V.** En 5 V, la logique
      du module attend au moins 3,5 V pour un « haut » ; l'ESP n'envoie
      que 3,3 V (et la LED bleue fait baisser GPIO2).
- [ ] **10 kΩ entre chaque EN des BTS (GPIO4, 16, 18, 19) et la masse**,
      pour que les drivers restent coupés pendant le démarrage de l'ESP
      (GPIO15 et GPIO5 passent à l'état haut au boot).
- [ ] **Fils des fins de course :** 4,7 kΩ vers 3,3 V + 100 nF vers la
      masse côté ESP, fils éloignés des câbles moteur.
- [ ] **10 kΩ entre GPIO34 et 3,3 V** pour l'anémomètre (pas de
      résistance interne sur cette broche).
- [ ] **Mode manuel :** le moteur doit démarrer dès l'appui et s'arrêter
      dès le relâché. Tester aussi le bouton central **■ Stop**. Rester
      près de l'armoire (coupure) pendant ce test.
- [ ] **Après flash :** observer le journal pendant une fin de journée en
      butée Ouest et noter ce qui apparaît (voir § 5).

## 7. Notes de la séance

_À remplir sur place._
