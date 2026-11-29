# Nextion 5″ + 7″ — 800 × 480, one HMI source, two TFT targets

**Preparation only, not a release.** Nothing in this folder enables distribution
of a new 800 × 480 TFT. Existing 3.5″ v7 and 5″/7″ v6 remain unchanged.

## Decision and evidence

The 5″ `NX8048P050_011` and 7″ `NX8048P070_011` are both Intelligent-series
800 × 480 screens. The design, pages, component names, events, picture IDs and
UART/UDP protocol can be shared. But Nextion TFT header bytes 0x2e–0x31 embed
a **model-specific device ID**; a renamed TFT is unsafe. nxwright's pinned
model registry provides:

| Device | Embedded TFT device ID (hex) | Versioned output |
| --- | --- | --- |
| 5″ / `NX8048P050_011` | `883d9555` | `FlowIO_Nextion_NX8048P050_011-<version>.tft` |
| 7″ / `NX8048P070_011` | `a7ba27da` | `FlowIO_Nextion_NX8048P070_011-<version>.tft` |

The historical 6.0.0 release already has **one HMI** under
`FlowIO_Nextion_NX8048P050_011-6.0.0.HMI` and **two model-specific TFTs**.
Do not modify these reference files. Another 800 × 480 HMI exists in
`stephdust/Flow.io-RemoteDisplay` at
`nextion/src/Flowio_Intelligent_800x480.HMI`. Before migrating to 7.0.0,
compare that project with the main repo's historical HMI: they are not
assumed interchangeable just because their resolution matches.

A third-party tool can retarget parts of a TFT header, but it does not
guarantee full hardware compatibility. **Do not flash an edited header or
rename a TFT as a model conversion.** Build from the same source twice.

## Shared source and safe staging

Future editable sources, after a reviewed migration of the legacy HMI:

```text
nextion/tests/NX8048P050_011/7.0.0/source/
  app.toml                  # one canonical shared 800 × 480 project
  pages/                    # same names and IDs for both screens
  pictures/                 # the same graphics
  fonts/
```

**Do not copy the 480 × 320 project into this location:** the shared source
must be the original 800 × 480 content, not a resized 3.5″ HMI.

## Version HMI 7.0 et essai OTA 7 pouces

- La version que Flow.io lit dans l'écran vient de `globals.vaVersion.txt`, **pas du seul nom du TFT**. Dans la source commune 7.0, les deux métadonnées `app.toml:name` et `globals.vaVersion.txt` doivent indiquer `7.0.0`.
- À partir de la source V7 éditable, `nxwright` construit **les deux modèles 5″ et 7″**, puis compare les captures des neuf pages à la 6.0. Le contenu visuel et les événements Nextion restent inchangés.
- Dans la version de test locale, la commande standard de compilation/rafraîchissement du manifeste conserve **le TFT 3,5″ 7.0 officiel** et ajoute dans `binary/` **le TFT 7″ 7.0 candidat**, destiné aux tests matériels du propriétaire. La page MAJ doit afficher la version disponible `7.0.0` pour le 7″ si le serveur HTTP utilisé expose ce nouveau `binary/manifest.json` et le TFT correspondant.
- **Le 5″ reste compilé et contrôlé à chaque changement**, mais son TFT n'est pas publié dans le manifeste OTA local avant l'essai matériel de Christophe.
- Attention : le firmware doit activer les menus « ligne tactile complète » **uniquement pour le modèle NX4832K035 3,5″ en 7.0.0**, jamais pour le HMI 800×480 5″/7″ qui garde l'architecture graphique de la 6.0.
- L'écran déjà flashé en 6.0 continue logiquement de signaler **version installée : 6.0.0** jusqu'à son premier flash réussi en 7.0. Vérifier séparément « version disponible », « version installée », puis la détection après redémarrage.
- Les fichiers `nextion/releases/6.0.0/` et la release 3,5″ 7.0 restent inchangés. Aucun essai distant en UDP ne remplace la validation d'un Nextion local pour la mise à jour UART.

## Migration 6.0 → 7.0 (sans changement graphique)

Le HMI commun de référence est `nextion/releases/6.0.0/FlowIO_Nextion_NX8048P050_011-6.0.0.HMI`. La conversion explicite extrait **ce HMI original** sans le modifier, conserve ses images, polices, pages et événements, et génère deux compilations distinctes pour le 5″ et le 7″. La version 7.0 porte sur les noms des artefacts de sortie ; aucune refonte visuelle n'est appliquée.

```sh
python nextion/scripts/build_nextion_800x480.py --migrate-6 --version 7.0.0 --build --download
```

Les sorties restent isolées dans `.pio/nextion-output/800x480/7.0.0/`, sans publication OTA automatique. La migration n'est **pas encore une compilation validée sur matériel** et ne remplace ni les releases 6.0 ni la chaîne 3.5″. Avant diffusion, comparer pages, ressources graphiques, identifiants de composants et comportement des boutons avec la version 6.0.

Run the new helper from the repository root:

```sh
# Read-only; source not required yet.
python nextion/scripts/build_nextion_800x480.py

# Preflight the archived TFT identities without changing a file:
python nextion/scripts/test_nextion_800x480_dual.py

# Only AFTER the shared 7.0.0 source exists and has been reviewed:
python nextion/scripts/build_nextion_800x480.py \
  --source nextion/tests/NX8048P050_011/7.0.0/source \
  --version 7.0.0 --build --download

# Optional migration experiment from the archived HMI; does not touch it:
python nextion/scripts/build_nextion_800x480.py \
  --legacy-hmi nextion/releases/6.0.0/FlowIO_Nextion_NX8048P050_011-6.0.0.HMI \
  --version 6.0.0 --build --download
```

The helper uses **the same pinned nxwright installation** as the 3.5″ build.
It extracts/copies the common source into an ignored temporary tree under
`.pio/`. For each target it makes a fresh independent copy, runs
`nxwright device ... --screen NX8048P050` or `NX8048P070`,
then `nxwright check`, `compile`, and `tft-read`. It validates the
800 × 480 dimensions, the exact 4-byte hardware model in each TFT, and
the maximum 6 MiB current Nextion PSRAM staging capacity before locally
publishing **one HMI** and **two distinct TFTs**:

```text
.pio/nextion-output/800x480/7.0.0/
  FlowIO_Nextion_NX8048P050_011-7.0.0.HMI
  FlowIO_Nextion_NX8048P050_011-7.0.0.tft
  FlowIO_Nextion_NX8048P070_011-7.0.0.tft
```

The helper does **not** touch `binary/`, `manifest.json`, any `releases/`
files, or the `pio run -e nextion` build for 3.5″. Nor does it
create a 7.0.0 TFT automatically from an unrelated legacy HMI.

## Publishing — later, only after both real screens pass

1. Review the editable 800 × 480 source and compare every page against
   the existing 5″/7″ reference. Preserve component IDs, pages, fonts,
   touch areas, alarm display, and UTC/local clock handling.
2. Run tests, both nxwright compilations, TFT header/integrity and
   actual rendered PNG inspections at **800 × 480**.
3. Test 5″ TFT on the real 5″, and 7″ TFT on the real 7″, including boot,
   wake, navigation, firmware OTA, UART local and UDP RemoteDisplay.
4. Only then **atomically publish both TFTs** into
   `nextion/releases/<version>/` and `binary/` with one manifest:
   `display_compatibility = NX8048P050_011` or `NX8048P070_011`,
   plus `size` and `sha256` for each.
5. The existing ESP32 OTA selector already distinguishes compatible
   models and refuses an incompatible/unknown artifact. Do not weaken
   that check or add a shared/universal model key.

The workflow for the future 5″/7″ build should be separate from the
existing 3.5″ CI. `pio run -e nextion` currently remains **3.5″ only**.
Do not activate an automatic 5″/7″ release build without a validated
800 × 480 source and real-device approval.

The 5″/7″ graphics and HMI commands can be shared with the
`Flow.io-RemoteDisplay` UDP transport; **no RemoteDisplay firmware change
is needed for this read-only build preparation**. Protocol changes later
require validation in both repositories.
