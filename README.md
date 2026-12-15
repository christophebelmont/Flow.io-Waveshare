<p align="center">
  <img src="docs/pictures/Logo_flowio.png" alt="Logo flow.io" width="600">
</p>

Voir [Fonctionnement des modes Auto / Manu / Hiver](docs/integration/poollogic-operating-modes.md).

Pour suivre les dernières informations et en discuter au fil de l'eau, rejoignez le [fil de discussion sur le forum Arduino](https://forum.arduino.cc/t/poolmaster-gestion-et-domotisation-de-ma-piscine/563058/2260). Les échanges se font principalement en français, mais l'anglais est également bienvenu — mostly French, but English is welcome.

<p>
Profiter de sa <b>piscine</b> devrait être synonyme de détente, pas de contraintes. Cette plateforme open source automatise la surveillance de la qualité de l’eau et le pilotage des équipements afin de maintenir un <b>bassin propre</b>, sain et équilibré tout au long de l’année.

Grâce à des capteurs connectés, le système mesure en continu les paramètres essentiels tels que le <b>pH</b>, le <b>Redox</b> ou la <b>température</b>. Il peut ensuite ajuster automatiquement la filtration, les traitements, les dosages ou les cycles de nettoyage pour optimiser le fonctionnement global de l’installation. Il supporte les désinfections à base de <b>chlore</b>, de <b>brome</b> ou d'<b>oxygène actif</b>.

Conçue autour d’une <b>architecture ouverte et modulaire</b>, la solution s’adapte aux besoins de chaque utilisateur. Chacun peut choisir les capteurs, actionneurs et équipements qu’il souhaite intégrer, tout en conservant la liberté d’utiliser du matériel provenant de différents fabricants. Comme tout logiciel libre, il donne aussi à chaque utilisateur la possibilité de développer le système selon ses besoins propres.

Ce dépôt regroupe l’ensemble des composants logiciels et matériels nécessaires au déploiement du système. Schémas électroniques, Gerber, firmware, applications, documentation et outils de configuration sont mis à disposition afin de permettre à chacun de construire, personnaliser et exploiter sa propre solution en toute autonomie.
</p>

## La plateforme ouverte pour la piscine connectée

<p align="center">
  <img src="docs/pictures/flowio-communication-protocols.png" alt="Interfaces et protocoles pris en charge par flow.io : Ethernet, Wi-Fi, HTTP, WebSocket, MQTT, Home Assistant, NTP, mDNS, UDP, RS485, Modbus RTU, UART, Nextion, I2C, 1-Wire, SPI et radio 433 MHz" width="1000"><br>
  <em>Les interfaces réseau, bus matériels et protocoles applicatifs disponibles autour du cœur flow.io.</em>
</p>

flow.io peut dialoguer avec les services du réseau local, les systèmes domotiques, les interfaces utilisateur et les équipements techniques de la piscine. L’architecture sépare les transports physiques des protocoles et des drivers métier : plusieurs fabricants peuvent ainsi être intégrés sans lier la logique de la piscine à un modèle particulier.

## Exemple d'installation

<p align="center">
  <img src="docs/pictures/flowio-installation-from-original-v4.png" alt="Installation complète du système flow.io sur panneau OSB, avec deux pompes péristaltiques, deux sondes et deux points d'injection" width="574"><br>
  <em>Exemple d'installation en cours du système flow.io.</em>
</p>

## Ce que flow.io fait pour votre piscine

### Maintenir une eau équilibrée

flow.io suit les principales mesures utiles au traitement de l'eau :

- température de l'eau et de l'air ;
- pH et potentiel redox (ORP) ;
- pression du circuit hydraulique ;
- niveau d'eau du bassin ;
- niveau des cuves de traitement ;
- consommation d'eau et temps de fonctionnement des équipements.

À partir de ces informations et des réglages choisis, flow.io adapte les actions de traitement tout en tenant compte des conditions de sécurité.

### Adapter automatiquement la filtration

La durée de filtration peut évoluer avec la température de l'eau et les horaires autorisés. flow.io coordonne également la filtration avec les traitements, le chauffage, le robot et les autres équipements qui en dépendent.

Les modes automatique, manuel, hivernage et protection contre le gel permettent d'adapter le fonctionnement à la saison et aux besoins ponctuels.

### Piloter le traitement de l'eau

flow.io prend en charge plusieurs stratégies de désinfection :

- dosage de chlore ou de brome à partir de la mesure ORP ;
- électrolyse au sel, selon une consigne ORP ou des plages de fonctionnement ;
- dosage planifié d'oxygène actif liquide selon le volume du bassin et les paramètres du produit.

La correction du pH peut être pilotée avec une pompe doseuse pH− ou pH+. Les injections sont conditionnées par l'état de la filtration, la disponibilité des mesures, la pression hydraulique et les limites de fonctionnement configurées.

### Coordonner les équipements

Selon l'installation, flow.io peut commander :

- la pompe de filtration ;
- les pompes doseuses pH et désinfection ;
- un électrolyseur au sel ;
- le chauffage ou la pompe à chaleur ;
- un robot de piscine ;
- le remplissage automatique ;
- l'éclairage et des relais auxiliaires.

Les dépendances entre équipements sont gérées de manière centralisée. Par exemple, un traitement ou un chauffage qui nécessite une circulation d'eau ne fonctionne pas indépendamment de la filtration.

### Modèle open source

L'ensemble du logiciel et du hardware est disponible en open source. Le code est ouvert et modulaire permettant d'adapter le fonctionnement à tous les écosystèmes.

## Vue d'ensemble

<p align="center">
  <img src="docs/pictures/flowio-pool-ecosystem-white-bg.png" alt="Schéma de principe d'une installation de piscine pilotée par flow.io" width="900">
</p>

Le contrôleur reçoit les mesures du bassin et des cuves, puis commande les équipements de filtration, de traitement et de confort. Les informations restent consultables localement et peuvent également être transmises à une installation domotique.

## Une supervision locale et distante

flow.io propose plusieurs moyens de suivre et de piloter la piscine :

- une interface web adaptée à l'ordinateur et au téléphone ;
- un écran tactile local pour les mesures et commandes essentielles ;
- une intégration MQTT et Home Assistant ;
- des historiques et tableaux de bord possibles avec les outils compatibles MQTT ;
- des alarmes pour les états qui nécessitent une intervention ;
- des mises à jour du système par le réseau local.

### Piloter sa piscine avec Home Assistant et MQTT

L'interface Home Assistant permet de consulter les mesures et de piloter sa piscine depuis partout dans le monde, directement depuis un smartphone.

Grâce à MQTT, flow.io peut également être intégré à d'autres systèmes domotiques compatibles, notamment Jeedom, openHAB et Domoticz.

<p align="center">
  <img src="docs/pictures/flowio-home-assistant-mobile-white-bg.png" alt="Interface Home Assistant de flow.io sur smartphone avec les logos Home Assistant, Jeedom, openHAB et Domoticz" width="1100"><br>
  <em>Pilotage de la piscine à distance avec Home Assistant et intégration aux principaux systèmes domotiques compatibles MQTT.</em>
</p>

### Une interface web claire et complète

L'interface web réunit le tableau de bord, l'état de la piscine, les mesures, les équipements, les alarmes, l'historique d'activité et les mises à jour. Elle propose des thèmes clair et sombre et reste accessible directement depuis le réseau local, sans dépendre d'un service en ligne.

<p align="center">
  <img src="docs/pictures/flowio-web-interface-white-bg.png" alt="Interface web de flow.io présentée dans plusieurs fenêtres Safari" width="1100"><br>
  <em>Supervision et configuration de la piscine depuis l'interface web flow.io.</em>
</p>

### Un écran tactile local

L'écran tactile [Nextion](https://nextion.tech/) peut être installé dans le local technique via un câble série, ou déporté, grâce à sa connexion Wi-Fi. Plusieurs modèles sont supportés en définition 480x320 ou 800x480, en version Enhanced ou Intelligent et en capacitif ou résistif selon le budget et les fonctionnalités attendues.

<p align="center">
  <img src="docs/pictures/Nextion5-2-marketing.png" alt="Écran tactile Nextion flow.io installé près d'une piscine" width="900"><br>
  <em>Écran Nextion présenté dans un boîtier dédié.</em>
</p>

### Compilation des trois projets avec PlatformIO

Depuis la racine du dépôt, `pio run` compile uniquement le firmware Waveshare et son SPIFFS. Les trois environnements restent accessibles séparément :
`Flowio-waveshare-esp32-s3` (firmware + SPIFFS),
`nextion` (HMI/TFT) et `NextionRemoteDisplay` (ESP32 classique).

Pour choisir une compilation individuelle ou **complète** :

```bash
pio run                                  # Flow.io + SPIFFS (défaut)
pio run -e Flowio-waveshare-esp32-s3    # Flow.io + SPIFFS
pio run -e nextion                       # Nextion HMI/TFT
pio run -e NextionRemoteDisplay          # ESP32 RemoteDisplay
pio run -e all                           # Les 3 précédents, puis contrôle des manifestes
```

L'environnement `all` est un **orchestrateur natif** : il déclenche séquentiellement les trois environnements existants (Flow.io, Nextion, RemoteDisplay), puis exécute `scripts/verify_release_manifests.py --scope all`. Il s'arrête dès qu'une commande échoue. Il ne modifie ni les trois configurations d'origine, ni la compilation par défaut `pio run`.

Le firmware Flow.io **ne relance pas** la compilation Nextion à l'intérieur de son environnement.
Les TFT et leur manifeste restent publiés par `nextion` dans `binary/`, tandis
que le firmware RemoteDisplay est publié indépendamment dans `NextionRemoteDisplay/binary/`.
`pio run -e nextion -t manifest` actualise uniquement les TFT/manifeste sans compiler.

### Fabrication Nextion 7.0.0

Pour toute modification HMI, suivre la [procédure officielle de fabrication Nextion](nextion/PROCEDURE_FABRICATION_HMI_TFT.md), qui couvre le 3,5″ et le HMI commun 5″/7″. Ne pas lancer de compilation automatique à la place des validations du fond et du HMI natif.

Après publication du candidat vérifié, à la racine du projet :

```bash
git pull --ff-only
pio run -e nextion -t manifest
```

Cette commande recrée uniquement les TFT locaux et leur manifeste depuis les releases et candidats actifs ; aucune recompilation ESP32, SPIFFS ou HMI/TFT.

## Le matériel flow.io

L'installation de référence associe un contrôleur industriel [Waveshare ESP32-S3-POE-ETH-8DI-8RO](https://www.waveshare.com/product/iot-communication/esp32-s3-eth-8di-8ro.htm) à la carte flow.io Companion.

<p align="center">
  <img src="docs/pictures/flowio-controller-enclosure-cutaway-screen-white-bg.png" alt="Carte Flow.io Companion dans son boitier standard" width="1100"><br>
  <em>Carte flow.io Companion dans son boitier.</em>
</p>

<p align="center">
  <img src="docs/pictures/flowio-system-marketing-overview-v3-white-bg.png" alt="Vue d'ensemble du système flow.io, de ses capteurs et des équipements de piscine pilotés" width="1100"><br>
  <em>Liaison entre le boîtier flow.io et le contrôleur Waveshare par une nappe standard.</em>
</p>

Le contrôleur [Waveshare ESP32-S3-POE-ETH-8DI-8RO](https://www.waveshare.com/product/iot-communication/esp32-s3-eth-8di-8ro.htm) assure le fonctionnement autonome. Il inclut une alimentation isolée et stabilisée, des ports Ethernet ou Wi-Fi, des entrées sorties isolées par optocoupleur, une Real Time Clock (RTC) pour la gestion du temps et une interface RS485 pour contrôler les équipements qui utilisent ce protocole. Le contrôleur existe en version POE pour alimenter l'ensemble du système flow.io via le port Ethernet.

### RS485 et Modbus RTU

Le port RS485 isolé du contrôleur Waveshare est pris en charge par un maître Modbus RTU asynchrone intégré à `IOModule`. Il permet à plusieurs modules d’équipements de partager le même bus série, avec sérialisation des requêtes, priorités, contrôle CRC, gestion des réponses d’exception, délais d’attente et nouvelles tentatives.

Les pilotes de `PoolDeviceModule` prennent en charge les équipements à relais, les pompes à vitesse variable et les appareils série. Les registres, facteurs d’échelle et valeurs de commande restent décrits dans un profil propre à chaque constructeur : flow.io n’essaie pas de déduire le modèle à partir de son nom et n’active aucun registre d’écriture non validé. Voir la [documentation du maître RS485/Modbus](docs/modules/ModbusMaster.md) et celle du [pilotage des équipements piscine](docs/modules/PoolActuators.md).

La carte flow.io Companion regroupe les raccordements utiles à la piscine sur des borniers et connecteurs clairement identifiés : sondes pH et ORP, pression, températures, niveaux, compteur d'eau, afficheur et extensions. Elle simplifie le câblage et permet une intégration plus compacte et plus lisible dans le coffret technique. La carte est prévue pour s'intégrer dans un boitier DIN standard.

Les plans de fabrication, nomenclatures, procédures d'assemblage, boîtiers, écrans et extensions sont regroupés dans la [documentation matérielle flow.io](docs/hardware/README.md).

## Au quotidien

Une fois l'installation configurée, flow.io travaille en continu pour :

- ajuster la filtration aux conditions du bassin ;
- maintenir les traitements dans les plages choisies ;
- empêcher certaines commandes lorsque les conditions de sécurité ne sont pas réunies ;
- signaler les niveaux bas, les défauts de pression ou les mesures indisponibles ;
- conserver les temps de marche et les volumes injectés ;
- donner une vue d'ensemble de la piscine, sur place ou à distance.

Le résultat recherché est une eau plus régulière, moins d'interventions répétitives et une meilleure maîtrise des consommations de produits et d'énergie.

---

Pour la construction matérielle, l'installation, la compilation, la cartographie des raccordements et la structure du logiciel, consulter la [documentation technique de flow.io](docs/README.md).

## Nextion RemoteDisplay (classic ESP32)

The remote Nextion companion is now developed in this repository under
[`NextionRemoteDisplay/`](NextionRemoteDisplay/INTEGRATION.md). Build its
independent ESP32 DevKit V1 image with `pio run -e NextionRemoteDisplay`.
The ESP32-S3 Flow.io and native `nextion` environments stay separate; bare `pio run` selects only Waveshare.
The [shared HMI implementation](shared/hmi/README.md) provides UDP v7 framing,
reliable transport, model detection, UART driver primitives and the TFT upload
session for both chips. The standalone RemoteDisplay export is
`NextionRemoteDisplay/binary/`; the main catalogue also references its artifact.
See the [Nextion TFT update guide and hardware validation](docs/integration/nextion-ota.md):
460800 baud for both targets, 115200 baud in normal operation, eight successful
physical updates on 3.5″ and 7″; 5″ is not physically tested.

### Manifests OTA des trois projets

La commande `pio run` conserve **deux manifestes indépendants** :

- `binary/manifest.json` : firmware **Flow.io ESP32-S3**, **SPIFFS** et les TFT **Nextion 3,5″ / 5″ / 7″**, chacun avec taille et SHA-256.
- `NextionRemoteDisplay/binary/manifest.json` : firmware **RemoteDisplay ESP32 classique**, avec taille et SHA-256.

Le catalogue principal est utilisé par Flow.io pour les OTA Flow.io/Nextion et RemoteDisplay. Après compilation du RemoteDisplay, son export ajoute l’entrée `artifacts["remote-display"]` et le binaire correspondant au catalogue principal. Le manifeste autonome RemoteDisplay conserve son propre schéma, distinct du manifeste transactionnel A/B du S3. Un build Flow.io seul réutilise les TFT précompilés manquants, **sans lancer leur compilation**, pour conserver un manifeste OTA exploitable. Les vérifications croisées sont disponibles avec :

```bash
python scripts/verify_release_manifests.py --scope all
```

Ne publier les fichiers de firmware qu'après la réussite de cette vérification.

Le serveur OTA est défini exclusivement dans le Config Store (`flow.io/system/fwupdate` : `update_host` et `update_path`). Le répertoire local `binary/` est une sortie de compilation ; `/binary` est seulement la valeur initiale du répertoire HTTP. Publier le manifeste et ses artefacts ensemble dans le répertoire HTTP configuré (par exemple `/firmwares`, `/flowio/dev` ou `/`). Les chemins des artefacts sont relatifs au manifeste. Cette règle couvre firmware et SPIFFS Flow.io, TFT local, firmware RemoteDisplay et TFT distant.


### Manifeste OTA local

Les copies TFT et le manifeste `binary/manifest.json` sont générés localement depuis les véritables artefacts et leurs SHA-256. Les fichiers de `binary/` sont ignorés par défaut mais peuvent être publiés volontairement après validation. L'instantané versionné des entrées OTA Nextion est `nextion/ota-published-manifest.json`. Après un clone ou pull, `pio run -e nextion -t manifest` restaure les copies locales à partir des sources publiées. Les TFT et leur manifeste sont servis ensemble via HTTP.

### Séparation des artefacts de compilation et de publication

`binary/` et `NextionRemoteDisplay/binary/` restent les sorties directes de compilation. L'utilisateur peut publier les binaires validés et leurs manifestes avec `git add -f` sur les fichiers sélectionnés. L'IA ne publie pas ces artefacts sans autorisation explicite. Les versions historiques restent dans leurs répertoires OTA habituels, sans restauration automatique. Les TFT canoniques restent dans `nextion/releases/`.

Pour préparer une publication HTTP, exécuter `pio run -e all`, puis `python scripts/verify_release_manifests.py --scope all` et publier ensemble les fichiers de `binary/` et le manifeste correspondant ; publier séparément le couple firmware/manifeste RemoteDisplay si nécessaire. Les chemins HTTP ConfigStore restent inchangés. Un serveur servant directement une branche Git doit recevoir ensemble les artefacts validés et leurs manifestes.

`python scripts/check_generated_outputs.py` refuse les sorties techniques suivies par Git, hors artefacts OTA publiés volontairement. Une compilation peut modifier localement des artefacts déjà suivis ; un pull reste sans conflit sur ces fichiers tant que la branche distante ne les modifie pas.
