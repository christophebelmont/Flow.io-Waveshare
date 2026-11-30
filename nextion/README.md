## Synchronisation HMI maître (Nextion 7.0.0)

**La référence officielle est le fichier HMI.** Après modification dans Nextion Editor, exécuter `pio run -e nextion` : extraction nxwright, comparaison sans perte, simulations des pages, compilation de trois TFT distincts, synchronisation des sources dérivées et publication GitHub automatique sur la branche courante de `stephdust/Flow.io-Waveshare`. Le HMI 800×480 est commun aux écrans 5 et 7 pouces, mais les TFT portent des identifiants matériels différents.

Pour une modification assistée par ChatGPT, utiliser `python nextion/scripts/hmi_reference.py prepare --model NX4832K035_011` (ou `NX8048P050_011` pour 5/7 pouces), modifier uniquement la décomposition dans `.pio/nextion-hmi-edit/`, puis `python nextion/scripts/hmi_reference.py apply --model ...`.

La commande `pio run -e all` conserve sa logique d'agrégation de deux firmwares ESP32 et **réutilise les TFT existants via `-t manifest`**, sans recompiler les Nextion ni pousser GitHub. Seules les commandes standard `pio run -e nextion`, `-t sync`, `-t force` et `hmi_reference.py apply` exécutent la compilation HMI-first et la publication automatique.

Les erreurs de nxwright, de TFT, de manifeste et de push GitHub produisent un message explicite. Aucun serveur local ni push forcé. Consulter [la documentation détaillée](HMI_REFERENCE.md).

---

# Ressources Nextion flow.io

**Procédure obligatoire pour toute modification d'écran :** [processus de conception, simulation, contrôle des PNG et validation pré-commit](PROCESSUS_CONCEPTION_VALIDATION.md). Compiler **avant commit** avec `pio run -e nextion` pour le 3,5″ ou le pipeline `nxwright` 800 × 480 pour le HMI commun 5″/7″, ouvrir les véritables PNG simulés et les comparer côte à côte à la référence validée. Un simple `PASS` CI ne remplace pas l'inspection visuelle ni la validation sur les écrans réels.

**Prévention des incompatibilités en 2027 :** à chaque modification Nextion, exécuter `python nextion/scripts/test_nextion_pillow_compat.py` (également lancé par la compilation locale et CI), vérifier l'absence d'appels Pillow dépréciés, et lire les `DeprecationWarning` des journaux. Ne pas supprimer ces avertissements : corriger l'API source (ex. `Image.getdata()` → `getpixel()` ou `get_flattened_data()` selon le besoin). Voir la checklist obligatoire dans le [processus de validation](PROCESSUS_CONCEPTION_VALIDATION.md).


Voir [Modes PoolLogic et adaptation des écrans Nextion](../docs/integration/poollogic-operating-modes.md).

Les fichiers `.HMI` sont les sources éditables dans Nextion Editor. Les fichiers `.tft` sont les images compilées à transférer vers un écran précis.

Les fichiers Nextion sont rangés **uniquement par version** dans `releases/<version>/`. Les anciens `.tft` à la racine et le répertoire `src/` ont été supprimés pour éviter les doublons.

**Convention de nommage :** un projet `FlowIO_Nextion_<MODELE_COMPATIBLE>-<VERSION>.HMI`, son firmware `.tft` de même base, mais **un PNG par page du HMI** : `FlowIO_Nextion_<MODELE_COMPATIBLE>-<VERSION>-<NOM_PAGE>.png` (par exemple `-pageHome.png`, puis `-pageAlarms.png`). Cela distingue les pages à l'intérieur d'un même HMI et les différents modèles. L'extension `.HMI` n'est pas analysée par le script d'export des TFT. Pour l'instant, seule la page `pageHome` dispose d'un rendu PNG automatisé.

**Cas 800 × 480 (6.0.0) :** une source HMI historique unique sert aux écrans 5″ (`NX8048P050_011`) et 7″ (`NX8048P070_011`). Elle est rangée sous le nom canonique `FlowIO_Nextion_NX8048P050_011-6.0.0.HMI` ; cela **n'affirme pas** que le fichier compilé est utilisable indifféremment sur les deux écrans. Les TFT restent séparés par modèle.

**HMI commun 5″/7″ (800 × 480) — version 7.0.0 :** la source éditable unique se trouve dans [`tests/NX8048P050_011/7.0.0/source/`](tests/NX8048P050_011/7.0.0/source/), les deux TFT de test et les PNG dans [`tests/NX8048P050_011/7.0.0/`](tests/NX8048P050_011/7.0.0/). Le dossier porte le nom du **modèle canonique 5″ mais sert obligatoirement aux DEUX écrans** : chaque modification du 7″ s'applique immédiatement au 5″, et inversement. Le pipeline `nextion/scripts/build_nextion_800x480.py` et le [workflow de validation](../.github/workflows/nextion-800x480-v7-validation.yml) compilent toujours séparément un TFT 5″ et un TFT 7″ à partir de cette seule source (voir [les directives bloquantes](PROCESSUS_CONCEPTION_VALIDATION.md)).

**Identifiants TFT intégrés :** `NX8048P050_011` (5″) = `883d9555`, `NX8048P070_011` (7″) = `a7ba27da` ; il est interdit de simplement renommer un TFT pour changer de modèle. Le 7″ est en cours de validation sur matériel ; le 5″ est compilé et contrôlé en parallèle mais sera validé physiquement par Christophe. Les **trois TFT version 7.0.0 sont maintenant présents dans `nextion/releases/7.0.0/` sur la branche de TEST `dev`**, avec un seul HMI commun pour les 5″/7″. Les commandes `pio run -e nextion` (compilation du 3,5″) et `pio run -e nextion -t manifest` (sans compilation) copient **les trois TFT** dans le répertoire local `binary/` et les déclarent dans `binary/manifest.json`, chacun avec sa propre compatibilité matérielle. La compilation des TFT 5″/7″ reste effectuée par le pipeline séparé GitHub Actions `nxwright`. **Disponibilité dans `dev` ne signifie pas validation matérielle** : 7″ à tester, 5″ confié à Christophe plus tard.

**Historique :** les notes d'architecture initialement sous `nextion/800x480/README.md` sont consolidées ici. La version 6.0 d'origine demeure archivée. Le dépôt distinct [Flow.io-RemoteDisplay](https://github.com/stephdust/Flow.io-RemoteDisplay) dispose aussi de ressources Nextion 800 × 480 ; leur compatibilité ne doit pas être présumée à partir de la seule résolution. Toute modification du protocole nécessite une vérification dans les deux dépôts.

La valeur de `common.nextion_firmware_version` dans [`platformio.ini`](../platformio.ini) reste **7.0.0**.
Sur le **fork `stephdust/dev`**, les fichiers
[`releases/7.0.0/`](releases/7.0.0/) contiennent maintenant le **nouveau HMI et
le TFT 7.0.0 compilés avec nxwright** pour le `NX4832K035_011`.
Les sources éditables, la prévisualisation et les logs sont committés dans
[`tests/NX4832K035_011/7.0.0/`](tests/NX4832K035_011/7.0.0/).
Ce sont les **fichiers de développement et de test de notre fork** ; leur
comportement sur le véritable Nextion doit encore être validé.

**La référence amont est `christophebelmont/Flow.io-Waveshare:dev` et elle
n'est pas modifiée par ce travail. Aucun PR n'est ouvert à ce stade.**
Une sauvegarde de notre ancienne 7.0.0 fonctionnelle est disponible dans
[`backup/nextion-v7-validated-20261127`](https://github.com/stephdust/Flow.io-Waveshare/tree/backup/nextion-v7-validated-20261127).
Les sources HMI 7.0.0 communes aux **5″ et 7″** sont sous `tests/NX8048P050_011/7.0.0/source/` et les binaires synchronisés sont versionnés dans `releases/7.0.0/`. À chaque modification, les deux TFT sont générés ensemble avant publication sur cette branche de test, sans prétendre à une validation physique du 5″.

La [version 6.0.0](releases/6.0.0/) reste archivée et intacte, avec ses sources et ses TFT ; elle n'est plus sélectionnée par `platformio.ini`.

| Modèle | Définition | TFT de référence **6.0.0** (archives) |
|---|---:|---|
| NX4832K035 | 480×320 | [`FlowIO_Nextion_NX4832K035_011-6.0.0.tft`](releases/6.0.0/FlowIO_Nextion_NX4832K035_011-6.0.0.tft) |
| NX8048P050-011R | 800×480 | [`FlowIO_Nextion_NX8048P050_011-6.0.0.tft`](releases/6.0.0/FlowIO_Nextion_NX8048P050_011-6.0.0.tft) |
| NX8048P070-011R | 800×480 | [`FlowIO_Nextion_NX8048P070_011-6.0.0.tft`](releases/6.0.0/FlowIO_Nextion_NX8048P070_011-6.0.0.tft) |

Voir [Écrans Nextion](../docs/hardware/nextion-displays.md) pour le choix du modèle, le câblage et le transfert du firmware.

## Convention des artefacts

Les fichiers publiés suivent le contrat
`FlowIO_Nextion_<MODELE_COMPATIBLE>-<VERSION>.tft`. Le modèle compatible omet
uniquement le marqueur tactile `R` ou `C`: les variantes résistive et capacitive
d'un même modèle utilisent le même TFT. Les autres suffixes matériels restent
significatifs.

Lors de la compilation de l'environnement `nextion`, les TFT de la release
correspondant à `TFT_FIRMW` sont copiés dans `binary/`. Le générateur reporte dans
`manifest.json` la clé `display_compatibility` extraite du nom et refuse les
noms ambigus ou les doublons modèle/version. Flow.io ESP32-S3 n'exécute plus
la compilation TFT : les deux environnements restent indépendants.

## Organisation des ressources Nextion

- `releases/<version>/` : HMI et TFT par version et modèle, avec éventuelles prévisualisations.
- `scripts/` : compilation nxwright, rendu graphique Home et tests de non-régression.
- `tests/NX4832K035_011/7.0.0/source/` : sources nxwright éditables (pages, images, polices).
- `.github/workflows/nextion-*.yml` (hors `nextion/`) : lanceurs GitHub Actions obligatoirement situés dans le répertoire reconnu par GitHub.

La compilation **Waveshare ESP32-S3** et son empaquetage restent pilotés par `platformio.ini` et `scripts/export_binaries.py`, **sans cible Nextion interne**.
Le `pio run` standard exécute désormais les trois environnements indépendants dans l'ordre : `Flowio-waveshare-esp32-s3`, `nextion`, `NextionRemoteDisplay`. Le seul environnement `nextion` appelle `run_nextion.py` et publie le TFT et le manifeste dans `binary/`. Les tests OTA firmware restent sous `scripts/tests/`.

### Chaîne nxwright actuellement maintenue

L'ancien décompilateur Nextion2Text, les scripts de patchage binaire HMI et
leurs workflows expérimentaux ont été retirés. Une **seule méthode** reste
active : modifier directement les sources nxwright dans
[`tests/NX4832K035_011/7.0.0/source/`](tests/NX4832K035_011/7.0.0/source/),
puis utiliser `pio run` (les trois projets), `pio run -e nextion` (Nextion seul) ou `pio run -e nextion -t manifest` (copie seule).

Le générateur d'images actuel est `scripts/render_nx_home.py`. Les scripts
`scripts/test_nextion_wake.py` et `scripts/test_nextion_animation.py`
vérifient respectivement le redessin après veille et la rotation de la pompe.
Les sources HMI 7.0.0 précédemment validées restent accessibles dans
`backup/nextion-v7-validated-20261127` et la release 6.0.0 est conservée.

## Compilation Nextion via PlatformIO (méthode unique)

**Mémo :** `pio run -e nextion` = compilation HMI/TFT **+** copie dans `binary/` **+** manifeste. `pio run -e nextion -t manifest` = copie et manifeste **seulement**. Le paramètre `-t manifest` n'est pas obligatoire lorsque l'on recompile.

`platformio.ini` possède une section isolée **`[env:nextion]`** :

```bash
pio run -e nextion
```

Cette commande exécute uniquement la chaîne du **NX4832K035_011, 480 × 320, version 7.0.0** :
`nxwright check` → `nxwright build` → réextraction et validation du HMI →
`nxwright compile --download` → vérification TFT → écriture **uniquement**
dans les dossiers ignorés `.pio/nextion-output/` et `binary/` → régénération
de `binary/manifest.json`. Une compilation locale ne modifie **jamais**
les fichiers suivis par Git sous `nextion/releases/7.0.0/`,
`nextion/tests/NX4832K035_011/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHome.png` ni
`source/pictures/picture-0003.png`. Les fichiers de release suivis par
Git ne sont promus que dans l'étape dédiée de GitHub Actions, après tous
les contrôles.

Les fichiers résultants sont disponibles ici :

- `.pio/nextion-output/FlowIO_Nextion_NX4832K035_011-7.0.0.HMI`
- `.pio/nextion-output/FlowIO_Nextion_NX4832K035_011-7.0.0.tft`
- `.pio/nextion-output/NX4832K035_011/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHome.png` (prévisualisation locale complète, isolée par **modèle, version et nom HMI**)
- `binary/FlowIO_Nextion_NX4832K035_011-7.0.0.tft` et
  `binary/manifest.json` (distribution OTA)

**La prévisualisation ne va plus dans `binary/`.** La compilation supprime automatiquement les anciennes copies `binary/nextion-preview.png`, `.pio/nextion-output/preview.png`, `.pio/nextion-output/NX4832K035_011/7.0.0/preview.png` et l'ancien PNG nommé seulement d'après le HMI (`FlowIO_Nextion_NX4832K035_011-7.0.0.png`). La CI retire les anciens noms suivis par Git. Chaque page de chaque projet HMI pourra ainsi avoir son fichier `.pio/nextion-output/<MODÈLE>/<VERSION>/FlowIO_Nextion_<MODÈLE>-<VERSION>-<NOM_PAGE>.png`, sans collision. La CI publie aussi l'aperçu validé dans `nextion/tests/NX4832K035_011/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHome.png` et `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHome.png` (suivis par Git), sans modifier les sources lors d'une compilation locale.

**Pour simplement republier le TFT déjà compilé et son manifeste**,
sans installer nxwright, sans compilation ni SPIFFS :

```bash
pio run -e nextion -t manifest
```

Ces deux cibles utilisent **le même environnement PlatformIO**, avec une seule
implémentation dans `nextion/scripts/` :
`pio_nextion_targets.py` → `run_nextion.py` →
`refresh_nextion_manifest.py` (appel interne à l'exporteur existant).

Lors de la première compilation Nextion complète, une installation isolée de
nxwright à un commit Git précis dans `.pio/nextion-nxwright-venv/` et le
téléchargement du firmware système Nextion Editor peuvent nécessiter Internet.
Les compilations suivantes réutilisent l'environnement. Aucun code C++
ESP32 ni image SPIFFS n'est construit.

La version reste `7.0.0`. Sur notre fork `dev`, les HMI/TFT sont
expérimentaux jusqu'aux tests réels. La branche amont de Christophe et les
modèles Nextion 5″/7″ ne sont pas modifiés.

**Mise à jour à distance :** après la commande rapide, il faut publier le TFT
**et** `binary/manifest.json` ensemble au même emplacement HTTP. Sinon Flow.io
peut afficher `Nextion artifact HTTP response invalid` malgré un manifeste
local correct. Les manifests `flowio-release-*.json` / `release.json` et le
ZIP OTA ESP32/SPIFFS sont indépendants et ne sont pas régénérés ici.

## Optimisation de la release 7.0.0 pour l'OTA

- **Fond Home uniformisé** : le dégradé et les halos de panneau ont été
  remplacés par des couleurs fixes pour réduire les données de l'image.
- **Turbine** : cinq couronnes colorées (70×70) indépendantes de onze petits
  centres rotatifs (42×42), au lieu de 55 images de turbine complètes.
  Le timer reste à 50 ms, les quatre pales tournent sur dix phases.
- **Atlas compact** : `812×578`, avec seulement **un cadran pH** et
  **un cadran ORP** (au lieu de cinq copies de chaque), tout en conservant
  les 21 positions d'aiguille pilotées par Nextion, les cinq états de l'anneau
  de filtration et les cinq niveaux de RSSI. Les appels `xpic` sont adaptés.
- **OTA ESP32** : le TFT complet est maintenant préchargé dans des segments
  PSRAM de 64 KiB, vérifié par SHA-256 puis envoyé via UART. Il n'est plus
  nécessaire de réserver un seul bloc PSRAM de la taille du TFT. La réserve
  totale de **2 MiB** demeure obligatoire.

**Ordre de test :** après `pio run`, installer d'abord le nouveau firmware
ESP32 et son SPIFFS, puis tenter la mise à jour Nextion avec le nouveau TFT
et `manifest.json` publiés ensemble sur le serveur HTTP. L'ancienne version
du firmware ESP32 n'a pas encore le préchargement PSRAM segmenté.

## RSSI Wi-Fi réel pour le petit Nextion 7.0.0

L'ESP32 calcule la puissance Wi-Fi de la station et l'encode en cinq niveaux
dans les bits 16 à 18 de `globals.vaStates`. Le HMI NX4832K035_011 affiche
les arcs de force multicolores (gris déconnecté, rouge faible, jaune moyen,
cyan bon, vert excellent), à partir d'images précompilées. Les mises à
jour suivent la synchronisation Home, sans commande série supplémentaire.
Ce changement nécessite une mise à jour **firmware ESP32 + TFT Nextion**.

Les captures du design ne sont pas un test matériel ; valider sur le vrai
écran la sortie de veille, l'animation et la barre Wi-Fi.

## Windows / Linux : polices des rendus Nextion

Les rendus HMI/TFT `pageHomeSwtch`, `pageCfgMenu` et `pageReboot`
ne doivent jamais imposer un chemin Linux `/usr/share/fonts/...`.
Le helper `nextion/scripts/font_compat.py` recherche d'abord DejaVu Sans
sous Linux puis la police Arial installée nativement sous Windows
(`%WINDIR%\\Fonts\\arial.ttf` et `arialbd.ttf`).

Les polices servent à dessiner les sprites et les aperçus PNG au moment de
la compilation : elles ne modifient **ni** les noms des objets HMI,
**ni** le protocole UDP, **ni** la compatibilité des pilotes RemoteDisplay
avec les HMI Nextion **6.0.0 et 7.0.0**. Les rendus sous Windows peuvent
présenter de petites différences typographiques par rapport à DejaVu.

Pour vérifier les polices et la compilation Nextion :

```bash
python nextion/scripts/test_nextion_font_portability.py
pio run -e nextion
```

La CI exécute ce test sous Linux et Windows (Python 3.14), puis lance
également la compilation HMI/TFT complète sur le runner Windows.
Aucune police n'est ajoutée au dépôt.
