# Flow Connect Display UDP

Le firmware `FlowConnectDisplay` pilote physiquement le Nextion en UART. Le
firmware `FlowIO` conserve la logique piscine, le modèle HMI et le traitement des `HmiEvent`.
L'échange réseau est un transport UDP binaire léger sur `WiFiUDP`, sans HTTP,
WebSocket ni JSON côté `FlowIO`.

## Profils

- `FlowIO` utilise `NextionDriver` en mode `local` (par défaut).
- `hmi/nextion/transport=remote` sélectionne le driver distant au prochain
  démarrage ; `none` désactive le transport. Aucun basculement automatique.
  Voir [la sélection du transport](../../docs/hmi-nextion-boot-transport.md).
- `FlowConnectDisplay` contient seulement Wi-Fi, logs série, config minimale,
  `NextionDriver` et `FlowConnectDisplayUdpClientModule`.

## Protocole

Le contrat canonique `HmiUdpHeader` est dans `shared/hmi/HmiWireTypes.h` ;
`HmiUdpProtocol.h/.cpp` gère le format et le CRC, `HmiUdpTransport.h` et
`HmiUdpTiming.h` les primitives et temporisations communes. Voir
[les sources partagées](../../shared/hmi/README.md) :

- magic `FH`, version `7`
- port UDP `42110`
- taille maximale `512` octets
- CRC16 Modbus sur l'en-tête sans champ CRC puis le payload

Messages principaux:

- `Hello` en broadcast depuis `FlowConnectDisplay`
- `Welcome` depuis `FlowIO`
- `Ping` / `Pong` toutes les secondes, même écran en veille ; le bail expire
  après 4 secondes sans paquet valide du pair accepté
- `HomeText`, `HomeGauge`, `HomeStateBits`, `HomeAlarmBits`
- Les écrans Nextion V1 et V2 utilisent le même transport `HomeGauge` pour les
  jauges pH/ORP. `HomeV2Needles` reste décodable pour compatibilité, mais
  FlowIO ne l'émet plus.
- `ConfigStart`, `ConfigRow`, `ConfigEnd`
- `HmiEvent` depuis `FlowConnectDisplay` vers `FlowIO`
- `RtcReadRequest`, `RtcReadResponse`, `RtcWrite`

`HomeText` transporte jusqu'à `31` caractères utiles plus le zéro terminal.
Le message d'erreur Home est donc volontairement court et publié dans
`globals.vaErrMsg.txt`.

`HmiEvent.text` transporte jusqu'à `47` caractères utiles plus le zéro
terminal. Cela permet d'éditer les champs texte du menu config sans troncature
en mode Flow Connect Display (UDP), avec la même limite pratique qu'en mode
Nextion UART direct.

`FlowConnectDisplay` lit `globals.vaVersion.txt` dans son Nextion local au démarrage.
Cette variable doit contenir une version texte au format `M.m.p` avec 1 à 2
chiffres par segment, par exemple `6.0.0` ou `12.34.56` (8 caractères max).
Quand la lecture réussit, `Hello` transporte cette version et le flag
`HMI_UDP_HELLO_FLAG_NEXTION_VERSION_VALID`. `FlowIO` applique alors la même
validation que pour un Nextion directement attaché, en comparant cette chaîne
à la version TFT attendue par le firmware.

Quand le lien est établi, `FlowConnectDisplay` relit cette version toutes les
60 secondes hors rendu de menu/configuration, puis renvoie un `Hello` unicast à
`FlowIO`. Si la version annoncée change, `FlowIO` force un rafraîchissement Home
complet et `HMIModule` relance la validation de compatibilité.

`HmiEvent` et `HomeStateBits` sont envoyés avec `ACK_REQUIRED`. `FlowIO`
répond `Ack` aux événements; `FlowConnectDisplay` répond `Ack` au bitmap d'état. Les
émetteurs réessaient avec un délai de 150, 300, 600, 1200 puis 2000 ms
(plafond), sans limite de tentatives. `FlowIO` ignore un doublon
d'événement déjà traité mais renvoie toujours l'ACK.

## Découverte et lien

Avant appairage, `FlowConnectDisplay` diffuse `Hello` toutes les 500 ms sur `255.255.255.255:42110`.
`FlowIO` mémorise l'adresse source, répond `Welcome`, puis demande un
rafraîchissement complet de l'écran via le chemin HMI existant.

Le sens et la longueur exacte des messages sont vérifiés avant toute
actualisation du bail ou ACK. Une fois appairé, seul le pair IP accepté
peut renouveler la session ; une nouvelle IP peut s'appairer après son
expiration. Budgets RX : 4 datagrammes par tick côté S3, 8 côté distant.

Après 4 secondes sans paquet valide du pair :

- `FlowIO` marque le display offline.
- `FlowConnectDisplay` affiche `Connexion Flow.io perdue` via le Nextion et reprend les
  `Hello` broadcast.
- `FlowConnectDisplay` cache l'objet Nextion `tFConnectState`.

Quand `Welcome.accepted=1` est reçu, `FlowConnectDisplay` affiche `tFConnectState`.
Voir le contrat d'intégration dans `docs/integration/nextion-esp-protocol.md`.

## Token

Le token partagé optionnel côté `FlowIO` est configuré dans `hmi/nextion/token`.
Côté `FlowConnectDisplay`, il est configuré dans `fcd/udp/token`. Il n'est
jamais envoyé en clair: `FlowConnectDisplay` place seulement `tokenCrc` dans
`Hello`. Si le token `FlowIO` est vide, tout Flow Connect Display est accepté;
sinon le CRC doit correspondre.

Le portail captif configure le Wi-Fi et permet les mises à jour des firmwares
ESP32 et Nextion. Le token `fcd/udp/token` est modifiable depuis le portail ;
voir [la configuration du token](udp-pairing-token-web.md). Le CRC32 et le
filtrage IP ne constituent pas une authentification cryptographique.

Le portail AP permet aussi de téléverser un fichier `.tft` vers le Nextion.
Le fichier est relayé directement depuis la connexion HTTP vers l'UART, sans
stockage du TFT en flash ni allocation de sa taille en RAM. Le transfert suit
le protocole Nextion v1.1 : blocs de 4096 octets et attente de l'ACK `0x05`
après chaque bloc et le dernier bloc partiel. La session commune aux deux
ESP32 utilise 460 800 bauds pendant le transfert, puis restaure 115 200 bauds
et attend la trame de démarrage Nextion. Le secours à 9 600 bauds concerne
la commande initiale uniquement. La page reste disponible en mode AP; si le
transfert est interrompu après le démarrage du bootloader Nextion, un nouveau
chargement ou un redémarrage physique de l'écran peut être nécessaire.

Depuis la page Mises à jour de Flow.io, la mise à jour distante utilise
plutôt le téléchargement HTTP direct en deux passes avec vérification
SHA-256. Voir [la procédure commune et les 8 essais physiques réussis](../../docs/integration/nextion-ota.md).

## RTC

`FlowIO` peut synchroniser l'heure avec le Nextion distant comme avec un
Nextion local. `RemoteHmiUdpDriver::readRtc()` envoie `RtcReadRequest`;
`FlowConnectDisplay` lit `rtc0` à `rtc5` sur le Nextion local puis répond avec
`RtcReadResponse` acquitté. `RtcWrite` reste envoyé de `FlowIO` vers
`FlowConnectDisplay` et appliqué localement sur le Nextion.

## Compatibilité du menu ConfigStore partagé — UART local et UDP distant

Le contrôleur **Flow.io-Waveshare** est l'unique propriétaire du modèle de navigation `ConfigMenuModel` et de la hiérarchie `cfg_tree_aliases` / `cfg_tree_virtual_branches`. Le firmware RemoteDisplay ne doit maintenir **aucune deuxième liste de chemins** : il affiche les six lignes reçues par `ConfigViewSnapshot` et renvoie les événements tactiles avec leur contexte `contextRef`.

Le protocole UDP **version 7**, son port `42110`, les ACK/retransmissions et les structures binaires ne changent pas. Les chemins plus profonds, par exemple `network/modbus-tcp/502`, sont condensés par Flow.io dans le titre transmis (24 octets) ; le titre ne sert jamais de clé ConfigStore pour une écriture.

Les écrans Nextion TFT **6.0.0** (notamment 5″/7″ déjà installés) conservent leur comportement de boutons d'origine. Sur le TFT **7.0.0** du 3,5″, les boutons Home, Back, Prev, Next et Valid restent dessinés même lorsque leur action est indisponible : la zone tactile correspondante est désactivée via `tsw`, mais l'image n'est pas masquée.

Lors du retour du clavier vers la même page de configuration, le `PAGE` contextualisé doit toujours être converti en `ConfigEnter` avec `contextRef`, même si l'identifiant de page n'a pas changé. Cela rétablit l'état de saisie du modèle de menu sur Flow.io.

**Navigation 3,5″ TFT 7.0.0 à ligne entière :** les composants `bR0..bR5` sont des hotspots invisibles couvrant chacun la totalité de la barre (470 × 34 px), et non plus de petites zones de flèche. En navigation, l'appui génère `RowActivate` ; Flow.io ouvre un dossier ou affiche les valeurs d'une feuille. En édition, `vaCfgEdit=1` dans le TFT délègue le toucher sur le reste de la ligne à l'événement natif `click tVx,1` (clavier/interrupteur/liste), sans ajout au protocole UDP v7. Le firmware distant doit mettre à jour ce mode et l'état tactile des lignes lors des rendus et rafraîchissements. Cette commande additionnelle n'est envoyée qu'au TFT 7.0.0 ; les boutons dessinés des écrans 6.0.0 (5″/7″) gardent leur fonctionnement initial. Sur le 3,5″, Reboot requiert 40 × 50 ms = 2 secondes de maintien, sans changement du protocole UDP.

**Vérifications à chaque modification HMI/Nextion :** confronter ce pilote avec `Flow.io-Waveshare`, vérifier les deux transports (UART local et UDP distant), les versions 6.0.0/7.0.0, les interactions Home/Back/Prev/Next/Valid, les valeurs modifiées après retour de clavier, la connexion/reconnexion UDP et les tests des deux firmwares. Depuis la racine du dépôt intégré, exécuter `python NextionRemoteDisplay/scripts/tests/test_nextion_udp_menu_compat.py` et les contrôles de [transport partagé](../../shared/hmi/README.md), puis compiler les deux cibles ESP32 séquentiellement.

**Historique ConfigStore :** le correctif des trois comportements ci-dessus a été compilé dans la CI croisée de Flow.io (exécution `46133458281`). Cela ne constitue pas une validation physique du menu. Le bilan physique OTA distinct est consigné dans [OTA Nextion](../../docs/integration/nextion-ota.md).
