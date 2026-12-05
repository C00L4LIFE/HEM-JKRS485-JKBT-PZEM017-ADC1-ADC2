# HEM-JKRS485-JKBT-PZEM017-ADC1-ADC2

Home Energy Management (ESPHome) — évolution de
[HEM_ESPHOME](https://github.com/C00L4LIFE/HEM_ESPHOME) intégrant le JK BMS.
Version courante : voir [`VERSION`](VERSION) et [`CHANGELOG.md`](CHANGELOG.md).

## Ce qui change par rapport à HEM_ESPHOME

| Avant | Maintenant |
|---|---|
| eSmart3 sur RS485 (16/17/4) | **JK BMS sur ce même port, en écoute seule** |
| JK BMS sur un ESP32 séparé (BLE) | JK en **BLE à la demande, pour paramétrer uniquement** |
| Tension batterie : eSmart3 / JBD | **Référence unique : JK (RS485)** |
| Production : eSmart3 + shunt MPPT2 (ADS A0-A1) | **PZEM-017 côté panneaux**, avec calibration |
| Shunt onduleur (ADS A2-A3) | **DC OUT** ; l'onduleur est déduit du bilan du bus DC |
| Protection batterie → consigne eSmart3 | Retirée (plus d'actionneur) |
| JBD BMS en BLE | **Inchangé** |

## Câblage

| Périphérique | Bus | Pins ESP32 | Notes |
|---|---|---|---|
| JK BMS (JK-PB, v19) | UART1 RS485, 115200 | **RX 16**, DE/RE **4** (forcé BAS), TX 17 non utilisé | MAX485 existant de l'eSmart3. RJ45 « RS485 » du JK : 1 = B, 2 = A, 3 = GND. DIP du JK = **0x00 (maître)** |
| PZEM-017 | UART2 Modbus RTU, 9600 8N2 | **RX 13 / TX 14 / DE-RE 18** | Nouveau MAX485 (ou module auto-direction : retirer `flow_control_pin`). Alimenter le PZEM en **5 V** par son connecteur com. Shunt sur le **négatif panneaux**, avant le régulateur |
| 2 PZEM-004T v3 (EDH, générateur) | UART Modbus, 9600 8N1 | **RX 19 / TX 23** | Voir « Arrivées AC » |
| ADS1115 | I2C 0x48 | SDA 21 / SCL 22 | ADC1 = A0-A1 = shunt 1 **PowMr** (PV2), ADC2 = A2-A3 = shunt 2 **DC OUT** |
| JBD BMS | BLE | — | MAC `jbd_bms_mac_address` |
| JK BMS (paramétrage) | BLE | — | MAC `jk_bms_mac_address` |
| 4 relais (actifs bas) | GPIO | 25, 26, 27, 32 | |
| 4 entrées | GPIO | 33 (pull-up), 34/35/36 (pull-up externe) | |
| LED statut | GPIO | 2 | |

Les 3 UART de l'ESP32 sont pris (JK, PZEM-017, PZEM-004T) : pas de logs USB, seulement par Wi-Fi.

### Pourquoi ces pins pour le PZEM-017
13/14 étaient le bus du PZEM-004T (désactivé) : aucun changement de câblage
côté ESP. GPIO18 est libre, n'est pas une broche de démarrage (strapping) et
ne bouge pas au boot : idéal pour le DE/RE.

### Arrivées AC : 2 PZEM-004T v3

| PZEM | Vers |
|---|---|
| 5V, GND | 5 V et GND du HEM |
| TX des 2 modules | GPIO19, **à travers un convertisseur 5 V / 3,3 V** |
| RX des 2 modules | GPIO23, par le même convertisseur |
| L, N et pince | la source (EDH ou générateur), **avant l'inverseur** |

Les deux sortent d'usine avec la même adresse. Brancher **un seul** PZEM (secteur et
série), appuyer sur « EDH Programmer adresse », le débrancher, puis faire l'autre avec
« Générateur AC Programmer adresse ». Couper le courant avant chaque branchement.

Un PZEM sans secteur ne répond pas : « Présent » s'éteint et les mesures passent à 0.

### Générateur sur « Entrée 2 »

Une alimentation AC-DC **isolée de 5 V**, branchée sur le générateur, donne sa présence.
GPIO34 ne supporte que **3,3 V** : il faut deux résistances.

| De | Vers |
|---|---|
| + 5 V de l'alimentation | résistance 10 kΩ, puis GPIO34 |
| GPIO34 | résistance 15 kΩ, puis GND du HEM |
| − de l'alimentation | GND du HEM |

Mesurer **3,0 V** au point commun des résistances avant de le relier à GPIO34, puis activer
« Générateur via Entrée 2 ». La détection indirecte reste en secours.

## Affectation des capteurs (v1.6.0)

| Capteur | Mesure |
|---|---|
| PZEM-017 | PV1 (panneaux) |
| ADC1 / shunt 1 | PowMr (PV2) |
| ADC2 / shunt 2 | DC OUT (circuit DC de la maison) |
| SEM-Meter `main_1` | sortie AC de l'onduleur |
| SEM-Meter `main_2` | générateur (pince seule, fil rouge au neutre) |
| PZEM-004T v3 n° 1 / n° 2 | EDH / générateur |
| *à venir : autre ADC et shunt* | entrée/sortie batterie de l'onduleur |

En attendant ce dernier shunt, « Onduleur Puissance » = PV2 − Circuit DC − JK :
mêmes entités et même signe qu'avant, la détection du générateur continue.
**Déplacer le shunt 2 sur DC OUT et flasher la v1.6.0 vont ensemble** : avec
l'un sans l'autre, « Circuit DC », « Maison » et le générateur sont faux. Puis
refaire « ADC2 Calib. Zéro », DC OUT coupé.

« Maison AC via SEM-Meter » (désactivé par défaut) remplace l'estimation de la
sortie AC par `sensor.sem1_main_1_w`, avec retour à l'estimation s'il disparaît.

## JK BMS : écoute RS485 + paramétrage Bluetooth

- **RS485 (mesures)** : le JK maître (adresse 0) publie ses trames sur son bus
  RS485 interne ; l'ESP les écoute. Aucune émission possible : DE/RE maintenu
  à 0 et UART sans TX. Les infos appareil (modèle, versions) ne passent jamais
  sur ce bus → lues en Bluetooth.
- **Bluetooth (paramètres)**, deux modes choisis par **« JK BT Connexion
  auto »** (persistant) :
  - OFF = **à la demande** : **« JK BT Connexion »** pour se connecter,
    coupure auto après **« JK BT Déconnexion auto »** minutes (0 = jamais) ;
  - ON = **automatique** : connexion au démarrage, liaison permanente.
  La liaison est toujours coupée pendant une OTA. Le JK n'accepte qu'une connexion BLE : tant
  que c'est OFF, l'app JK du téléphone est utilisable. Tous les réglages sont
  préfixés « JK Param … ».

## Calibration

### PZEM-017 (production PV) — `valeur = brute × gain/100 + offset`
1. **« PZEM Calibre shunt »** : choisir le shunt réellement installé (50/100/200/300 A) —
   écrit dans le PZEM.
2. **Zéro** : de nuit, bouton **« PV Calib. Zéro courant »**.
3. **Tension** : saisir la mesure du multimètre dans « PV Calib. Référence
   tension » → **« PV Calib. Appliquer réf. tension »**.
4. **Courant** : pince DC en plein soleil → « PV Calib. Référence courant » →
   **« PV Calib. Appliquer réf. courant »**.
5. « PV Calib. Réinitialiser » remet gain 100 % / offset 0.

Les valeurs brutes restent visibles (« PZEM Tension brute », « PZEM Courant
brut », diagnostic) pour contrôle.

### ADC1 / ADC2
« ADCx Shunt A nominal » / « ADCx Shunt mV nominal » (défaut 100 A / 75 mV),
« ADCx Inverser sens », puis les mêmes outils : Zéro, Référence + Appliquer,
gain/offset manuels.

## Home Assistant

Créer une fois le helper **`input_number.hem_jk_pv_energy_total`** (0 à
999999, pas 0.1) et autoriser l'appareil à exécuter des actions HA
(Paramètres → Appareils → ESPHome → hem-jk → Configurer). Sans cela,
l'énergie PV repose uniquement sur la NVS locale.

Tableau de bord Énergie : production solaire = **« PV Énergie totale »** ;
batterie = **« JK Énergie chargée » / « JK Énergie déchargée »**.

### Générateur (détection indirecte, en secours de « Entrée 2 »)

Le générateur alimente l'entrée AC de l'onduleur, qui bascule la maison
dessus et charge la batterie avec le reste. **« Générateur En marche »**
passe à ON quand, pendant 30 s :

- « Onduleur Puissance injectée » > « PV Puissance » + **« Générateur Seuil
  détection »** (défaut 150 W) — le MPPT seul ne peut pas injecter plus que
  PV1 ;
- et « JK Puissance » > 0 (la batterie charge).

Il repasse à OFF quand l'excédent tombe sous la moitié du seuil pendant
60 s. Pendant qu'il tourne :

- **« Générateur Puissance charge » / « Énergie charge »** = injection − PV1 ×
  rendement (part DC fournie par le générateur, hors consommation AC de la
  maison qu'il alimente directement) ;
- « Maison AC Puissance » suit le SEM-Meter si « Maison AC via SEM-Meter » est
  activé ; sinon elle garde sa dernière valeur valide (non calculable) ;
- « JK Temps restant estimé » donne le temps de charge et « JK Heure fin
  estimée » ajoute « (générateur) ».

Remarque : le PZEM surestime PV1 (≈ +35 % suspecté), la détection est donc
plutôt conservatrice en journée ; baisser le seuil si un générateur faible
n'est pas vu.

Automation [`Automation/Auto-Frigo.yml`](Automation/Auto-Frigo.yml) : le
frigo est allumé dès que le générateur tourne, à toute heure (après 15 min
d'arrêt, protection du compresseur), et n'est jamais coupé tant qu'il tourne.
Elle utilise `binary_sensor.energy_hem_jk_generateur_en_marche`.

## Installation

### Dans l'add-on ESPHome de Home Assistant
Les packages sont téléchargés depuis ce dépôt public à chaque compilation :
1. Copier **uniquement** `home_energy_management.yaml` dans `/config/esphome/`
   (le renommer `hem-jk.yaml` pour ne pas écraser l'ancien HEM).
2. Ajouter au `secrets.yaml` de HA les clés de [`secrets.yaml.example`](secrets.yaml.example)
   manquantes, notamment `hem_jk_api_encryption_key` et `jk_bms_mac_address`.
3. « Installer » (OTA). Après un push sur `main`, relancer « Installer » suffit.

### En local (CLI)
```bash
cp secrets.yaml.example secrets.yaml   # puis renseigner (clé API UNIQUE)
python -m esphome run home_energy_management.yaml   # version publiée sur GitHub
python -m esphome run local-test.yaml               # fichiers locaux non poussés
```
Sous Windows, compiler depuis PowerShell/cmd (pas Git Bash : ESP-IDF refuse MSys).
`local-test.yaml` duplique les substitutions : répercuter tout changement de pins
dans les deux fichiers.

## Écran tactile JK BMS (CYD) — `jk-cyd.yaml`

Firmware séparé pour un module ESP32-2432S024R (2,4" 240x320, tactile résistif,
« Cheap Yellow Display ») qui affiche et pilote le JK BMS **par Bluetooth**,
indépendamment du HEM. Interface LVGL en 4 onglets :

| Onglet   | Contenu |
|----------|---------|
| Batterie | SoC (arc coloré), tension, courant, puissance, capacité, cellule min/max/delta, températures, état BT / charge / décharge / équilibrage |
| Cellules | tension des 16 cellules (max en rouge, min en bleu), moyenne, courant d'équilibrage |
| Contrôle | liaison Bluetooth, MOS charge, MOS décharge, équilibreur, luminosité |
| Infos    | SoH, cycles, erreurs, versions JK, IP / RSSI, heure |
| BT       | appairage : recherche des appareils Bluetooth, choix du JK, MAC mémorisée en flash |

```
python -m esphome run jk-cyd.yaml --device COM7
```

Bouton **BOOT** (seul bouton utilisable, RST = redémarrage) :

| BOOT | Action |
|------|--------|
| clic | onglet suivant (et réveil de l'écran) |
| triple clic | assistant de calibration du tactile (4 cibles aux coins, enregistré en flash) |
| appui long (≥ 1,2 s) | onglet BT + recherche Bluetooth (20 s, LED bleue) |

Ne pas maintenir BOOT pendant un reset (GPIO0 bas = mode téléchargement).

- **Appairage** : la liste montre tous les appareils BT nommés (noms contenant
  « JK » en tête, puis par signal). Un JK peut porter un autre nom : le JK-PB
  de l'installation s'annonce sous son numéro de série (`601232R49900648-15`).
  Un JK déjà connecté (app, HEM) ne s'annonce pas.
- La MAC associée à l'écran remplace celle de `secrets.yaml`.
- Tactile : ESP32-2432S024R = XPT2046 sur le bus SPI de l'écran (CS 33), sans
  échange X/Y, deux axes inversés (valeurs par défaut mesurées sur le module).
- Secrets utilisés : `wifi_ssid`, `wifi_password`, `ota_password`,
  `jk_bms_mac_address` (MAC par défaut avant appairage) et
  `jk_cyd_api_encryption_key` (clé propre à l'écran).
- Le JK n'accepte qu'**une** connexion Bluetooth : tant que l'écran est
  connecté, l'app JK et le paramétrage BT du HEM sont bloqués. Couper
  « Bluetooth JK » dans l'onglet Contrôle pour libérer le BMS.
- L'écran se met en veille (luminosité réduite) après 2 min sans toucher ;
  un appui le réveille.
- Le WiFi est facultatif (OTA, logs, API HA, interface web) : l'affichage
  fonctionne sans.

### Interface web

`http://<ip de l'écran>` (ou `http://192.168.4.1` via l'AP de secours
`jk-cyd`) : page ESPHome v3 embarquée (aucun accès Internet nécessaire),
mise à jour en direct. Les mêmes entités apparaissent dans Home Assistant
sous l'appareil **JK Écran** (`sensor.jk_ecran_*`), distinct du HEM.

| Groupe   | Entités |
|----------|---------|
| Batterie | liaison BT, charge, décharge, équilibrage, erreurs, tension, courant, puissance, SoC, SoH, capacité restante/totale, cycles, températures T1/T2/MOS, courant d'équilibrage |
| Cellules | cellule min/max (et leur n°), écart, moyenne, tensions des 16 cellules |
| Contrôle | Bluetooth JK, MOS charge, MOS décharge, équilibreur, JK écran toujours allumé, « Rechercher JK » (recherche 20 s, le choix se fait à l'écran) |
| Écran    | écran toujours allumé, luminosité (mémorisée comme le curseur de l'onglet Ctrl) |
| Système  | mémoire libre / plus grand bloc, signal WiFi, IP, versions JK, redémarrer |

Les contrôles du JK n'agissent que si la liaison Bluetooth est établie. La
page `/update` permet aussi l'OTA par navigateur.

**Choisir le WiFi** : sans réseau pendant 30 s, l'écran ouvre l'AP `jk-cyd`
(mot de passe `ap_password`). S'y connecter puis ouvrir
**http://192.168.4.1/wifi** : `/` affiche l'interface web, le formulaire du
portail captif répond à toute autre adresse. Le réseau choisi est mémorisé
(globals `wifi_saved_ssid` / `wifi_saved_pass`) et réutilisé à chaque
démarrage à la place de celui de `secrets.yaml`, même après une modification
du YAML (ESPHome, lui, l'oublie à chaque changement de configuration).

## SEM-METER (compteur AC 16 pinces) — `sem-meter.yaml`

Firmware séparé du compteur Fusion Energy W338 (ESP32-S3 + AT32F421). Il publie
19 capteurs par MQTT pour Home Assistant **et** pour le relay board RMMBS, qui
facture des abonnés avec certaines pinces.

| ID | Nom par défaut | Tension |
|---|---|---|
| `main_1` | Phase L1 | phase A |
| `main_2` | Phase L2 | phase B |
| `main_3` | Phase L3 | phase C |
| `ct_01` à `ct_16` | circuits, pinces 50 A | celle de `main_1` |

Dans Home Assistant, les phases sont des mesures de l'appareil « SEM-Meter » ; chaque pince a
son propre appareil.

### Limite de mesure à connaître avant de facturer

D'après le code de l'AT32 ([analyse publique](https://github.com/tinic/semmeter-nem)),
à confirmer sur la carte :

- il remplace la tension de chaque source présente par **la moyenne de toutes**
  (constaté sur la carte le 2026-12-04 : fil bleu en l'air, il lit 103,6 V partout au
  lieu d'environ 120 V) ;
- il choisit à chaque cycle la phase de référence d'une pince d'après l'angle du
  courant. Entre sources non synchronisées, ce choix peut tomber sur la mauvaise ;
- sans tension sur l'entrée A, les puissances des autres entrées tombent à 0.

Fils de tension : noir = A (alimente aussi la carte), rouge = B, bleu = C, blanc = neutre.

**Câblage retenu** (étape f du manuel) : noir sur la phase de l'Inverter OUT ; blanc,
rouge et bleu sur le neutre. Avec une seule source, rien de cela ne joue : c'est le
câblage à utiliser pour facturer.
« Référence de tension douteuse » signale le cas contraire, et
`http://<ip>/diagnostic` montre les champs bruts à comparer avec un PZEM.

### Branchement USB (carte W338 v2.3)

Débrancher le connecteur secteur **de la carte**, attendre 10 min, puis relier un câble USB :

| Fil USB | Sur la carte |
|---|---|
| GND (noir) | J4 `GND` (pastille carrée) |
| D+ (vert) | J4 `USB+` |
| D- (blanc) | J4 `USB-` |
| 5 V (rouge) | pastille carrée marquée `5.0V`, au dos. **Jamais sur `3.3V`** |

Relier J4 `IO_0` à `GND` avant de brancher l'USB (mode téléchargement), l'enlever ensuite.

Les entrées de tension A, B, C et N rejoignent la partie basse tension par des
résistances (environ 2 MΩ chacune) : ce n'est pas une isolation complète.

### Mise en service

1. Sauvegarder la flash d'origine et vérifier la copie **avant** toute écriture :
   `python tools/sauvegarde_sem_meter.py` (lecture seule, copie dans `sauvegardes/`).
   Pour revenir au firmware d'origine : `esptool --port COM5 write-flash 0 <copie>.bin`
2. `python -m esphome -s composants components run sem-meter.yaml`
   (sans `-s`, le composant est pris sur GitHub).
3. Le compteur rejoint `wifi_ssid`. S'il n'y arrive pas, il crée le Wi-Fi `sem-meter`
   (`ap_password`) pour choisir un autre réseau.
4. Ouvrir `http://<ip>/capteurs` (`admin` / `ap_password`) et **changer le mot de
   passe**. Le broker et le compte MQTT s'y changent aussi ; au départ, ce sont
   `mqtt_broker`, `mqtt_user` et `mqtt_password`.

Mot de passe web oublié : bouton « Réinitialiser mot de passe web » dans Home Assistant.

**Ne jamais brancher l'USB ou un adaptateur série quand les fils de tension sont
raccordés au secteur.**

### Utilisation

- `http://<ip>/capteurs` (utilisateur `admin`) : noms, emplacements, calibration,
  seuils de surcharge, redémarrage, réinitialisations. Un nom ne change aucun
  identifiant. L'emplacement ne propose la pièce dans Home Assistant qu'à la
  **création** de l'appareil.
- LED fixe = tout va bien ; sinon 1 éclat = Wi-Fi, 2 = MQTT, 3 = AT32 muet.
  Clignotement lent et régulier = mise à jour par Wi-Fi en cours, ne pas couper.
- 5 mises sous tension de moins de 10 s d'affilée effacent le Wi-Fi seulement.
- Énergie : cumul sauvegardé chaque minute ; une coupure en perd une minute au plus.
- Comptes du broker : le compteur écrit dans `semmeter/#` et `homeassistant/#`, le
  relay board a un compte à part en lecture seule sur `semmeter/#`.
- Test du décodeur sans la carte : [`tests/sem_meter`](tests/sem_meter/test.cpp).

## Gestion de version

SemVer. Pour publier une version :
1. `project_version` (dans `home_energy_management.yaml`) + `VERSION` + section `CHANGELOG.md`
2. `git commit -m "release: vX.Y.Z"`
3. `git tag -a vX.Y.Z -m "vX.Y.Z"` puis `git push --follow-tags`

La version flashée est visible dans HA (« Version firmware », « Date de compilation »).

## Licence

GPL-2.0 (voir [LICENSE](LICENSE)).
