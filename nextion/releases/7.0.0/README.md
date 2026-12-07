# Nextion Flow.io 7.0.0 — 3,5″ + 5″ + 7″ (DEV de test)

> **Branche `stephdust/dev` : environnement de développement et de test.**
> Les deux HMI et trois TFT y sont disponibles pour les essais, sans attendre la
> validation matérielle finale. La branche de Christophe reste indépendante.
> 3,5″ : matériel validé. 7″ : essais en cours. 5″ : essais ultérieurs de Christophe.

## HMI commun 5″/7″ et trois TFT disponibles

Dans ce répertoire :
- `FlowIO_Nextion_NX4832K035_011-7.0.0.HMI` et son `.tft` pour 3,5″ ;
- **un seul HMI commun 800 × 480** : `FlowIO_Nextion_NX8048P050_011-7.0.0.HMI` pour les 5″ et 7″ ;
- **deux TFT physiquement distincts** : `FlowIO_Nextion_NX8048P050_011-7.0.0.tft` et `FlowIO_Nextion_NX8048P070_011-7.0.0.tft`.

Les deux TFT 800 × 480 sont recompilés ensemble depuis
[`nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/`](FlowIO_Nextion_NX8048P050_011-7.0.0/source/)
par le workflow `nextion-800x480-v7-validation.yml`, puis copiés ici après
validation `nxwright` et comparaison des PNG. La source commune reste dans le sous-dossier du HMI
(`source/`) ; aucun TFT n'est créé par simple renommage de fichier.

Pour une compilation locale, `pio run -e nextion` compile toujours **le 3,5″**
et copie **les TFT 5″/7″ versionnés de ce répertoire** dans `binary/`, puis
enregistre **les trois modèles** dans `binary/manifest.json`.
`pio run -e nextion -t manifest` réalise uniquement la copie et le manifeste.
Aucune de ces deux commandes ne recompile elle-même les TFT 800 × 480 :
leur pipeline indépendant `nxwright` est exécuté par GitHub Actions.

Les tests matériels restent **indépendants** : avoir les trois TFT dans la release
de **test** ne signifie pas que les 5″ et 7″ ont été validés physiquement.

Cette release contient le HMI et le TFT 7.0.0 compilés avec **nxwright**
depuis le projet éditable
[`nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/`](FlowIO_Nextion_NX4832K035_011-7.0.0/source/).
Le HMI 7.0.0 qui fonctionnait précédemment reste sauvegardé dans la branche
`backup/nextion-v7-validated-20261127`. La release 6.0.0 reste conservée.

## Organisation des fichiers dérivés

Les deux fichiers HMI et les trois TFT restent à la racine de la release (OTA).
Chaque HMI possède son propre dossier, du même nom sans extension :

- `source/` : extraction native nxwright (images, polices, pages et macros).
- `previews/` : aperçus des pages.
- `validation/` : preuves par page, lorsqu'elles existent.
- `editor-sync.json` : reçu de synchronisation.

Le HMI 800 × 480 et tous ses dérivés sont communs aux écrans 5″ et 7″.

## Deux commandes PlatformIO

Depuis la racine du dépôt :

| Commande | Fonction |
|---|---|
| `pio run -e nextion` | Vérifie les sources, compile HMI et TFT avec nxwright dans `.pio/nextion-output/` (ignoré par Git), copie le TFT et le preview dans `binary/`, puis régénère `binary/manifest.json` |
| `pio run -e nextion -t manifest` | Sans compilation : prend le TFT local de `.pio/nextion-output/` s'il existe, sinon celui de la release suivie par Git, et régénère `binary/manifest.json` |

La version reste `7.0.0`. Aucun build ESP32/SPIFFS pour ces deux commandes.
Le manifeste et le TFT doivent être publiés ensemble en cas de distribution HTTP.

## Séparation des builds locaux et des releases suivies par Git

Une compilation locale **ne modifie plus** les fichiers de release suivis
par Git : les HMI/TFT, le `preview.png` et le
`source/pictures/picture-0003.png`. Le projet nxwright est copié dans
un dossier temporaire sous `.pio/` avant la génération des images et le
compilateur travaille exclusivement dans cette copie. L'export final
local est conservé dans `.pio/nextion-output/` et `binary/`, tous deux
ignorés par Git.

Seul le workflow GitHub Actions, **après réussite des tests, de la
compilation et d'un contrôle `git diff --exit-code`**, recopie les
images et le TFT validés dans les fichiers de release versionnés et
effectue le commit. Cela permet d'utiliser `git pull` après un build
local sans conflit sur ces quatre artefacts.

La prévisualisation locale est accessible dans
`.pio/nextion-output/preview.png` ou `binary/nextion-preview.png`.
Le TFT utilisable pour une OTA se trouve dans `binary/`.

## Diffusion HTTP et OTA Nextion 3,5″

Les commandes `pio run` (compilation complète) et `pio run -e nextion`
(compilation Nextion seule) génèrent le TFT et le manifeste dans le répertoire
**local** `binary/`. Elles ne publient pas ces fichiers sur un serveur HTTP
distant. Le serveur OTA est défini exclusivement dans le Config Store (`flow.io/system/fwupdate` : `update_host` et `update_path`). Le répertoire local `binary/` est une sortie de compilation ; `/binary` est seulement la valeur initiale du répertoire HTTP. Publier le manifeste et ses artefacts ensemble dans le répertoire HTTP configuré (par exemple `/firmwares`, `/flowio/dev` ou `/`). Les chemins des artefacts sont relatifs au manifeste. Cette règle couvre firmware et SPIFFS Flow.io, TFT local, firmware RemoteDisplay et TFT distant.

Recopier ensemble les fichiers locaux suivants vers le répertoire HTTP configuré :

- `binary/FlowIO_Nextion_NX4832K035_011-7.0.0.tft`
- `binary/manifest.json`

La commande vérifie désormais que le manifeste référence ce TFT avec le bon
nom, le bon modèle, la bonne taille et le bon SHA-256.

**L'action « Vérifier les mises à jour » ne télécharge que le manifeste.**
Le fichier TFT est téléchargé **après** « Mettre à jour » et uniquement si le
modèle d'écran est compatible, l'opération acceptée et la PSRAM suffisante.
Si l'identité matérielle du panneau n'est pas lisible, l'interface propose
désormais une sélection manuelle explicite. Une identité connue mais
incompatible reste bloquée.

Avant de réessayer une mise à jour en échec, vérifier :

1. La réponse de `/api/fwupdate/check` : `nextion.artifact_selected`,
   `nextion.compatibility` et `nextion.artifact_path`.
2. Les logs Web/ESP32 : un refus « no compatible nextion artifact selected »
   précède toute requête TFT ; une erreur « Nextion PSRAM insufficient
   (2 MiB reserve) » est également émise avant le téléchargement.
3. Le serveur HTTP : le `.tft` référencé doit être accessible dans le
   **même répertoire** que `manifest.json`, avec la même taille et le
   même SHA-256.
4. Si l'OTA est autorisée : surveiller les logs `[NEXTION-OTA]` ;
   `stage=psram_admission` indique l'espace libre et le plus grand bloc
   de PSRAM. L'UART n'est ouvert qu'après téléchargement et vérification
   intégrale du TFT en mémoire.

Ne pas contourner les contrôles de compatibilité ou la réserve PSRAM :
ils protègent l'écran d'une mise à jour partielle.

## Commandes tactiles du Home 3,5″

Les zones actives sont calées sur les icônes réelles : grille (configuration),
turbine centrale (filtration), engrenage (équipements), alarme (alarmes).
Le bouton « lecture », qui répétait la commande de filtration de la turbine,
a été **retiré complètement** (image, composant `m2`, événement).
La grille est recentrée dans le secteur gauche ainsi libéré.

Les anciens boutons de navigation sont des hotspots transparents : leur
redessin ne masque plus les images. Les indicateurs d'injection et de SWG
restent au-dessus du bandeau. Un test statique vérifie les quatre zones
tactiles, les événements et l'absence de recouvrement. Vérifier les appuis
réels sur chaque icône avant diffusion.

## Contrôles de non-régression

- Rafraîchissement au réveil : la page Home est rechargée pour redessiner le
  fond et les deux jauges `xpic` (pH/ORP).
- Rotation de la pompe : `tmAnim` conserve sa période de 50 ms et le
  bit 0 de filtration. Les pales sont désormais de **vraies images animées**
  centrées : 5 couronnes PSI et 11 petits centres partagés
  (10 positions animées et une fixe à l'arrêt). `tProp` et la police `Propeller_50` restent dans le
  projet mais l'ancienne représentation est masquée.
- Conserver les valeurs dynamiques, le protocole série, les commandes tactiles,
  les timers et les identifiants des composants.
- Vérifier après installation le Wi-Fi, la date/heure, les jauges,
  les changements de page et plusieurs cycles veille/réveil.

L'ancienne méthode d'analyse Nextion2Text et les patchs binaires `.pa/.i`
ne font **plus partie** de la chaîne de compilation. La validation automatique
nxwright est réussie, mais la validation matérielle finale est encore requise
avant tout PR vers Christophe.

Documentation : [Nextion](../../README.md) ·
[Tests et sources](FlowIO_Nextion_NX4832K035_011-7.0.0/README.md).

## Température extérieure sur Home 3,5″

Le bandeau Home du NX4832K035_011 affiche maintenant **deux températures
réelles**, comme les Nextion 5″/7″ : eau (goutte, ligne supérieure) et
air extérieur (soleil/nuage, ligne inférieure). Les valeurs proviennent
sans nouveau protocole de `globals.vaWaterTemp.txt` et
`globals.vaAirTemp.txt`, déjà publiées par l'ESP32. Le nouveau champ
`tAirTemp` est ajouté **en fin de liste** pour préserver les IDs des
composants existants. Au réveil et pendant les rafraîchissements
Home, les deux valeurs sont synchronisées.

Le bandeau garde l'heure, la date, le Wi-Fi et le logo. Les textes
de température utilisent deux lignes de 16 px (x=187..296) dans la
colonne centrale (x=154..300). Aucun nouvel accès réseau ou RS485.

## Optimisation mémoire du Nextion 3,5″

Pour limiter la taille du TFT et conserver 10 positions d'animation,
l'atlas Home passe de **1035×1160 à 1035×728 pixels**. Les 55 anciennes
images de turbine complètes sont remplacées par **5 couronnes PSI
statiques + 11 centres de turbine de 42×42 pixels** partagés.
Les quatre pales restent centrées et symétriques; seul le centre est
redessiné à 50 ms, la couronne seulement lorsque l'état PSI change.

Le fond Home est désormais uniforme et les halos décoratifs du cadre ont
été supprimés. Les jauges pH/ORP, les états RSSI, le tactile et les IDs de
composants restent inchangés. Le fichier TFT doit être recompilé avec
`pio run -e nextion` ou `pio run` avant tout test matériel.

Le firmware ESP32 dispose également d'une nouvelle pré-vérification OTA
en **segments PSRAM de 64 KiB** : il conserve la réserve de **2 MiB**,
télécharge intégralement le TFT, contrôle le SHA-256 puis effectue l'UART.
Cela évite le besoin d'un bloc contigu de plusieurs MiB. La mémoire totale
libre doit toujours couvrir taille du TFT + réserve de sécurité.

## Wi-Fi multicolore réel et retouches Home

La version Nextion 7.0.0 affiche maintenant **le vrai niveau RSSI transmis
par l'ESP32** (0..4, gris/rouge/jaune/cyan/vert) par le canal existant
`globals.vaStates`. Les anciens bits de connexion et MQTT sont conservés.
Les jauges n'ont plus de capsules blanches/cyan, le bandeau d'alarme vide
est masqué et l'icône de pompe conserve sa rotation avec des pales affinées.

**Attention :** pour ce changement RSSI, mettre à jour **Flow.io ESP32-S3 ET
Nextion TFT 7.0.0**. Le nouveau TFT seul ne reçoit pas le niveau de signal
si l'ancien firmware ESP32 est encore installé.

Le rendu matériel, le comportement après veille et la rotation en charge
restent à valider physiquement avant toute proposition de PR.
