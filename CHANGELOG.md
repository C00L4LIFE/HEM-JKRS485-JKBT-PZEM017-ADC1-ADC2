# Changelog

Format : [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/) —
versionnage : [SemVer](https://semver.org/lang/fr/) (`MAJEUR.MINEUR.CORRECTIF`).

La version est définie par la substitution `project_version` de
`home_energy_management.yaml` et recopiée dans `VERSION`. Chaque release est
taguée `vX.Y.Z` dans git.

## [Non publié]

### Corrigé
- Automatisation HA « Batterie estimation - initialisation minuit » : si Helios
  est absent à 00:15, le calcul attend son retour au lieu de compter 0 kWh de
  production prévue.
- Automatisation HA « Batterie estimation - ajustement horaire PV » : plus de
  recalage pendant une absence d'Helios, qui était prise pour une fin de
  production et faisait chuter la jauge.

## [1.7.0] - 2026-12-21

### Ajouté
- Automatisation HA « conso moyenne maison » (23:59:40) : consommation réelle
  du jour mesurée côté batterie (PV1 + PV2 + générateur + Δ stock JK), moyenne
  glissante sur 7 jours dans `input_number.conso_moyenne_maison`.
- « Onduleur AC coupée (Low State) » : suit la coupure de la sortie AC quand la
  batterie est faible. Passe à « on » à « Onduleur Coupure SoC » (20 % par
  défaut) et à « off » à « Onduleur Reprise SoC » (30 % par défaut), d'après
  la SoC du JK telle qu'il la publie (un recalcul de SoC par le BMS est pris en
  compte au cycle suivant). Modifiable à la main.

### Corrigé
- « Maison AC Puissance » estimée (sans SEM-Meter) : 0 W quand la sortie AC est
  coupée (Low State) au lieu de compter la perte du MPPT comme consommation.
- PV1 lissé sur la même fenêtre de 30 s que le bilan onduleur : plus de faux
  écart quand la production varie.
- Un léger négatif (bruit) donne 0 au lieu de maintenir la dernière valeur
  positive, ce qui gonflait la moyenne ; la valeur n'est maintenue qu'au-delà
  de la moitié du « Générateur Seuil détection ».
- Automatisations HA « Batterie estimation » : recalage sur la batterie réelle
  dès que Helios ne prévoit plus de production pour la journée.

## [1.6.3] - 2026-12-06

### Ajouté
- « Batterie Température 3 » (JBD) : sonde MOS sur les cartes qui en ont une ;
  reste « Inconnu » si le BMS n'annonce que 2 sondes.

### Corrigé
- Automatisations HA « Batterie estimation » : initialisation à 00:15, après la
  bascule de jour d'Helios (la prévision portait sur hier + aujourd'hui), et
  plus de recalage à 23:59:50 qui écrasait l'initialisation.

## [1.6.2] - 2026-12-04

### Corrigé
- PV1 affiche 0 au lieu de « Inconnu » quand le HEM redémarre la nuit (PZEM-017 éteint).

## [1.6.1] - 2026-12-04

### Modifié
- « Maison AC Puissance » = Phase A du SEM-Meter par défaut.

### Corrigé
- Une Phase A stable plus de 5 min (0 W) n'est plus prise pour une absence du compteur.

## [1.6.0] - 2026-12-04

### Ajouté
- `sem-meter.yaml` + `components/sem_meter` : firmware du compteur AC SEM-METER
  (16 pinces, 3 phases), publié par MQTT pour Home Assistant et le relay
  board RMMBS. Version indépendante du HEM (1.3.0).
- « Maison AC via SEM-Meter » : sortie AC mesurée au lieu d'estimée (désactivé
  par défaut).
- « Circuit DC Courant », « Circuit DC Zone morte ».
- 2 PZEM-004T v3 (EDH, générateur). Les logs USB du HEM sont coupés.
- « Générateur via Entrée 2 » (désactivé par défaut) : présence du générateur par une
  alimentation AC-DC.
- Générateur détecté indirectement (pas de capteur) : **« Générateur En
  marche »** = injection onduleur > PV1 + « Générateur Seuil détection »
  (150 W) et JK en charge, confirmé 30 s, arrêt après 60 s sous seuil / 2.
- « Générateur Puissance charge / Énergie charge » (injection − PV1 ×
  rendement).
- « JK Heure fin estimée » : suffixe « (générateur) » pendant une charge
  au générateur.
- `Automation/Auto-Frigo.yml` : frigo allumé dès que le générateur tourne
  (à toute heure, après 15 min d'arrêt) et jamais coupé pendant qu'il tourne.
- `Automation/Generateur En marche HA.yaml` : capteur modèle HA
  `binary_sensor.generateur_en_marche_ha` (même logique, calculée dans HA ;
  reprend l'état de l'ESP s'il l'expose) pour Auto-Frigo sans reflasher.
- `jk-cyd.yaml` : firmware d'écran tactile ESP32-2432S024R (CYD 2,4") pour
  visualiser et piloter le JK BMS en Bluetooth (LVGL, 4 onglets : batterie,
  cellules, contrôle MOS/équilibreur/BT, infos, appairage BT). Version
  indépendante du HEM (`project_version` 1.0.0 dans le fichier).
  Bouton BOOT : navigation, assistant de calibration tactile (triple clic),
  recherche/appairage Bluetooth (appui long) ; calibration et MAC du JK
  mémorisées en flash.
- `jk-cyd.yaml` : interface web (`web_server` v3, page embarquée) avec
  groupes Batterie, Cellules, Contrôle, Écran, Système : mesures du JK en
  direct, MOS charge/décharge, équilibreur, liaison BT, « JK écran toujours
  allumé », « Écran toujours allumé », luminosité, « Rechercher JK »,
  redémarrage. Entités nommées en français, aussi visibles dans Home
  Assistant (appareil « JK Écran »).
- `jk-cyd.yaml` : le WiFi choisi au portail captif (désormais
  http://192.168.4.1/wifi, `/` étant l'interface web) est mémorisé et
  survit aux modifications du YAML.

### Modifié
- v1.6.0 : **ADC2 / shunt 2 mesure DC OUT** au lieu de l'onduleur. « Circuit DC »
  est mesuré ; « Onduleur Courant / Puissance » sont déduits du bilan du bus DC,
  en attendant un shunt dédié. Déplacer le shunt et flasher en même temps.
- « Maison AC Puissance » garde sa dernière valeur valide quand le
  générateur tourne ou que l'injection dépasse PV1 (la sortie AC n'est
  plus calculable ; elle tombait à 0).
- « Batterie estimation - ajustement horaire PV » : la consommation réelle
  de l'heure est calculée sur l'énergie réellement stockée (PV de l'heure −
  Δ(JK Énergie chargée − déchargée)) ; son écart à la conso moyenne horaire
  corrige l'estimation minuit (permet de la revoir à la baisse). Nouveau
  helper `input_number.batterie_stock_net_heure_precedente`.

## [1.5.1] - 2026-09-30

### Corrigé
- « Circuit DC » : le tirage de l'onduleur sur le bus n'était pas soustrait
  (DC = PV2 − Onduleur Puissance − JK).
- ADC2 (shunt onduleur) très bruité (ondulation 120 Hz du courant DC de
  l'onduleur, ±300 W d'une mesure à l'autre) : échantillonnage 97 ms +
  moyenne glissante ~4 s. Sur 3 h d'historique, la moyenne du bilan DC donne
  ≈ 142 W, cohérent avec le circuit DC réel (120-150 W).
- « Circuit DC » et « Maison AC » lissés sur 1 min.

## [1.5.0] - 2026-09-30

### Corrigé
- Deux shunts (schéma utilisateur) : **ADC1 = shunt 1 = PowerMr (PV2)**,
  **ADC2 = shunt 2 = onduleur hybride** (bidirectionnel). En v1.4.x l'onduleur
  était lu à tort sur ADC1. Vérifié par le bilan : PV2 487 W + onduleur 704 W
  − JK 1051 W = 140 W = circuit DC (120-150 W annoncés).
- `pv2_powermr.yaml` rétabli (PV2 mesuré directement sur ADC1) ;
  `onduleur_adc1.yaml` → `onduleur_adc2.yaml` (lit ADC2, zone morte propre).
- « Maison Puissance » = sortie AC estimée + circuit DC (était ≈ 950 W au lieu
  de ≈ 550 W).

### Ajouté
- « Circuit DC Puissance / Énergie » = PV2 + injection onduleur − JK.
- « Maison AC Puissance / Énergie » = (PV1 + onduleur) × « Onduleur Rendement »
  (réglable, défaut 90 %).
- « Onduleur Zone morte » (A).

## [1.4.1] - 2026-09-30

### Corrigé
- Topologie confirmée : le PZEM-017 mesure l'entrée PV du MPPT de l'onduleur,
  le PowerMr (PV2) charge toujours la batterie sans être mesuré directement.
- « Maison Puissance » = PV (PZEM) + Onduleur Puissance (consommation AC réelle,
  y compris la part couverte par le MPPT de l'onduleur ; v1.4.0 affichait 0 W
  en journée).
- « PV2 … » = production PowerMr déduite du bilan batterie
  (JK Puissance + Onduleur Puissance).
- « Onduleur Courant / Puissance » : convention de l'ancien HEM (+ = tiré /
  consommation, − = injecté) — HA leur a réattribué les anciens entity_id.

### Supprimé
- « Bus DC écart » (remplacé par le calcul PV2).

## [1.4.0] - 2026-09-30

### Modifié
- **ADC1 = shunt bidirectionnel de l'onduleur hybride** (onduleur + MPPT
  intégré) : `packages/pv2_powermr.yaml` devient `packages/onduleur_adc1.yaml`.
  + = l'onduleur injecte dans le bus DC, − = il tire sur le bus DC.
- « Maison Puissance » = puissance tirée par l'onduleur sur le bus DC.
- « PV2 Seuil production » sert de zone morte dans les deux sens.

### Ajouté
- « Onduleur Courant », « Onduleur Puissance » (signés), « Onduleur Puissance
  injectée / tirée », « Onduleur Énergie injectée / tirée ».
- « Bus DC écart » (diagnostic) : PV + onduleur − JK.

### Conservé
- Capteurs « PV2 … » (mêmes entity_id) : PV2 Puissance = puissance onduleur
  signée, PV2 Puissance (production) / moyenne / Énergie totale = apport net
  du MPPT de l'onduleur.

## [1.3.1] - 2026-09-30

### Ajouté
- PZEM-017 : shunt **150 A** (75 mV). Nouveau sélecteur « PZEM Shunt installé »
  (50/100/150/200/300 A) : le PZEM-017 n'ayant pas de calibre 150 A, il est
  réglé sur 100 A et le courant est multiplié par 1.5 côté ESP (zéro et
  calibration sur référence en tiennent compte).

### Modifié
- L'ancien sélecteur modbus devient « PZEM Calibre (registre PZEM) »
  (diagnostic, piloté automatiquement).

## [1.3.0] - 2026-09-30

### Ajouté
- Heure estimée de fin de charge / décharge (« JK Heure fin estimée »,
  « Batterie Heure fin estimée » pour le JBD) : « Déchargée vers 12:39 »,
  « Chargée vers 15:10 » (date ajoutée si ce n'est pas aujourd'hui).
- Réserve de décharge réglable par batterie (« JK Réserve décharge »,
  « JBD Réserve décharge », défaut 20 %) : en décharge, seule l'énergie
  au-dessus de la réserve est comptée (utile = restante − nominale × réserve).
  La charge n'a aucune compensation.
- JBD : « Batterie Temps restant estimé » rétabli (puissance lissée).

### Modifié
- JK : capacité nominale lue dans la trame réglages
  (`battery_capacity_total_settings`) au lieu d'être déduite du SoC ; l'ancienne
  réserve fixe de 20 Ah est remplacée par la réserve en %.

## [1.2.0] - 2026-09-29

### Ajouté
- **PV2 / PowerMr 60A** (`packages/pv2_powermr.yaml`) : production du 2e
  régulateur via le shunt ADC1 (A0-A1) × tension JK — puissance, production
  filtrée (seuil nuit réglable), moyenne lissée, énergie totale persistante
  (NVS + helper optionnel `input_number.hem_jk_pv2_energy_total`).

### Modifié
- « Maison Puissance » = PV (PZEM-017) + PV2 − puissance JK.

## [1.1.1] - 2026-09-29

### Corrigé
- JK RS485 : les trames cellules (0x02 : tension, courant, SoC, cellules)
  étaient ignorées — `jk_rs485_bms` exige le number `cell_count_settings`
  pour les décoder. Déclaré en `internal` (aucune entité, aucune écriture).
- Câblage JK : A/B inversés côté matériel (corrigé par l'utilisateur).

### Supprimé
- Mode diagnostic (logger DEBUG, dump hexa du bus JK) : logger en INFO,
  sniffer/bms JK en WARN.

## [1.1.0] - 2026-09-29

### Modifié
- Dépôt **public** : `home_energy_management.yaml` charge ses packages depuis
  GitHub (`refresh: 0s`) — dans l'add-on ESPHome de HA, seuls ce fichier et
  `secrets.yaml` sont nécessaires.
- Clé API dédiée `hem_jk_api_encryption_key` (le `secrets.yaml` de HA est
  partagé entre devices).

### Ajouté
- `local-test.yaml` : même config avec packages `!include` locaux, pour tester
  avant de pousser.

## [1.0.1] - 2026-09-29

### Ajouté
- JK BT : mode de connexion configurable — interrupteur persistant
  « JK BT Connexion auto » (ON = connexion automatique au démarrage et
  permanente ; OFF = à la demande avec déconnexion automatique).

### Modifié
- Nouveau JK BMS : MAC Bluetooth A4:C1:38:0A:01:A5 (`secrets.yaml`).

### Corrigé
- PZEM-017 : RX/TX inversés (RX 14 / TX 13) — seule la LED RX du module
  RS485 clignotait, l'ESP émettait sur la broche réception du module.

### Diagnostic (temporaire)
- Logger en DEBUG + dump hexa du bus JK (`uart_jk` debug) : des octets
  arrivent du JK mais aucune trame n'était décodée en v1.0.0.

## [1.0.0] - 2026-09-29

Première version, dérivée de HEM_ESPHOME (`8e44ecc`) et de jk-bms
(`JK-BMS-48V15kWH.yaml`, `b0be6e3`).

### Ajouté
- **JK BMS en RS485, écoute seule** (`packages/jk_bms_rs485.yaml`) sur l'ancien
  port eSmart3 (RX 16, DE/RE 4 forcé bas, pas de TX) via `jk_rs485_sniffer` /
  `jk_rs485_bms` (txubelaxu, commit épinglé). Fournit la référence tension
  batterie du système.
- **JK BMS en Bluetooth pour le paramétrage** (`packages/jk_bms_ble_config.yaml`) :
  interrupteur « JK BT Connexion », déconnecté au démarrage et pendant l'OTA,
  déconnexion automatique réglable.
- **Production solaire PZEM-017** côté panneaux (`packages/pzem017_solar.yaml`) :
  UART2 RX 13 / TX 14 / DE 18, 9600 8N2 ; interface de calibration (calibre
  shunt écrit dans le PZEM, gains/offsets, zéro, calibration sur référence),
  énergie PV persistante (NVS + helper HA `input_number.hem_jk_pv_energy_total`).
- **ADS1115 ADC1 (A0-A1) / ADC2 (A2-A3)** génériques avec calibration
  (`packages/ads1115_adc.yaml`).
- **Gestion de version** : `project_version`, `VERSION`, ce changelog, capteurs
  « Version firmware » et « Date de compilation » (`packages/version.yaml`).

### Modifié
- `energy.yaml` : calculs basés sur le JK (au lieu du JBD / eSmart3) ; maison =
  PV (PZEM-017) − puissance JK.
- `system.yaml` : suppression du watchdog MPPT ; OTA coupe la liaison BLE JK.
- Packages chargés en local (`!include`) : dépôt privé.

### Supprimé
- eSmart3 (composant, package, protection batterie qui pilotait sa consigne
  de courant — plus d'actionneur).
- Shunt MPPT2 et shunt onduleur (rôles retirés des voies ADS1115).
- PZEM-004T (AC) et capteur « DC Load ».
