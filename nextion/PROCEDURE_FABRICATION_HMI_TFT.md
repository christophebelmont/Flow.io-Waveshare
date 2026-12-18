# Procédure de fabrication HMI/TFT Nextion

Version allégée du 18 décembre 2026. Elle remplace la procédure en six phases du 5 décembre 2026.

## Règles qui ne changent pas

1. **Le HMI est la seule référence.** Les sources nxwright et les TFT en sont extraits ou compilés, jamais l'inverse.
2. **Rien ne bouge hors de la demande.** Une nouvelle page s'ajoute à la fin ; les numéros des pages, composants, images et polices existants restent identiques.
3. **Le propriétaire valide l'aspect avant la fabrication**, sur une maquette à la taille réelle de l'écran. Un écart ultérieur lui est montré.
4. **Aucun TFT, firmware ou manifeste OTA n'est commité ou publié sans son accord explicite.**
5. **Local et distant.** Une fonction raccordée à Flow.io doit marcher en UART local et derrière le RemoteDisplay en UDP. Le code commun va dans `shared/hmi`.
6. **En cas de doute ou d'échec, on s'arrête et on le dit.** Un contrôle non fait est annoncé comme tel, en particulier l'essai sur l'écran réel.

## Écrans

| HMI | Écrans | TFT |
|---|---|---|
| `NX4832K035_011` | 3,5″, 480 × 320 | `NX4832K035_011` |
| `NX8048P050_011` | 5″ et 7″, 800 × 480 | `NX8048P050_011` et `NX8048P070_011`, compilés séparément |

Ne jamais renommer un TFT pour un autre modèle.

## 1. Maquette

- Partir du HMI publié et de la demande. Signaler tout de suite ce qui manque dans le firmware.
- Présenter la maquette et les états utiles, puis attendre l'accord.

## 2. Fabrication

Dans l'environnement Python nxwright épinglé (version dans `scripts/run_nextion.py`) :

```bash
nxwright extract nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI design
# modifier design/ : nxwright new-page, nxwright picture, pages/*.page.toml, pages/*.nx
python nextion/scripts/hmi_fabricate.py \
  --master nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI \
  --design design --new-page NOUVELLE --edited-page MODIFIEE --output sortie
```

Cette commande, pour les deux HMI :

- reconstruit le HMI, le réextrait et vérifie que l'aller-retour est sans perte ;
- refuse tout changement hors des pages déclarées, dans les sources comme dans les pixels affichés ;
- compile le TFT 3,5″, ou les TFT 5″ et 7″, puis contrôle leur intégrité, leur modèle et la limite de 6 Mio.

Ensuite :

- **surveiller la taille du TFT** : Flow.io le charge en entier en PSRAM et garde 400 Kio libres. Un TFT plus gros que le précédent peut être refusé (« Nextion PSRAM insufficient »). Éviter les images plein écran, réutiliser les images existantes et les boutons dessinés par l'écran ;
- simuler la page avec ses vraies trames et regarder les captures (exemple : `scripts/test_nextion_calibration_runtime.py`) ;
- si le C++ change, lancer les tests du module partagé et compiler Flow.io **et** le RemoteDisplay ;
- exécuter `python nextion/scripts/test_nextion_pillow_compat.py`.

## 3. Publication

- Commiter ensemble le HMI, ses sources extraites, `editor-sync.json` et les aperçus des pages touchées.
- Indiquer ce qu'il faut mettre à jour : TFT, Flow.io, SPIFFS, RemoteDisplay, et dans quel ordre.
- Après accord pour l'OTA, commiter **ensemble** les TFT et `nextion/ota-published-manifest.json` (date, taille et SHA-256). Sans lui, `pio run` et `-t manifest` échouent. Contrôler avec `python scripts/tests/test_nextion_canonical_export.py` avant de pousser.
- Ensuite, à la racine du projet, régénérer le manifeste local `binary/manifest.json` :

```bash
git pull --ff-only
pio run -e nextion -t manifest
```

- Finir par l'essai sur l'écran réel.

## Ce qui a été supprimé

Les contrats JSON par composant, les reçus et verrous entre phases, les revues JSON à remplir et les plans de revue ne sont plus exigés. Les fichiers déjà présents dans `component-contracts/` et `validation/` restent comme archives. `hmi_reference.py` reste utilisé par `pio run -e nextion` ; ses commandes de revue sont facultatives.
