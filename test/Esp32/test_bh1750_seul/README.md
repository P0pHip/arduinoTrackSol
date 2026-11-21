# Test d'un BH1750 seul

Vérifier qu'un capteur de lumière BH1750 fonctionne, **branché directement sur un
ESP32**, sans TCA9548A, sans câble multipaire ni bornier. Sert à savoir si un
capteur est bon avant de chercher la panne ailleurs.

## Matériel

- 1 ESP32 WROOM 38 broches + câble USB
- 1 module BH1750 (GY-302 ou équivalent)
- 4 fils Dupont **courts** (< 20 cm)

## Câblage

| BH1750 | ESP32  |
|--------|--------|
| VCC    | 3V3    |
| GND    | GND    |
| SCL    | GPIO22 |
| SDA    | GPIO21 |
| ADDR   | **non relié** (→ adresse 0x23, celle attendue par le tracker) |

> ⚠️ Alimenter en **3V3**, pas en 5 V.
> Rien d'autre ne doit être branché sur GPIO21 / GPIO22.

## Lancer le test

1. Arduino IDE → ouvrir `test_bh1750_seul.ino`.
2. Carte : `esp32da` (ou « ESP32 Dev Module »), choisir le port COM → **Téléverser**.
   Bibliothèque requise : **BH1750** (claws) — déjà installée pour le tracker.
3. **Moniteur série** à **115200 bauds**.
4. Appuyer sur **EN** (reset) de l'ESP32 pour revoir le début.

## Lire le résultat

### ✅ Capteur bon

```
=== Test BH1750 seul (SDA=21 SCL=22) ===
Scan I2C : 0x23
-> BH1750 pret en 0x23
--------------------------------
412.5 lx
415.0 lx
```

Vérifier qu'il **réagit** :

| Action                          | Valeur attendue        |
|---------------------------------|------------------------|
| Pièce éclairée                  | ~100 à 500 lx          |
| Main posée sur le capteur       | chute vers 0 – 10 lx   |
| Lampe de téléphone collée dessus| plusieurs milliers lx  |
| Dehors au soleil                | 10 000 à 60 000 lx     |

### ❌ Les cas de panne

| Message                                         | Cause probable | Que faire |
|-------------------------------------------------|----------------|-----------|
| `Scan I2C : rien ne repond`                     | Capteur non alimenté, SDA/SCL inversés, faux contact, capteur HS | Mesurer 3,3 V entre VCC et GND du module ; inverser SDA/SCL ; changer les fils ; si toujours rien → capteur HS |
| `Scan I2C : 0x5C` + `ADDR tiree a VCC`          | Broche ADDR reliée au +3V3 | Le capteur marche, mais le tracker l'attend en 0x23 : laisser ADDR en l'air ou la relier à GND |
| `Scan I2C : 0x23 …` + `begin() a echoue`        | Communication instable | Fils plus courts, vérifier les soudures du module |
| `Erreur de lecture (-1.0)` en cours de route    | Faux contact / fil qui bouge | Bouger les fils pendant le test pour trouver lequel coupe |
| Valeur **figée** (ne bouge pas avec la main)    | Capteur défectueux | Changer de capteur |

Le test **réessaie tout seul toutes les 3 s** : on peut rebrancher ou
remuer les fils sans redémarrer l'ESP32 et voir le capteur réapparaître.

## Et ensuite ?

- **Capteur bon seul, mais à -2.0 sur le tracker** → le capteur n'est pas en
  cause : chercher entre le TCA9548A et la tête (câble multipaire, bornier,
  connecteur).
- **Capteur mauvais seul** → le remplacer.
