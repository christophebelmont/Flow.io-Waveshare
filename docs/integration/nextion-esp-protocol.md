# Protocole ESP / Nextion — profil Waveshare

## Objet

Ce document décrit le contrat actuel entre `flow.io` et un écran Nextion piloté
par `HMIModule` / `NextionDriver`.

Le protocole est volontairement mixte :
- `ESP -> Nextion` : commandes Nextion natives (`.txt`, `.val`, `page ...`)
- `Nextion -> ESP` : protocole binaire compact `# <len> <opcode> <payload...>`

## Transport distant Flow Connect Display

Le profil Waveshare peut servir l'écran Nextion via Flow Connect Display en
UDP sur le port `42110`. Le format des paquets est `HmiUdpHeader` (magic `FH`,
version 7, longueur exacte et CRC16). La version reste 7 : cette mise à jour
ne modifie ni les structures ni les types de messages du protocole.

Flow Connect Display envoie un `Hello` toutes les 500 ms avant appairage,
puis des `Ping` toutes les secondes, même pendant la veille du TFT. Le bail
des deux appareils est de 4 secondes. Les paquets doivent respecter le CRC,
la longueur exacte et le sens du message ; seul le pair IP accepté peut
renouveler le bail ou acquitter une transaction. Une nouvelle IP peut
s'appairer après expiration du bail. Ce filtrage et le token CRC32 ne
constituent pas une authentification cryptographique.
Les constantes et primitives communes sont dans `HmiUdpTiming.h` et
`HmiUdpTransport.h` ; voir [l'implémentation commune](../../shared/hmi/README.md).

À chaque nouveau `Hello` accepté, y compris après reconnexion, flow.io demande
un rafraîchissement complet Home. Il republie les champs et valeurs nécessaires
à l'écran depuis l'état courant; Flow Connect Display met à jour localement
`globals.vaFlowComm.val` (1 lien confirmé, 0 lien absent), qui n'est pas envoyé
par flow.io. Un `FullRefresh` ou un réveil Nextion déclenche également ce rendu.
Les événements critiques restent acquittés et retransmis; un événement déjà
traité, identifié par son numéro de séquence, n'est pas exécuté une seconde fois
mais reçoit de nouveau son ACK.

Les budgets de réception sont de quatre datagrammes par tick côté serveur
et huit côté client. Les retransmissions fiables conservent leur séquence
et utilisent un délai croissant de 150 ms à 2 s, sans limite de tentatives. La lecture RTC distante conserve le contrat synchrone historique,
avec un délai maximal ramené à 200 ms; les heartbeats et retransmissions sont
servis pendant cette attente.

Le port série utilisé par le profil Waveshare est `Serial2` sur `RX44 / TX43` à `115200` bauds. Cette affectation provient de `src/Board/WaveshareBoard.h` et est résolue par `src/Board/BoardSerialMap.h`. Le transfert TFT utilise 460 800 bauds sur les deux cibles et restaure le débit normal ; voir [la référence OTA](nextion-ota.md). Le [transport actif](../hmi-nextion-boot-transport.md) est choisi au démarrage.

## Principes

- Les valeurs métier affichées (`pH`, `ORP`, températures, message d'erreur)
  sont formatées côté ESP puis envoyées vers des variables texte globales.
- L'heure affichée est formatée côté ESP puis envoyée vers `tTime.txt`. La date
  reste calculée localement par le Nextion depuis son RTC; l'ESP fournit le
  texte du jour de semaine et du mois.
- Les états discrets et indicateurs compacts sont envoyés en `.val`.
- L'écran Nextion ne conserve pas l'état de l'application : il émet des intentions ou des
  commandes UI, puis `flow.io` rafraîchit l'affichage à partir du `DataStore`,
  du `ConfigStore` et des états runtime.
- Les objets Nextion utilisés par l'ESP doivent être considérés comme faisant
  partie du contrat de firmware HMI.

## Objets Nextion pilotés par l'ESP

### Page Home

Variables texte globales :
- `globals.vaVersion.txt`
- `globals.vaWaterTemp.txt`
- `globals.vaAirTemp.txt`
- `globals.vaPhValue.txt`
- `globals.vaOrpValue.txt`
- `globals.vaDayText.txt`
- `globals.vaMonthText.txt`
- `globals.vaErrMsg.txt`

Objets numériques :
- `vapHPercent.val`
- `vaOrpPercent.val`
- `globals.vaStates.val`
- `globals.vaAlarms.val`
- `globals.vaFlowComm.val` (géré localement par Flow Connect Display : `1`
  quand la communication Flow.io est confirmée et active, `0` sinon)

Sémantique :
- `globals.vaVersion.txt` : version du TFT au format `M.m.p`, 1 à 2 chiffres
  par segment, par exemple `6.0.0`; longueur maximale `8` caractères
- `globals.vaWaterTemp.txt` : exemple `27.4°C`
- `globals.vaAirTemp.txt` : exemple `21.8°C`
- `globals.vaPhValue.txt` : exemple `7.18`
- `globals.vaOrpValue.txt` : exemple `650`
- `globals.vaDayText.txt` : jour de semaine, exemple `Vendredi`
- `globals.vaMonthText.txt` : mois, exemple `Avril`
- `globals.vaErrMsg.txt` : message court, limite recommandée `31` caractères
- `vapHPercent.val` : jauge `0..280`, `140` à la consigne pH
- `vaOrpPercent.val` : jauge `0..280`, `140` à la consigne ORP
- `globals.vaStates.val` : bitmap d'état compact
- `globals.vaAlarms.val` : bitmap d'alarmes compact

### Home Nextion 3,5″ : eau et air extérieur

Le profil NX4832K035_011 (480×320) reprend désormais les deux mesures
présentes sur les versions 5″/7″ : `tWaterTemp.txt` et
`tAirTemp.txt` affichent les valeurs globales
`globals.vaWaterTemp.txt` et `globals.vaAirTemp.txt`.
La mise à jour est locale à la page Home via `bUpdateGauge.down`,
notamment après le réveil. Le nouveau composant `tAirTemp` est
ajouté en dernier, sans modifier les identifiants des composants
existants ni le protocole série ESP32↔Nextion.

### Bitmap `globals.vaStates`

Bits actuellement utilisés :
- bit `0` : filtration ON
- bit `1` : pompe pH ON
- bit `2` : pompe ORP ON
- bit `3` : filtration automatique autorisée (Auto ou Hiver)
- bit `4` : régulation pH autorisée (Auto et correction active)
- bit `5` : régulation ORP autorisée (Auto et Chlore/Brome)
- bit `6` : mode hiver
- bit `7` : WiFi connecté
- bit `8` : MQTT connecté
- bit `9` : robot ON
- bit `10` : éclairage ON
- bit `11` : chauffage ON
- bit `12` : remplissage ON

**Nextion Enhanced NX4832K035_011 / 7.0.0 (RSSI Wi-Fi réel)** : les bits
`16..18` de `globals.vaStates.val` portent un niveau de 0 à 4, calculé
par l'ESP32 à partir de `WiFi.RSSI()`. L'ancien bit 7 (« réseau connecté »)
et le bit 8 (« MQTT prêt ») restent inchangés :

| Valeur | Mesure RSSI de la station | Couleur |
|---|---|---|
| 0 | Déconnecté / aucune mesure | Gris |
| 1 | ≤ −85 dBm | Rouge |
| 2 | −84 à −76 dBm | Jaune / ambre |
| 3 | −75 à −68 dBm | Cyan |
| 4 | ≥ −67 dBm | Vert |

Le niveau est mis à jour via la publication périodique Home (10 secondes)
et les événements de réseau, sans nouvelle commande série. Il reste à 0
si le Wi-Fi n'est pas associé, même si Ethernet est disponible. La mise à
jour visuelle nécessite **le firmware ESP32 et le TFT Nextion assortis** ;
les écrans précédents ignorent ces bits libres.

### Bitmap `globals.vaAlarms`

Bits actuellement utilisés :
- bit `0` : niveau eau bas
- bit `1` : bidon pH bas
- bit `2` : bidon chlore bas
- bit `3` : alarme temps max pompe pH
- bit `4` : alarme temps max pompe ORP
- bit `5` : alarme PSI


### Indication du mode sur Origin et Anim

Le skin **Anim** reprend la sémantique du mode définie dans le HMI
maître **Origin** : aucun nouvel identifiant ni message UDP n'est requis.
Le champ natif `pageHome.tMode.txt` est visible et rafraîchi par
`bUpdateBt` à partir de `globals.vaStates.val` :

- `Manuel` : bit 3 = 0, bit 6 = 0 ;
- `Auto` : bit 3 = 1, bit 6 = 0 ;
- `Hiver` : bit 3 = 1, bit 6 = 1.

Flow.io définit le bit 3 pour la filtration automatique en modes
`Automatic` **et** `Winter` ; le bit 6 distingue `Winter`.
Cette indication est **indépendante** du bit 0 (filtration réellement
en marche). Le nom `tMode` et les événements de Christophe restent
intacts. Le contrôle tactile `animMode`, distinct de celui de la pompe,
réutilise l'action existante de cycle de mode `0x0A`.

### Extension opt-in skin Anim (Nextion 5"/7", 800 × 480)

Cette extension **ne change pas UDP v7**, les opcodes, les payloads, les
identifiants de Home existants ni le HMI maître **Origin**. Les neuf
`HmiHomeTextField` supplémentaires utilisent le message UDP `HomeText`
existant (type 10, champ `field:uint8`, chaîne de 32 octets maximum).
Le Remote Display doit disposer du décodeur de commandes Anim pour y accéder.

**Négociation par page (obligatoire)** : `pageHome` du HMI **Anim**
envoie dans cet ordre :

```text
printh 23 02 50 00
printh 23 03 60 12 01
printh 23 03 60 03 00
```

- `0x60/0x12` : `HomeAnimCapabilities`, version de capacités `1`
  (pas une commande de pilotage).
- Le premier événement `PAGE=HOME` invalide l'ancienne capacité.
- Sans annonce explicite, **aucun champ additionnel** n'est envoyé :
  Origin, le Nextion 3,5" et les TFT anciens conservent leur protocole.
- Déconnexion / reconnexion Remote Display : le HMI Anim renégocie
  l'extension lors de son entrée sur Home ; le rafraîchissement complet
  est également redemandé au retour de session.
- Les valeurs manquantes, périmées, non configurées ou ambiguës sont
  la chaîne `--` : ne jamais afficher les valeurs fictives du dessin.

| ID UDP HomeText | Variable globale Nextion | Donnée | Chaîne transmise (sans unité) |
| --- | --- | --- | --- |
| 9 | `globals.vaAnPrBar.txt` | Pression absolue eau | `1.40` (bar, 2 décimales) |
| 10 | `globals.vaAnM3.txt` | Volume cumulé compteur | `1234.560` (m³, 3 décimales) |
| 11 | `globals.vaAnPHpc.txt` | Bidon correcteur pH | `75` (% 0–100) |
| 12 | `globals.vaAnORpc.txt` | Bidon traitement | `60` (% 0–100) |
| 13 | `globals.vaAnWX.txt` | Code météo | `--` tant qu'aucun fournisseur vérifié n'est raccordé |
| 14 | `globals.vaAnFlow.txt` | Débit instantané | `12.60` (m³/h, 2 décimales) |
| 15 | `globals.vaAnRPM.txt` | Vitesse mesurée de filtration | `1650` (tr/min, l'écran ajoute « RPM ») ou `60 %` (pompe pilotée en %) |
| 16 | `globals.vaAnPACsp.txt` | Consigne demandée chauffage PAC | `28.0` (°C, 1 décimale) |
| 17 | `globals.vaAnIdx.txt` | Index du compteur d'eau (mode 1) | `123456` (nombre entier d'impulsions, éditable dans Flow.io) |

**Origine et validité des valeurs :**

- Pression : entrée analogique `poollogic/sensors.psi_io_id`, convertie
  en bar uniquement si son unité déclarée est `bar` ou `psi`.
- **Index compteur** : `ValueIds::Digital + i`, lecture `UInt64`
  entière, valide, persistante dans le mode 1 (configurable via
  `io.counter.set`). La donnée reçue est l'index d'impulsions, et non le
  volume converti ; elle n'est jamais arrondie en `float`.
- **Volume cumulé en m³** : `ValueIds::Total + i` du même
  `water_counter_io_id`. En **mode 1**, `C0` est le coefficient
  multiplicateur **litres par impulsion** ; `Total = index × C0`
  en litres. L'afficheur divise ce total par 1000 pour présenter les
  m³ avec trois décimales. Les valeurs sont acceptées seulement si la
  source du total est bien ce compteur, si `C0` est strictement
  positif et si la valeur est valide. La métadonnée du total affine
  peut avoir une unité vide ; dans ce cas, la convention mode 1
  `L/impulsion` documentée par Flow.io s'applique.
- Le **mode 2** calcule uniquement un débit instantané : ni index
  persistant ni total ne sont exposés. Les deux champs sont alors `--`,
  sans créer de compteur fictif.
- Débit instantané : `ValueIds::ConvertedRate` de
  `water_counter_io_id`, converti à l'affichage en m³/h à partir des
  unités configurées `l/min`, `l/h`, `m3/min`, `m3/h`. **Le binding
  du débitmètre séparé doit être configuré** si ce n'est pas le même capteur ;
  on n'invente pas de correspondance.
- Niveaux : `InternalAnalogSources::TankMetric::FillPercent` des slots
  de doseuses, valeurs estimées à partir de la capacité déclarée et de
  la consommation suivie ; pas une mesure de hauteur physique.
- Filtration RPM : `SerialEquipmentValues::Observed` du périphérique
  de filtration, uniquement lorsque la mesure est fraîche, valide et
  déclarée en `rpm`. Aucun retour matériel = `--`.
- Consigne PAC : `poollogic/heater.heater_setpoint` (consigne
  *demandée*, pas la température effectivement mesurée par la PAC).
- Météo : source encore non raccordée ; `--` jusqu'à publication
  d'une observation météorologique valide et horodatée.

**Action supplémentaire `HOME_ACTION`** : `printh 23 03 60 11 01`
demande `HomeHeaterToggle`. Flow.io lit l'état réel du chauffage,
appelle `pooldevice.write` et garde les sécurités/interverrouillages
existants. L'écran n'anticipe pas l'état ON/OFF : il le relit via le
bit 11 de `globals.vaStates`. Les valeurs des boutons pH, ORP et
filtration restent inchangées.

> Cette extension ne constitue pas un nouveau firmware Origin. Les neuf
> variables supplémentaires sont ajoutées exclusivement à la génération
> dérivée du HMI Anim. Les deux valeurs du compteur disposent de
> deux champs texte distincts `pageHome.tAnIdx` et
> `pageHome.tAnM3`, actualisés depuis les variables globales. Ces
> chiffres ne doivent jamais être figés dans le PNG.

### Page de configuration

Le driver rend la configuration sur la page `pageCfgMenu` après réception
de l'annonce de page `printh 23 02 50 0A` (ou variante contextualisée
`printh 23 06 50 0A <ctx_ref_u32_le>`) depuis Nextion.
Le modèle côté ESP est volontairement léger en RAM : il ne garde pas de cache
complet des modules ou des lignes, et reconstruit la page courante à la demande
depuis le `ConfigStore`.

- `tPath`
- `bHome`
- `bBack`
- `bValid`
- `bPrev`
- `bNext`
- `nPage`
- `nPages`
- `tL0` .. `tL5`
- `tV0` .. `tV5`
- `bR0` .. `bR5`
- `vaEditType0` .. `vaEditType5` (variables locales de `pageCfgMenu`)
- `vaCtxRef` (variable locale numerique de `pageCfgMenu`)

Sémantique :
- `tPath` : breadcrumb courant
- `tLx` : libellé de ligne et zone tactile d'entrée dans une branche
- `tVx` : dual-state button utilisé comme valeur de ligne en mode édition;
  masqué en mode browse
- `bRx` : zone tactile/action spéciale de ligne, visible uniquement si la
  ligne existe
- `bValid` : réservé ; dans le modèle léger actuel, les changements simples
  sont appliqués immédiatement clé par clé au `ConfigStore`
- `vaEditTypeN.val` : type de saisie clavier pour la ligne `N`
  - `0` : texte
  - `1` : entier
  - `2` : decimal/float
  - `3` : booleen
- `vaCtxRef.val` : token de contexte courant fourni par flow.io pour permettre
  un retour clavier vers la vue exacte en cours d'edition.
- Mode browse : seuls les topics immédiats sont affichés dans `tLx`.
- Mode édition : les attributs de la branche sélectionnée sont affichés dans
  `tLx/tVx`; un refresh léger des valeurs est fait toutes les `5s`.
- Pour une valeur non-switch, flow.io envoie `tsw tVx,0`, `tVx.val=0` puis
  `tVx.txt`.
- Pour un `Switch`, flow.io envoie `tsw tVx,1`, `tVx.val=0/1` puis
  `tVx.txt=" OFF"` ou `tVx.txt=" ON"`.

## Protocole Nextion -> ESP

## RTC Nextion

L'écran Nextion expose une RTC locale utilisée comme source de secours pour
flow.io lorsque l'heure NTP n'est pas disponible au boot.

Registres RTC Nextion utilisés :
- `rtc0` : année, par exemple `2026`
- `rtc1` : mois `1..12`
- `rtc2` : jour `1..31`
- `rtc3` : heure `0..23`
- `rtc4` : minute `0..59`
- `rtc5` : seconde `0..59`

Séquence au boot côté ESP :
- si l'heure ESP est déjà synchronisée NTP, l'ESP ne lit pas la RTC Nextion ;
- si WiFi ou NTP est désactivé, l'ESP lit immédiatement `rtc0..rtc5` ;
- si WiFi et NTP sont actifs mais que l'heure n'est toujours pas synchronisée
  après `30s`, l'ESP lit `rtc0..rtc5` ;
- si la lecture RTC est valide, `TimeService` est réglé depuis cette heure et
  les fonctions métier peuvent utiliser le scheduler normalement ;
- tant que l'heure provient de la RTC Nextion, elle est marquée comme source
  externe et n'est pas utilisée pour réécrire immédiatement la RTC Nextion.

Synchronisation ESP -> Nextion :
- dès que l'ESP obtient une heure synchronisée, il écrit `rtc0..rtc5` pour
  remettre la RTC Nextion à l'heure ;
- ensuite, tant que l'heure ESP reste synchronisée, l'ESP réécrit la RTC
  Nextion une fois par jour local ;
- les valeurs écrites sont en heure locale, pas en UTC.

Commandes Nextion utilisées par l'ESP :

```text
get rtc0
get rtc1
get rtc2
get rtc3
get rtc4
get rtc5
rtc0=<year>
rtc1=<month>
rtc2=<day>
rtc3=<hour>
rtc4=<minute>
rtc5=<second>
```

## Format binaire

Format :

```text
0x23 <len> <opcode> <payload...>
```

Où :
- `0x23` est le caractère `#`
- `len` est le nombre d'octets qui suivent
- `opcode` est le type de message
- `payload` dépend de l'opcode

Exemple :

```text
23 03 60 01 01
```

Décodage :
- `23` : début de trame
- `03` : trois octets suivent
- `60` : opcode `HOME_ACTION`
- `01` : action `FILTRATION_SET`
- `01` : valeur `true`

## Opcodes supportés

### `0x50` : `PAGE`

Payload :
- `page_code` (`uint8`, code protocolaire choisi cote Nextion)
- optionnel : `ctx_ref` (`uint32` little-endian) pour reprise de contexte menu

Usage :
- utilisé par Nextion pour informer l'ESP de la page actuellement affichée
- `page_code=0x0A` ouvre le rendu du menu configuration cote flow.io
- flow.io ne change pas la page Nextion; il rend seulement le contenu si
  `pageCfgMenu` a annonce son entree

Exemple Nextion :

```text
printh 23 02 50 0A
```

Exemple Nextion contextualisé :

```text
printh 23 06 50 0A
print globals.vaKbdCtxRef.val
```

Exemple :
- `0A` = page config

### `0x51` : `NAV`

Payload :
- `nav_id` (`uint8`)

Valeurs supportées :
- `0x01` : `HOME`
- `0x02` : `BACK`
- `0x03` : `VALIDATE`
- `0x04` : `NEXT_PAGE`
- `0x05` : `PREV_PAGE`
- `0x06` : `CONFIG_EXIT`, a envoyer dans le `Page Exit Event` de
  `pageCfgMenu` pour demander a flow.io d'arreter le rendu actif du menu

Exemple Nextion :

```text
printh 23 02 51 04
```

### `0x52` : `ROW_ACTIVATE`

Payload :
- `row` (`uint8`, `0..5`)

Exemple :

```text
printh 23 02 52 03
```

Active la ligne `3`.
En mode browse, cette commande entre dans la sous-branche affichée par `tL3`.
En mode édition, elle conserve le comportement d'action simple de la ligne
quand le widget le permet.

### `0x53` : `ROW_TOGGLE`

Payload :
- `row` (`uint8`, `0..5`)

Exemple :

```text
printh 23 02 53 01
```

Toggle la ligne `1`.

### `0x54` : `ROW_CYCLE`

Payload :
- `row` (`uint8`, `0..5`)
- `dir` (`uint8`)

Valeurs `dir` :
- `0x00` ou `0xFF` : précédent
- toute autre valeur : suivant

Exemple :

```text
printh 23 03 54 02 01
```

Fait avancer la ligne `2`.

### `0x55` : `ROW_EDIT`

Payload :
- `row` (`uint8`, `0..5`)

Exemple :

```text
printh 23 02 55 03
```

Passe en mode édition des attributs de la branche affichée par la ligne `3`.
Cette commande est prévue pour un geste/objet distinct du clic `tLx` qui, lui,
sert à entrer dans la branche.

### `0x56` : `ROW_SET_TEXT`

Payload :
- `row` (`uint8`, `0..5`)
- `text` (`bytes`, texte non terminé obligatoirement par zéro)

Exemple :

```text
printh 23 06 56 00 74 65 73 74
```

Définit la valeur texte de la ligne `0` à `test`.

Limite pratique :
- Nextion UART direct : `47` caractères utiles max (buffer `HmiEvent.text`)
- Flow Connect Display UDP : `47` caractères utiles max (payload `HmiUdpEventPayload.text`)

### `0x57` : `ROW_SET_SLIDER`

Payload :
- `row` (`uint8`, `0..5`)
- soit `value` (`uint8`, `0..255`)
- soit `value` (`float`, 4 octets natifs little-endian ESP32)

Exemple valeur courte :

```text
printh 23 03 57 00 64
```

Définit le slider de la ligne `0` à `100`.

### `0x60` : `HOME_ACTION`

Payload :
- `action_id` (`uint8`)
- `value` (`uint8`)

Actions supportées :
- `0x01` : `FILTRATION_SET`
- `0x02` : `OPERATING_MODE_SET`
- `0x03` : `SYNC_REQUEST`
- `0x04` : `CONFIG_OPEN` (compatibilite no-op cote flow.io; ne change pas la page Nextion)
- `0x05` : `PH_PUMP_SET`
- `0x06` : `ORP_PUMP_SET`
- `0x07` : `PH_PUMP_TOGGLE`
- `0x08` : `ORP_PUMP_TOGGLE`
- `0x09` : `FILTRATION_TOGGLE`
- `0x0A` : `OPERATING_MODE_CYCLE`
- `0x0B` : retiré (ancien ORP auto)
- `0x0C` : retiré (ancien pH auto)
- `0x0D` : `WINTER_MODE_SELECT`
- `0x0E` : `LIGHTS_TOGGLE`
- `0x0F` : `ROBOT_TOGGLE`
- `0x10` : `DISPLAY_WIFI_FACTORY_RESET` (consommee localement par Flow Connect Display)

Valeur :
- `0x00` : faux / OFF
- `0x01` : vrai / ON

Exemples :

Filtration ON :

```text
printh 23 03 60 01 01
```

Filtration OFF :

```text
printh 23 03 60 01 00
```

Mode auto ON :

```text
printh 23 03 60 02 01
```

Demande de resynchronisation Home :

```text
printh 23 03 60 03 01
```

Demande logique d'ouverture du menu configuration, sans changement de page
cote flow.io. Le flux recommande reste de changer la page localement cote
Nextion puis d'envoyer `PAGE=0x0A` depuis `pageCfgMenu`.

```text
printh 23 03 60 04 01
```

Forçage pompe pH ON :

```text
printh 23 03 60 05 01
```

Forçage pompe chlore (ORP) ON :

```text
printh 23 03 60 06 01
```

Toggle pompe pH :

```text
printh 23 03 60 07 01
```

Toggle pompe chlore (ORP) :

```text
printh 23 03 60 08 01
```

### Commandes toggle recommandées sur la page Home

Les toggles utilisent `HOME_ACTION` (`0x60`) avec `value=01` (valeur ignorée
pour les toggles, conservée pour homogénéité de trame).

- Filtration toggle : `printh 23 03 60 09 01`
- Cycle Manu → Auto → Hiver : `printh 23 03 60 0A 01`
- Sélection Hiver : `printh 23 03 60 0D 01`
- Eclairage toggle : `printh 23 03 60 0E 01`
- Robot toggle : `printh 23 03 60 0F 01`
- Pompe pH toggle : `printh 23 03 60 07 01`
- Pompe chlore toggle : `printh 23 03 60 08 01`

### Commande locale Flow Connect Display

La reinitialisation Wi-Fi du firmware ecran deporte est locale au Display :
elle n'est pas envoyee a flow.io. Elle efface les identifiants Wi-Fi du
Display, redemarre l'ESP, puis le portail captif revient au boot.

```text
printh 23 03 60 10 01
```

## Mapping vers les commandes ESP

Les actions Home sont routées via `CommandService` :

- `FILTRATION_SET`
  - commande : `poollogic.filtration.write`
  - payload envoyé par l'ESP :

```json
{"value":true}
```

- `OPERATING_MODE_SET`
  - commande : `poollogic.operating_mode.set`
  - payload : `{"value":0}` Manu, `{"value":1}` Auto, `{"value":2}` Hiver

- `SYNC_REQUEST`
  - ne passe pas par `CommandService`
  - demande simplement à `HMIModule` de republier toutes les données Home
- `CONFIG_OPEN`
  - ne passe pas par `CommandService`
  - compatibilité uniquement; flow.io ne change plus la page Nextion
  - le rendu du menu démarre uniquement lorsque `pageCfgMenu` envoie
    `printh 23 02 50 0A`
- `PH_PUMP_SET`, `ORP_PUMP_SET`, `PH_PUMP_TOGGLE`, `ORP_PUMP_TOGGLE`, `FILTRATION_TOGGLE`
  - commandes directes autorisées en Manu ; aucune modification des types de produit
  - en Auto/Hiver, utiliser les forçages temporaires via une interface compatible
- `OPERATING_MODE_CYCLE`
  - fait défiler Manu → Auto → Hiver → Manu
- anciennes actions `ORP_AUTO_MODE_TOGGLE` et `PH_AUTO_MODE_TOGGLE`
  - retirées, aucune mutation de configuration
- `WINTER_MODE_SELECT`
  - sélectionne Hiver
- `LIGHTS_TOGGLE`
  - inverse l'état runtime du device éclairage (`pooldevice.write`)
- `ROBOT_TOGGLE`
  - inverse l'état runtime du device robot (`pooldevice.write`)

Il n'y a pas d'ACK synchrone formel vers Nextion dans cette V1.
Le retour attendu est le rafraîchissement de l'état réel après exécution.

## Événements Touch Standard

Les événements Nextion `Send Component ID` (`0x65`) ne sont plus interprétés
par `flow.io`. Utiliser uniquement les trames `printh 23 ...` de ce document.

## Pages et identifiants recommandés

Codes protocole recommandés côté Nextion :
- `0x00` : page Home
- `0x0A` : page `pageCfgMenu`

Ces codes ne sont pas les IDs internes des pages Nextion. Ce sont seulement
les valeurs envoyées volontairement dans `printh`.

L'opcode `PAGE` peut être émis dans le `Preinitialize Event` de chaque page.
Pour `pageCfgMenu`, c'est le signal qui demande a flow.io d'ouvrir le menu et
d'envoyer le rendu courant.

Exemples :

Home :

```text
printh 23 02 50 00
```

Config :

```text
printh 23 02 50 0A
```

## Intégration Nextion recommandée

### Home

Les widgets Home peuvent rester entièrement locaux pour le rendu, mais les
boutons d'action doivent envoyer des trames binaires.

Exemples :
- bouton filtration ON : `printh 23 03 60 01 01`
- bouton filtration OFF : `printh 23 03 60 01 00`
- bouton auto ON : `printh 23 03 60 02 01`
- bouton sync : `printh 23 03 60 03 01`
- bouton paramètres : `page pageCfgMenu` cote Nextion, puis
  `pageCfgMenu` annonce son entree avec `printh 23 02 50 0A` (ou avec
  contexte `printh 23 06 50 0A` + `print <ctx_ref_u32_le>`).

### Config

flow.io ne pilote pas la navigation visuelle vers ou hors de `pageCfgMenu`.
L'écran Nextion doit changer de page localement, puis annoncer l'entrée/sortie
a flow.io.

Dans le `Preinitialize Event` de `pageCfgMenu` :

```text
printh 23 02 50 0A
```

Variante retour clavier avec contexte :

```text
if(globals.vaKbdCtxRef.val>0)
{
  printh 23 06 50 0A
  print globals.vaKbdCtxRef.val
  globals.vaKbdCtxRef.val=0
}else
{
  printh 23 02 50 0A
}
```

Dans le `Page Exit Event` de `pageCfgMenu` :

```text
printh 23 02 51 06
```

La page config peut s'appuyer sur :
- `NAV`
- `ROW_ACTIVATE`
- `ROW_EDIT`
- `ROW_TOGGLE`
- `ROW_CYCLE`
- `ROW_SET_TEXT`
- `ROW_SET_SLIDER`

Exemples :
- `bHome` : `printh 23 02 51 01`
- `bBack` : `printh 23 02 51 02`
- `bValid` : `printh 23 02 51 03`
- `bNext` : `printh 23 02 51 04`
- `bPrev` : `printh 23 02 51 05`
- `tL0` : `printh 23 02 52 00`
- `tL1` : `printh 23 02 52 01`
- `bR0` / commande édition ligne 0 : `printh 23 02 55 00`
- `bR1` / commande édition ligne 1 : `printh 23 02 55 01`
- changement switch `tV0` : `printh 23 02 53 00`
- changement switch `tV1` : `printh 23 02 53 01`
- valeur texte ligne 0 : `printh 23 <len> 56 00 <texte>`
- valeur slider ligne 0 : `printh 23 03 57 00 <valeur_0_255>`

Si `bBack` est pressé à la racine du menu, `HMIModule` considère que le menu
configuration est fermé. Le changement de page visuel vers Home doit alors être
fait localement côté Nextion, par exemple avec `page <nom_de_la_page_home>`.

Le `Page Exit Event` de `pageCfgMenu` doit aussi envoyer `printh 23 02 51 06`.
Cette trame est l'arret explicite du mode menu cote flow.io; sans elle, flow.io
peut continuer a considerer le menu actif et tenter de mettre a jour les objets
du menu.

## Limitations actuelles

- Pas de handshake de version d'affichage encore implémenté.
- Pas d'ACK binaire structuré renvoyé vers Nextion.
- `globals.vaStates` et `globals.vaAlarms` sont des contrats de firmware : toute
  modification d'ordre de bits doit être synchronisée entre ESP et Nextion.

Le [guide des modes PoolLogic](poollogic-operating-modes.md) décrit les sélecteurs
et la limite des images Nextion `.HMI`/`.tft` existantes : leur présentation Home
doit être adaptée dans Nextion Editor. Le menu dynamique utilise le nouveau contrat.
