# Pilotage des équipements : relais, vitesses, analogique et RS485

Un `PoolDevice` conserve son rôle métier, ses dépendances et ses compteurs indépendamment du raccordement. `PoolDeviceDefinition::control` décrit son pilote par défaut. Le paramètre `driver` de `pdm/pdN` remplace ce descripteur au démarrage.

## Architecture

- `PoolDeviceModule` : propriétaire des consignes, interlocks, limites journalières et compteurs.
- `IPoolDeviceDriver` : `begin`, `applyTarget`, `tick`, `readState`. Aucun pilote n'attend une réponse série dans la tâche métier.
- `DigitalRelayDriver` : sortie booléenne.
- `DiscreteSpeedDriver` : jusqu'à six sorties exclusives, désactivation avant activation, temps mort non bloquant.
- `AnalogSetpointDriver` : conversion affine de la consigne vers une sortie analogique physique.
- `SerialDeviceDriver` : écriture de la consigne avant marche, arrêt prioritaire, télémétrie facultative.
- `IOModule` : endpoints, réservation des sorties et transport UART.
- `Rs485TransactionScheduler` : arbitre commun, une transaction active par ligne. Le profil Waveshare expose actuellement le bus `0`.

L'ancien module indépendant `VariableSpeedPumpModule` et son service ont été supprimés. Les consommateurs utilisent `PoolDeviceService::setRunning`, `setTarget` et `readState`.

## Configuration persistante

Clés NVS : `actN_driver`, `actN_en`, `actN_dp`, `actN_flh`, `actN_tc`, `actN_ti`, `actN_mu`, `actN_rt`, `actN_run`. Aucune lecture, conversion ou migration des anciennes clés `pdN*`.

`driver` est un document JSON stocké comme chaîne (`2048` octets maximum, terminateur inclus). Le formulaire Web présente ses champs. Une mise à jour par l'API de configuration doit donc encoder ce document comme chaîne :

```json
{"pdm/pd0":{"driver":"{\"kind\":0,\"outputs\":[0]}"}}
```

Le validateur refuse les paramètres de pilote incohérents avant application du patch. Les ressources physiques et adresses en conflit sont vérifiées au démarrage ; un équipement invalide est bloqué et publie `driver_error`. Le raccordement et le protocole prennent effet après redémarrage. Une activation d'un équipement qui était désactivé au démarrage nécessite également un redémarrage pour réserver ses ressources.

Les champs métier `enabled`, `depends_on_mask`, `flow_l_h`, `tank_cap_ml`, `tank_init_ml`, `max_uptime_day_s` restent disponibles. Le masque de dépendances est sur 16 bits ; les indices vont de 0 à 15. Les cycles et indices hors capacité ne satisfont jamais les interlocks.

### ConfigStore → IO → Output → Dxx

La sortie logique porte le nom, les ports, la polarité et les deux clés de
démarrage existantes. L’état prédéfini sert aussi de secours lorsque la
restauration est choisie sans état mémorisé. Le mode impulsion nécessite un port
et reste incompatible avec la réservation d’une sortie par un équipement.

**Commande équipement** associe un nouveau relais à Dxx. Une ancienne
affectation différente reste affichée et conservée. Pour un pilote à paliers,
choisir une sortie distincte par vitesse. Pour une commande analogique, sélectionner
une sortie dont la plage couvre la conversion et la valeur d’arrêt.
**Paramètres spécifiques** regroupe débit, vitesse demandée, capacité et niveau
initial. La vitesse demandée en RPM reste mémorisée à l’arrêt et au redémarrage.

Pour un pilote RS485, `mirror` est désactivé par défaut. La sortie Dxx est
réservée avant l’initialisation physique, puis commandée via le port résolu
(primaire, secondaire en secours) avec sa polarité. Elle reste OFF tant que la
commande de démarrage n’est pas confirmée. Seule une marche observée et confirmée
peut l’activer. Une perte de communication confirmée, une sécurité ou le gel
des écritures la désactive. Un appareil sans lecture réelle ne peut pas l’allumer.

Le masque sélectionne les prérequis. Le tableau facultatif `dependencies` du
pilote contient des entrées `[slot, minimum, confirmation_requise]`. Une entrée
absente hérite des anciens champs `dependency_minimum` et `dependency_confirmed`,
y compris après modification d’une autre dépendance. Chaque seuil utilise
l’unité du parent. Pour un relais, aucune saisie numérique n’est proposée.
Une exigence de confirmation existante reste conservée même si le retour réel
devient indisponible. Les contrôles s’appliquent au départ et à chaque cycle.

### Relais

```json
{"kind":0,"outputs":[0]}
```

Les éléments de `outputs` sont des `IoId`, pas des numéros de GPIO. `0..15` désignent les sorties digitales du profil. Les sorties impulsionnelles ne sont pas utilisables par les pilotes d'équipement.

Au démarrage, le pilote relais lit la sortie sans écrire. Les écritures restent
gelées jusqu’à la reprise du contrôle métier. Une consigne identique à l’état
physique ne provoque aucune écriture. Les réglages communs ci-dessous déterminent
la consigne de l’équipement ; ils ne dépendent pas du registre matériel du relais.

### Comportement au démarrage, commun à tous les pilotes

Les **deux champs existants** de la page `io/output/dNN` restent utilisés :
`dNN_initial_on` (état initial souhaité) et `retain_on_warm_reboot`
(comportement au démarrage). Ils pilotent l’équipement `pdm/pdN` associé à cette
page, indépendamment de ses sorties physiques : relais, vitesses discrètes,
analogique ou RS485. Les clés NVS et les valeurs déjà configurées sont conservées.
Aucun réglage de démarrage supplémentaire n’est créé.

- **État initial** : applique la valeur de `dNN_initial_on`.
- **Conserver l’état précédent** : restaure la dernière consigne marche/arrêt
  guidée, enregistrée dans `actN_run` à chaque changement. La mémoire survit au
  reboot et à une coupure électrique. En l’absence d’un enregistrement valide
  (notamment au premier démarrage de cette version), l’état initial est utilisé.

Les retours matériels ne remplacent jamais cette consigne. Un démarrage n’est
accepté qu’après sauvegarde ; un échec de sauvegarde ne retarde pas un arrêt
physique, et l’enregistrement est retenté toutes les 5 secondes. Les commandes
identiques n’usent pas la NVS. Un forçage temporisé garde son propre enregistrement
et sa durée restante, sans transformer sa marche forcée en consigne permanente.
Les consignes numériques gardent leur politique existante : RPM persistants,
température configurée, ou consigne de démarrage du profil pour les autres unités.

Les sécurités et automatismes restent prioritaires. La reprise peut attendre
jusqu’à 20 secondes après activation des écritures que ses dépendances deviennent
opérationnelles ; passé ce délai elle est annulée. Une perte de dépendance après
reprise provoque un arrêt mémorisé, sans réarmement automatique. Une filtration
restaurée reste demandée pendant l’attente de synchronisation de l’horloge ; le
planning reprend ensuite la décision. Pour RS485, la surveillance d’absence de
communication commence à l’activation des échanges, pas pendant le gel initial.

Le comportement matériel des sorties IO non pilotées par un équipement est
inchangé : conservation du latch TCA9554 au reboot chaud, démarrage à froid et
comportement des autres expandeurs selon leur politique IO.

### Trois vitesses par sorties digitales

```json
{
  "kind":1,
  "outputs":[8,9,10],
  "steps":[30,60,100],
  "minimum":30,
  "maximum":100,
  "startup":60,
  "dead_ms":250
}
```

Les vitesses sont strictement croissantes. Une consigne doit correspondre exactement à un palier ; pas d'arrondi implicite. À l'arrêt toutes les sorties sont désactivées. Un échec de désactivation interdit l'activation suivante. Une nouvelle consigne pendant le temps mort remplace la précédente.

### Modèles RS485 intégrés

Le formulaire expose uniquement **Modèle d’équipement** pour le protocole :
**Aquagem iSAVER X 1100**, **Polytropic IVS/IVN/IVP/IVR (>2018)**, **Aquagem InverPro IP30S (V1)**,
**Aquagem InverPro IP30S (V1.5)**, **Speck BADU VS**, **Emaux SPV/EPV**, **PAC PHNIX PC1002/PC1004, prise CN13**
ou **PAC Fairland InverX / Inverter Plus**. Les dépendances métier restent indépendantes.
La configuration persistée est `{"kind":3,"serial":{"model":1}}` pour Aquagem iSAVER X 1100,
`{"kind":3,"serial":{"model":2}}` pour Polytropic, `"model":3` pour InverPro V1 et
`"model":4` pour InverPro V1.5, `"model":5` pour Speck BADU VS et `"model":6` pour Emaux SPV/EPV, `"model":7` pour une PAC PHNIX et `"model":8` pour une PAC Fairland. Le firmware résout les paramètres
avec `PoolSerialProfiles.h`. Les surcharges de paramètres série d'un modèle sont refusées.
Un modèle absent de l'ancien format n'est jamais déduit de l'adresse ou d'un libellé :
les anciennes configurations restent lisibles au démarrage, mais leur édition Web exige
un choix explicite. Sélectionner un modèle remplace l'ancien paramétrage série.
La sélection s'applique après sauvegarde et redémarrage. Les anciens exemples candidats
ont été remplacés par ces configurations compactes.

**AquaGem**, d'après `RS485 Protocol.pdf`, tables 8–11 :

- Adresse `0xAA`, 1200 bauds, 8N1 ; vitesse 1200–2900 RPM, consigne initiale 2900 RPM.
- Lecture `C3`, adresse 2001 ; écriture `D0`, adresse 3001. Arrêt : valeur **1**.
- Réponse lecture : adresse, fonction, défauts 16 bits, état 8 bits, RPM 16 bits, CRC.
  Le bit 0 de l'état confirme la marche, indépendamment de la vitesse. Le masque de défauts
  est exposé par `device_faults` dans le snapshot équipement.
- Acquittement d'écriture : adresse, fonction, adresse de registre, trois octets réservés, CRC.
  Il ne confirme pas physiquement la rotation ; la lecture suivante fournit cette confirmation.
- CRC Modbus calculé sur le contenu, transmis **octet faible puis fort**, conformément aux échanges TX/RX réussis capturés le 27 octobre 2026.
  Ces captures corrigent l’ordre précédemment retenu à partir de la note du PDF.
- Deux requêtes du pilote sont espacées d'au moins 500 ms ; silence de 50 ms après réponse.
  Les réessais du transport respectent une garde de 500 ms après échec.

**Aquagem InverPro IP30S** (modèles 3 et 4), Modbus RTU standard, d'après le
[protocole du fabricant](https://www.welldana.dk/media/wysiwyg/attachments/Manualer/RS485_Modbus_protocol_Aquagreen_ENG_2023_.pdf),
les trames relevées sur une IP30S et, pour la V1.5, le projet
[ha-aquagem-isaver](https://github.com/jptstar/ha-aquagem-isaver) validé sur une DM15 :

- Adresse `0xAA`, 9600 bauds, 8N1, silence de 50 ms, délai de réponse de 1000 ms, interrogation chaque seconde.
- Écriture `10`, registre 3001 : **0** = arrêt, 30 à 100 = vitesse en %, par pas de 5 (une valeur
  intermédiaire est arrondie au pas le plus proche). Consigne initiale : 100 %.
- Lecture `03`, registres 2001 à 2004 : défauts (16 bits), état (bit 0 = marche), vitesse réelle en %, puissance en W.
- V1.5 seulement : registres 2007 à 2009, énergie (kWh × 1000), code de mode, version du logiciel.
  L'énergie tient sur 16 bits : elle ne peut pas dépasser 65,535 kWh avant de repartir.
- V1.5 seulement, d'après des mesures sur une IP30S (décembre 2026) et non d'après le protocole du fabricant :
  registres 2018 à 2020, tension secteur (V), courant (A × 10) et température interne (°C), et registre 3001
  relu, consigne appliquée (%). La pompe refuse une lecture de plus de 8 registres (exception `0B`).
  Chaque lecture de télémétrie alterne avec la lecture de l'état : chaque bloc est relu toutes les 6 s.
  Une lecture refusée laisse les valeurs du bloc vides sans toucher à la communication ni au pilotage.

| Bit de 2001 | V1 | V1.5 |
|---|---|---|
| 0 | tension continue | non documenté |
| 1 | mesure du courant secteur | communication |
| 2 | perte de phase | **manque d'eau** |
| 3 | variateur | horloge |
| 4 | sonde du radiateur | mémoire de l'afficheur |
| 5 | surchauffe du radiateur | carte électronique |
| 6 | surintensité en sortie | surcharge du moteur |
| 7 | tension d'entrée | protection PFC |
| 8 | **manque d'eau** | tension continue |
| 9 | communication avec l'afficheur | mesure du courant secteur |
| 10 | mémoire de l'afficheur | perte de phase |
| 11 | horloge | variateur |
| 12 | mémoire de la carte principale | sonde du radiateur |
| 13 | mesure du courant moteur | surchauffe du radiateur |
| 14 | surcharge du moteur | surintensité en sortie |
| 15 | protection PFC | tension d'entrée |

Choisir la version : lire 2007 à 2009 (`AA 03 07 D7 00 03 AD 5C`). Une réponse `AA 03 06 …` avec un code de
mode 10, 15, 19, 23 ou 28 désigne la V1.5 ; une exception `AA 83 …` désigne la V1. Le pilotage est identique :
un mauvais choix ne fausse que le libellé des défauts et laisse l'énergie vide.

La commande est confirmée par l'acquittement **et** l'état de marche, pas par la vitesse : pendant
l'amorçage, la pompe tourne à sa propre vitesse, jusqu'à 120 % et 25 minutes. Pour la même raison, la vitesse
mesurée n'est jamais adoptée comme consigne. Après une coupure RS485 d'environ une minute, la pompe
reprend sa vitesse locale ; Flow.io affiche alors la vitesse réelle et n'impose pas à nouveau l'ancienne
consigne de lui-même.

Les défauts, la puissance et l'énergie figurent dans `telemetry` (MQTT et page web). Home Assistant reçoit
aussi la puissance et, en V1.5, l'énergie. Ces mesures n'ont pas d'identité dans le catalogue de données,
dont la banque d'équipement est pleine : elles ne sont donc pas disponibles dans l'historique Flow.io.

**Speck BADU VS** (modèle 5) et **Emaux SPV/EPV** (modèle 6), Modbus RTU standard, vitesse en tr/min.
Profils établis d'après les notices, **non testés sur une vraie pompe** :

| | Speck BADU Prime Neo VS, Prime Eco VS, EV Delta VS | Emaux SPV / EPV |
|---|---|---|
| Ligne | 19200 bauds, 8N1 | 9600 bauds, 8N1 (format absent de la notice) |
| Adresse à régler sur la pompe | **1** | **1** (2 d'origine sur la SPV150) |
| Marche / arrêt | 40000 : 1 / 0, sur front | 8 : 1 / 2 |
| Consigne | 40004, 600 à 3000 | 9, 800 à 3400 |
| État | vitesse mesurée supérieure à 50 | entrée 3, bit 0 |
| Vitesse mesurée | 40003 | entrée 1 |
| Puissance (W) | 40015 | entrée 2 |
| Défaut | 40005 (code) | entrées 4 (présent) et 5 (code) |
| Consigne initiale | 2850 | 2900 |

Adresses telles qu'envoyées sur le bus : la notice Speck numérote à partir de 40001. Écritures en fonction 06,
lectures en 03, entrées Emaux en 04. La fonction d'écriture attendue par Speck n'est pas documentée.
Sur la pompe, activer la commande RS485 ; une Speck doit rester en mode vitesse (40062 = 0), que Flow.io ne
modifie pas. Pour l'Emaux, le code de défaut 0 est un vrai défaut : seul l'indicateur « présent » fait foi.
Comme pour l'InverPro, la commande est confirmée par l'état de marche et non par la vitesse. Le comportement
de ces pompes après une coupure RS485 n'est pas documenté.

Sources : notices [Speck Prime Neo VS](https://cms.speck-pumps.com/product-file/PDB_BADU%20Prime%20Neo%20VS_09-2024.pdf)
et [Emaux SPV RS485](https://www.poolspa.co.th/wp-content/uploads/2023/01/P_S-MANUAL-Pump-EMAUX-SPV-RS485-MODBUS-manual-v1.0-English.pdf).

**PAC PHNIX PC1002/PC1004** (modèle 7) et **PAC Fairland InverX / Inverter Plus** (modèle 8), Modbus RTU
standard, 9600 bauds, 8N1, adresse **1**. Profils établis d'après des intégrations qui fonctionnent chez leurs
auteurs, **non testés avec Flow.io** :

| | PHNIX | Fairland (cartes MWH216 / MWH298) |
|---|---|---|
| Raccordement | prise **CN13** de la carte, jamais CN8 (afficheur) | prise du module WiFi (B, A, GND) |
| Marche | registre 1011 | bobine 0 (fonctions 01 et 05) |
| Mode | 1012 : 0 froid, 1 chaud, 2 auto | 0 : 0 auto, 1 chaud, 2 froid |
| Consigne froid / chaud / auto | 1135 / 1136 / 1137, en 0,1 °C | 4 / 3 / 2, brut = 2 × °C + 60, au degré entier |
| Plage acceptée par Flow.io | 10 à 40 °C | 12 à 40 °C |
| Contact de débit | 2034 bit 2 (1 = pas de débit) | défaut E3 |
| Défauts | 2074 à 2077 | entrées 48 à 95 (fonction 02) |
| Mesures | 2019 à 2022, 2045 à 2050 | registres d'entrée 0 à 11 (fonction 04) |

Sur ces PAC, l'adresse 1 entre en conflit avec une pompe Speck ou Emaux du même bus : il faut en changer une.
Flow.io n'écrit que la marche, le mode et la consigne du mode choisi, et seulement lors d'une commande, car la PAC
enregistre ses réglages en mémoire permanente. Le mode n'est écrit que s'il diffère. Une PAC qui refuse un mode
ou une consigne hors de sa propre plage laisse la commande en échec.

Les changements faits au panneau sont repris comme pour la Polytropic. Après un changement de mode, la consigne
n'est reprise qu'une fois relue dans le registre du nouveau mode. Sans dépendance configurée, la marche exige une
lecture récente du débit. Il faut tout de même déclarer la pompe de filtration comme dépendance : le défaut E3
d'une Fairland arrêtée peut ne refléter aucun débit réel. Un défaut de débit est affiché, mais ne bloque pas le
démarrage quand une dépendance est satisfaite : ces PAC se protègent et repartent seules.
`65535` (sonde PHNIX en défaut) s'affiche −0,1 °C.

Sources : [EvoHeat sur CN13 et table du fabricant](https://github.com/HeapsGo0d/pool-heater-rs485-controller),
[VBIV PC1004](https://github.com/fleuke/VBIV-Fairland-Norsup-ha),
[Fairland](https://github.com/King007t/esphome-fairland-heatpump).

La vitesse demandée est persistée dans le ConfigStore, par équipement :
`pdm/pdN.requested_rpm` (clé NVS `actN_rpm`). Les commandes de vitesse passent
par cette configuration avant de modifier la cible du pilote ; un échec
d'enregistrement rejette la nouvelle consigne. Un arrêt conserve cette vitesse,
et les lectures de RPM ne la remplacent jamais. Au premier démarrage après mise
à jour, sans consigne enregistrée, la valeur du profil est utilisée (2900 RPM
pour AquaGem, 100 % pour InverPro). Une valeur enregistrée incompatible avec le nouveau pilote est
signalée dans le journal et remplacée par la valeur initiale de ce pilote.

Au reboot, la vitesse est restaurée avant l'envoi de la cible ; la décision de
marche reste soumise à la logique métier et aux sécurités. La pompe accepte la
commande immédiatement, mais son retour RPM peut rester à la vitesse de
démarrage pendant 60 secondes. Le bit d'état confirme donc la marche
indépendamment de la vitesse : la commande reste en `Confirming` jusqu'à ce que
l'état **et** les RPM correspondent. Une nouvelle vitesse pendant cette période
est envoyée immédiatement sans prolonger le délai de démarrage. Si l'acquittement
est perdu, le pilote vérifie la commande par lecture pendant cette période.

Un arrêt physique observé après confirmation de marche provoque une nouvelle
réconciliation, après réévaluation des sécurités. Une divergence RPM persistante
après les 60 secondes déclenche une réémission espacée d'au moins 5 secondes.
Après une interruption assez longue pour périmer les observations, la première
lecture de marche ouvre une nouvelle fenêtre de 60 secondes, l'ancienneté du
démarrage de la pompe étant inconnue. Un arrêt demandé annule immédiatement
toute commande de marche ou de vitesse en attente.

La valeur des deux octets réservés de la requête de lecture n'est pas spécifiée :
le codec émet `00 00`. Les échanges capturés confirment cette requête avec les octets réservés à zéro.
Aucune détection permissive d'ordre du CRC ou de variante de réponse n'est effectuée.
Aucun pas de 50 RPM n'est imposé, car il ne figure pas dans cette documentation.
Exemples de requêtes complètes : lecture `AA C3 07 D1 00 00 0D 4D`,
1700 RPM `AA D0 0B B9 06 A4 08 19`, arrêt `AA D0 0B B9 00 01 CB C2`.

**Polytropic**, d'après `Modbus table for IV... (for external Gateway) v6.pdf` :

- Adresse par défaut 17, 9600 bauds, 8N1, Modbus standard `03`/`06`.
  Le profil intégré suppose l'adresse d'usine (le constructeur permet de la modifier).
- Registre 1000 : bits 0–3 pour le mode, bit 4 pour ON/OFF, bits 5–15 à zéro.
  Marche retenue : bit 4 à 1 ; arrêt : mot à zéro. La polarité du bit 4 reste à vérifier
  sur banc, le tableau indiquant ON/OFF sans détailler les deux valeurs.
- Modes marche : Auto `0x11`, Cooling Smart/Boost/Eco `0x12`/`0x13`/`0x14`,
  Heating Smart/Boost/Eco `0x15`/`0x16`/`0x17`. Mode initial : Heating Smart.
- Consigne 1001 en dixièmes de °C ; domaine documentaire 0–60 °C, démarrage 25 °C.
  Avant chaque nouvelle consigne, lecture du maximum réel au registre 58
  (250–600 bruts, soit 25–60 °C). Ce registre est également en dixièmes de °C :
  la réponse capturée `01 40` correspond à 32 °C. Une consigne supérieure est
  refusée sans écriture ; l'arrêt reste possible.
  À l'arrêt, le pilote acquitte d'abord l'arrêt au registre 1000, puis vérifie la limite
  et écrit la consigne au registre 1001 sans commande de marche. La cible complète
  n'est déclarée appliquée qu'après acquittement de la consigne ; la lecture suivante
  confirme la valeur réellement retenue par la PAC.
- Retour critique : registre 1000 pour l'état ON/OFF et 1001 pour la consigne relue.
  Cela confirme l'état déclaré par la PAC, pas la rotation physique du compresseur.
- Télémétrie des températures, états, tension en V et courant en A.

Pour les machines produites à partir de 2022, le constructeur exige de déconnecter
la passerelle Polyconnect, avec perte des services associés. Seules les adresses
publiées sont utilisées. Aucun scan de registres n'est effectué.

### Ancien format générique Modbus RTU

Exemple de format, **adresses de registres illustratives à remplacer par celles du constructeur** :

```json
{
  "kind":3,
  "unit":0,
  "minimum":0,
  "maximum":100,
  "startup":60,
  "serial":{
    "bus":0,
    "address":1,
    "baud":9600,
    "parity":0,
    "stop_bits":1,
    "protocol":0,
    "run":{"address":0,"function":6},
    "setpoint":{"address":1,"function":6},
    "has_feedback":true,
    "status":{"address":2,"function":3},
    "feedback":{"address":3,"function":3},
    "run_value":1,
    "stop_value":0,
    "running_mask":1,
    "raw_per_unit":10,
    "feedback_gain":0.1,
    "timeout_ms":300,
    "poll_ms":1000,
    "stale_ms":5000,
    "retries":1,
    "quiet_ms":5,
    "late_guard_ms":100
  }
}
```

- `kind` : `0` relais, `1` paliers, `2` analogique, `3` RS485.
- `unit` : `0` vitesse %, `1` puissance %, `2` °C, `3` RPM. La fonction de l'appareil doit effectivement accepter cette grandeur.
- `parity` : `0` aucune, `1` paire, `2` impaire ; stop bits `1` ou `2`.
- `protocol=0` : Modbus RTU standard, lecture `3/4`, écriture `6/16`.
- Conversion écriture : `raw = round(setpoint * raw_per_unit + raw_offset)`, registre non signé 16 bits. Les limites doivent tenir dans `0..65535`.
- Conversion lecture : `value = raw * feedback_gain + feedback_offset`.
- `poll_ms` est l'intervalle entre deux lectures alternées état/consigne, pas la période de l'ensemble des mesures.
- `stale_ms` doit couvrir au minimum `2 * poll_ms + timeout_ms` et être dimensionné pour la charge du bus.
- Sans retour, les écritures marche/arrêt **idempotentes** sont renouvelées à `poll_ms`. L'état reste estimé ; l'acquittement ne prouve pas la rotation.

### Codes constructeur `0xC3` / `0xD0`

`protocol=1` sélectionne explicitement **Vendor Register RTU**. Ce format conserve adresse esclave, registres big-endian et CRC Modbus. Il n'applique pas le bit d'exception Modbus aux codes constructeur.

Chaque opération définit `function` (octet en décimal dans JSON) et `layout` :

| Layout | Requête | Réponse attendue |
|---|---|---|
| `0` | registre + nombre de registres | nombre d'octets + valeurs |
| `1` | registre + valeur | écho registre + valeur |
| `2` | registre + nombre + nombre d'octets + valeurs | écho registre + nombre |

Par exemple : `"status":{"address":2,"function":195,"layout":0}` et `"setpoint":{"address":1,"function":208,"layout":1}`.

Un protocole ayant un autre checksum, préambule, adressage, encodage numérique ou format d'acquittement nécessite un codec adapté. Le logiciel ne déduit pas ces propriétés du seul code de fonction et ne prétend pas prendre en charge un constructeur non documenté.

### Réponses constructeur avec écho du registre

Chaque opération peut définir `response` indépendamment de sa requête `layout` :

- `response=0` : format historique du tableau ci-dessus (valeur par défaut).
- `response=1` : `esclave | fonction | registre MSB | registre LSB | nombre d'octets | valeurs big-endian | CRC bas | CRC haut`.

Le second format est autorisé uniquement avec `protocol=1`, en lecture ou écriture simple. Pour un registre, la réponse compte exactement neuf octets et la valeur occupe les indices 5 et 6. Le codec vérifie adresse esclave, fonction, registre retourné, compteur, longueur exacte et CRC ; un acquittement d'écriture doit aussi restituer la valeur envoyée. Il n'y a ni détection automatique de variante ni acceptation d'un en-tête inconnu. Les exceptions Modbus restent réservées à `protocol=0`.

### Commande unifiée, quantification et retour numérique

| Champ série | Valeurs et comportement |
|---|---|
| `control` | `0` : consigne puis marche séparée ; `1` : écrire la consigne de marche ou `stop_value` directement dans l'opération `setpoint`. L'opération `run` est inutilisée dans ce dernier cas. |
| `raw_step` | Pas entier positif du registre, `1` par défaut. Les valeurs de marche sont des multiples de ce pas dans les limites configurées. |
| `raw_rounding` | `0` : au plus proche, demi-pas vers le haut ; `1` : vers le bas. L'arrondi reste borné aux pas admissibles entre minimum et maximum. |
| `running_source` | `0` : masque `running_mask` lu par `status` ; `1` : retour décodé strictement supérieur à `running_threshold`. Dans ce dernier cas, une seule lecture `feedback` fournit vitesse et marche. |
| `feedback_type` | `0` : entier non signé ; `1` : entier signé sur 16 bits en complément à deux, avant gain et offset. |

`stop_value` est envoyé tel quel, sans conversion ni quantification. En commande unifiée, il ne peut pas être une valeur de marche admissible. Un arrêt reste prioritaire. Sans retour, le renouvellement écrit de nouveau la vitesse courante, jamais une valeur fixe de marche. `applied.setpoint` et les estimations reflètent la valeur quantifiée, tandis que `setpoint` conserve la demande utilisateur.

### Modes de fonctionnement et PAC

Pour l'équipement affecté à `poollogic/devices.heater_slot` et déclaré en °C,
`poollogic/heater.heater_setpoint` est l'unique consigne persistante. PoolDevice
la charge avant sa première application et la synchronise à chaque cycle,
indépendamment de l'automatisme, de la marche et des forçages. Les commandes
directes de consigne mettent à jour cette même valeur via `PoolConfigurationService` ;
un échec de sauvegarde refuse la nouvelle cible. Une commande de température
seule conserve la demande ON/OFF et le mode. Les autres équipements gardent
leur propre cible.

La consigne relue sur une PAC Polytropic ne remplace jamais celle de Flow.io.
Un retour à 25 °C après redémarrage, ou un changement au clavier physique,
entraîne une réapplication de la cible après contrôle de la limite constructeur.
Les tentatives de correction sont espacées d'au moins 5 secondes ; les lectures
continuent et les écritures restent soumises au gel et aux sécurités existantes.
Aucune écriture NVS ne résulte de ces corrections : seule une nouvelle consigne
Flow.io modifie la configuration persistante. Le clavier de la PAC ne doit pas
servir à régler la température cible.


`run_modes` est une liste facultative d'au plus huit objets `{"label":"Heating Eco","value":120}`. Les libellés (23 octets maximum) et valeurs doivent être uniques ; aucune valeur ne peut être le code d'arrêt. Cette liste est réservée à `control=0`. Le mode initial est l'index `0` ; sans liste, `run_value` reste utilisé. La consigne thermique est écrite avant la commande de marche/mode.

`pooldevice.mode`, args `{"slot":7,"value":2}`, sélectionne l'index du mode sans démarrer un appareil arrêté. `pooldevice.write` accepte aussi `mode` et `setpoint` pour une commande atomique. Les snapshots exposent les libellés dans `modes`, la demande dans `mode` et le mode acquitté dans `applied.mode`. Ce dernier n'est pas une confirmation physique du mode actif.

Le Web propose une liste de modes ; Home Assistant reçoit un `select`. Les unités RPM sont affichées sur le Web et dans le `number` Home Assistant. Pour le rôle chauffage en automatique, `PoolLogic` transmet sa consigne à un équipement déclaré en °C, en conservant le mode sélectionné. Un changement de température en cours de chauffe est transmis sans attendre un arrêt/redémarrage, à cadence bornée. Les relais et les autres unités conservent leur comportement.

`telemetry_profile=1` active la carte de registres PAC Poly, exclusivement en Modbus standard. Deux blocs sont lus à basse priorité : `500..523` et `1000..1001`. La lecture utilise `0x03` ; aucun registre `60..61` n'est interrogé. Les températures sont signées, en dixièmes de degré. Les indicateurs du registre 500 et le dégivrage sont exposés comme booléens. Sont aussi publiés les ouvertures EEV (`504..505`), les vitesses brutes et niveaux de ventilateurs (`506..509`), les fréquences cible/actuelle (`517..518`) et les temps compresseur (`519..520`). Les vitesses des ventilateurs n'ont pas d'unité confirmée ; les unités et le comportement des compteurs temporels restent à valider sur la PAC concernée. La tension est exprimée en V ; le courant du registre 522 est converti des dixièmes d'ampère en A (45 brut → 4,5 A). Cette échelle, non explicitée dans la table v6, est corroborée par l'[intégration Polytropic IVS/IVN](https://github.com/verwilst/hass-integration-polytropic-heatpump/blob/main/custom_components/polytropic_heatpump/coordinator.py) et reste à valider par comparaison sur la PAC installée. Le registre 1000 est également publié comme `control_word` brut. Les mots d'alarme `501..503` restent disponibles ainsi que leurs indicateurs nommés dans le détail Web/HA ; ils ne créent pas une mesure et une identité de formule pour chaque bit.

La télémétrie apparaît dans `rt/pdm/state/pdN.telemetry`, dans le détail Web et dans les attributs du capteur diagnostic Home Assistant. Une mesure absente ou périmée vaut `null`. `telemetry_error` indique le résultat du dernier échange de diagnostic ; les valeurs non disponibles restent `null` même après la réussite d'un autre bloc. Une erreur de diagnostic ne confirme ni n'invalide à elle seule la marche : celle-ci garde son propre retour critique.

Les lectures de diagnostic alternent avec le retour critique. Avec ce profil, `stale_ms` doit couvrir au moins `4 * poll_ms + timeout_ms` et `telemetry_stale_ms` au moins `4 * poll_ms + timeout_ms` (30 secondes par défaut). Ces minima doivent encore être augmentés selon la charge du bus et les réessais. Le gel des écritures gèle également les nouveaux échanges série et laisse les mesures expirer.

### Exemples des profils intégrés

- [AquaGem](../examples/rs485/aquagem-candidate.json)
- [Polytropic](../examples/rs485/heatpump-poly-candidate.json)

La commutation 1200/9600 bauds sur la même paire exige une validation avec les deux
équipements raccordés. Ces fichiers ne modifient pas automatiquement la configuration NVS.

Les estimations de débit doivent passer par la courbe calibrée `flow_curve` en **L/h** (le prototype emploie des L/min). Aucune puissance électrique mesurée ni régulation hydraulique réelle n'est déduite des RPM. La boucle bloquante de cinq secondes et la formule de puissance non calibrée du prototype ne sont pas reprises.

### Sortie analogique

```json
{"kind":2,"outputs":[256],"minimum":0,"maximum":100,"startup":60,"gain":0.1,"offset":0,"off":0}
```

`o00..o03` (`IoId` `256..259`) sont disponibles pour les endpoints analogiques déclarés par le profil matériel avec `IOModule::defineAnalogOutput`. Ils utilisent `AnalogActuatorEndpoint`, la même registry et les snapshots `rt/io/output/oNN`. Le profil fournit une fonction d'écriture, sa plage physique et sa durée de vie.

`PwmAnalogOutput` fournit un backend PWM Arduino LEDC configurable (fréquence, résolution, maximum, valeur de démarrage). Le profil doit lui attribuer un GPIO libre ; les sorties d'expander/relais ne produisent pas de PWM. Le câblage 0–10 V / 4–20 mA, le filtrage et la conversion électrique restent externes. Aucun GPIO supplémentaire ni DAC fictif n'est activé par défaut sur la carte Waveshare.

## État, commande et sécurité

Le runtime expose `desired`, `setpoint`, `effective`, `applied`, `observed`, `quality`, `phase`, `online`, `error` et les révisions acquittées. Un `OK` de commande signifie **accepté**.

- Qualité : `0` inconnu, `1` estimé, `2` confirmé par lecture, `3` périmé.
- Phase : `0` initial, `1` en attente, `2` appliqué, `3` échec, `4` écritures gelées.
- La consigne de marche est indépendante de la valeur : zéro ne constitue pas une commande universelle d'arrêt.
- Une erreur ou un retour périmé retire l'ancienne demande de marche ; pas de reprise automatique de cette demande.
- `readActualOn` renvoie `NOT_READY` quand l'observation n'est pas exploitable. La lecture de sortie locale est estimée, pas un capteur de rotation.
- Une sortie locale indisponible invalide immédiatement l'observation, même lorsque les écritures sont gelées. Une incohérence entre les broches d'un pilote à paliers impose une nouvelle séquence de désactivation et de temps mort.
- `dependency_minimum` impose un niveau minimal aux dépendances ; `dependency_confirmed` impose un retour confirmé. Un pourcentage ne garantit pas un débit hydraulique.
- Les sorties sont réservées au démarrage, avec contrôle des alias physiques. Désactiver un équipement déjà propriétaire l'arrête sans libérer ses sorties à chaud.
- Le gel des écritures annule les opérations série en attente ; une trame déjà émise est drainée avant de libérer le bus.

Pour le dosage variable avec suivi de cuve, `flow_curve` est obligatoire et doit couvrir toute la plage : `[[0,0],[50,800],[100,2400]]` associe consigne et L/h. L'interpolation est linéaire entre points calibrés ; les volumes restent des estimations. Aucune assimilation automatique vitesse % / débit %.

## Ordonnancement RS485

File de 16 transactions, buffers de 256 octets, jusqu'à 32 registres par transaction. Priorité arrêt/sécurité puis commande puis lecture ; une demande ordinaire en attente depuis deux secondes remonte devant le trafic ordinaire plus récent. Une tentative échouée rend la main à l'arbitre avant réessai.

Seule la tâche `rs485` de `IOModule` utilise le transport. Elle tourne à un tick FreeRTOS, indépendante de l'acquisition IO. Le baud/parité/stop sont appliqués uniquement lorsque le bus est libre, après les silences et la garde contre les réponses tardives. L'annulation par un client ne tronque jamais une émission active.

Changer le baud de l'ESP32 ne garantit pas la coexistence électrique/protocolaire d'appareils différents sur la même paire : cette combinaison doit être vérifiée sur le banc réel. Des appareils bavards ou incompatibles nécessitent des segments distincts. Le firmware actuel ne déclare qu'un UART RS485 physique, `bus=0`.

## Commandes et interfaces

- `pooldevice.write`, args `{"slot":0,"value":true,"setpoint":60}` : marche et consigne atomiques ; `setpoint` facultatif.
- `pooldevice.setpoint`, args `{"slot":0,"value":65.5}` : modifie le niveau sans démarrer l'appareil.
- Les commandes métier `poollogic.*` conservent l'arbitrage manuel/automatique de PoolLogic.
- Web : sélection de palier ou saisie numérique, observation et qualité dans le dialogue équipements.
- Home Assistant : `select` pour les paliers, `number` pour les consignes continues ; les switches utilisent les équipements indépendamment de leur raccordement.
- MQTT : snapshots `rt/pdm/state/pdN` et `rt/pdm/metrics/pdN` ; configuration `cfg/pdm/pdN`.

## Vérification

```sh
python3 -m unittest discover -s scripts/tests -p 'test_pool_actuators.py'
python3 -m unittest discover -s scripts/tests -p 'test_generate_runtimeui_manifest.py'
node scripts/tests/test_pool_setpoint_dialog.cjs
node scripts/tests/test_device_dialog_live_updates.cjs
pio run -e Flowio-waveshare-esp32-s3
```

Les tests hôtes compilent les vrais pilotes/codecs/ordonnanceur avec de faux transports. Les tests navigateur nécessitent Playwright. Les temporisations UART, retours constructeur et niveaux électriques doivent encore être validés sur le matériel raccordé ; aucun équipement réel n'a été flashé ou commandé pendant cette implémentation.
