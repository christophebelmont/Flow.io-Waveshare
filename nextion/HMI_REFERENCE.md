# Nextion V7 — HMI comme référence unique

> **Référence normative :** [nouvelle procédure officielle de fabrication](PROCEDURE_FABRICATION_HMI_TFT.md), qui remplace l'ancien processus utilisé jusqu'au 4 décembre 2026. Cette page décrit l'architecture et des commandes historiques : en cas de contradiction (notamment publication, génération du fond et `skip-worktree`), la procédure officielle prime. Vérifier la conformité réelle des scripts avant de les exécuter.

## Principe

Le **HMI officiel est la seule référence de conception** pour les écrans Nextion
Flow.io. Une source nxwright est une *décomposition du dernier HMI* destinée aux
modifications automatisées et aux diagnostics. La compilation finale du TFT
repart des éléments extraits de ce HMI, pas d'un renderer graphique indépendant.

Ce mécanisme ne nécessite **aucun serveur local ni démon**. Il fonctionne sur
Linux, Windows et macOS avec l'environnement virtuel nxwright épinglé par le projet.

## Fichiers officiels

| Écran | HMI de référence | TFT final |
| --- | --- | --- |
| 3,5″ — 480×320 | `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0.HMI` | `NX4832K035_011` |
| 5″ — 800×480 | `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI` | `NX8048P050_011` |
| 7″ — 800×480 | **Le même HMI que le 5″** | `NX8048P070_011` |

Les modèles 5″ et 7″ ont des identifiants matériels différents :
un TFT ne peut jamais être converti en renommant son fichier.


## Verrou de référence graphique, distinct du HMI technique

Le HMI reste la **référence technique** de ses pages, ressources, composants et
événements ; pour les changements d'apparence, le **dernier dessin explicitement
approuvé par l'utilisateur** est la **référence visuelle**. En particulier, ne
jamais reconstruire Anime à partir d'une ancienne image
`anim-artwork-800x480.avif` si la dernière approbation porte sur un dessin
différent. Avant `prepare`/`apply` : identifier ce dessin, le conserver,
relever son SHA-256, puis vérifier par inspection complète que le générateur
ouvre réellement la bonne image. Un commentaire « approved » et des tests de
composants ne suffisent pas.

**Avant toute publication HMI/TFT**, comparer le véritable PNG natif obtenu
à partir du HMI recompilé et réextrait avec la **même** référence approuvée,
zone par zone et pour les états ON/OFF ; consigner les écarts et conserver la
capture côte à côte. Si le fond a été remplacé, les pages et champs restent
pilotés par les vrais événements Nextion ; la télémétrie de démonstration
n'autorise pas de décaler/redimensionner d'autres éléments.

**Garde-fou automatique :** la publication locale de `pio run -e nextion` ou
l'étape GitHub Actions `Keep candidate HMI and TFTs` **n'est autorisée que si
une preuve de provenance du dessin approuvé et une validation visuelle
documentée existent**. Tant que le pipeline ne sait pas vérifier ce reçu,
désactiver son commit/push automatique et utiliser la validation
`--no-publish` / les artefacts temporaires sur une branche de test.
Une CI verte ne débloque pas cette règle. Voir les [verrous 1 à 3 du protocole
obligatoire](PROCEDURE_FABRICATION_HMI_TFT.md).

## Méthode de création d'une page graphique : fond immuable + widgets

Pour les skins construits sur un dessin complet approuvé (notamment Anime),
**ne jamais recréer ou redessiner le fond complet pour fabriquer le HMI**.
La référence graphique est le PNG original versionné (800 × 480 pour 5″/7″) ;
sa provenance et son SHA-256 sont vérifiés avant la génération. Le HMI
réconcilié reste la référence technique des pages, ressources, IDs,
événements et commandes.

- Fond : **copie exacte** de l'image approuvée, sauf les petites zones des
  chiffres d'exemple, des aiguilles figées et des corrections locales validées.
  Les machines, le canard, l'eau, les graduations et les contours ne sont pas
  reconstruits.
- Affichage : utiliser des **composants Nextion natifs** pour les valeurs
  vivantes, les unités, les polices, les effets d'ombre et la date/heure,
  dans les coordonnées approuvées.
- Actions : conserver les **zones tactiles et événements d'origine** ;
  lire l'état réel confirmé par Flow.io avant de changer visuellement
  une commande ON/OFF.
- Animations : isoler les **éléments mobiles seulement** dans des sprites
  ou images d'état extraits de la référence, sans déplacer/redessiner leurs
  carters, leurs pipes ou leurs bordures.
- Tests : vérifier le verrou des pixels hors régions dynamiques **avant**
  nxwright ; vérifier ensuite le véritable rendu HMI natif, les états/timers,
  les deux TFT matériels et la compatibilité Pillow **avant toute promotion**.

Références : `nextion/skins/ANIM_APPROVED_REFERENCE.json`,
`nextion/scripts/anim_reference_patches.py`,
`nextion/scripts/build_anim_candidate.py`,
`nextion/scripts/test_nextion_immutable_wallpaper.py` et
la section « Fabrication HMI sans redessiner le fond » du
[protocole obligatoire](PROCEDURE_FABRICATION_HMI_TFT.md).

## Cas 1 — Modification dans Nextion Editor

1. Ouvrir puis modifier le HMI de référence concerné.
2. Enregistrer le HMI dans son chemin versionné.
3. Depuis la racine du dépôt, exécuter :

   ```bash
   pio run -e nextion
   ```

Le pipeline détecte le SHA du HMI modifié, l'extrait avec nxwright dans un
répertoire temporaire, compare le HMI reconstruit à la décomposition,
simule toutes ses pages et compile les TFT propres aux modèles. **Après succès
seulement**, la source versionnée nxwright est resynchronisée depuis le HMI,
les TFT et le manifeste OTA sont actualisés et le reçu de référence est mis à
jour. En cas d'échec, les originaux sont restaurés.

Aucun script Python ne remplace automatiquement les images natives contenues
dans le HMI.

## Cas 2 — Modification effectuée par ChatGPT ou un script

**Ne pas éditer directement les anciennes sources nxwright canoniques.** Il
faut commencer par décomposer le HMI officiel et modifier cette décomposition.

Pour le 3,5″ :

```bash
python nextion/scripts/hmi_reference.py prepare --model NX4832K035_011
```

Pour la source commune 5″/7″ :

```bash
python nextion/scripts/hmi_reference.py prepare --model NX8048P050_011
```

Le dossier de travail obtenu est :

```text
.pio/nextion-hmi-edit/<MODELE>/source/
```

ChatGPT modifie les pages `.nx`, `.page.toml`, les images et les polices
**dans cette extraction exacte**. Les renderers Python restent utilisables
pour créer des ressources, mais uniquement **sur cette copie de travail**.
Ils ne modifient jamais automatiquement le HMI officiel.

Une fois la modification prête, valider et reconstruire :

```bash
python nextion/scripts/hmi_reference.py apply --model NX4832K035_011
```

Ou remplacer le modèle par `NX8048P050_011` pour 5″/7″.

`apply` vérifie que le HMI de départ n'a pas changé entre-temps. Il exécute :
nxwright check → build du **nouveau HMI** → extract et comparaison de tous les
éléments (code, composants, images comparées en pixels, polices) → nxwright
compile des TFT 3,5″, 5″ et 7″ → lecture native `tft-read` et simulation des
pages → promotion du nouveau HMI puis synchronisation des sources et du manifeste.

Le dossier de travail est conservé si une erreur survient. Il est supprimé
uniquement après la validation complète.

## Validation locale sans publication

Sur la branche RemoteDisplay, `pio run -e nextion -t no-publish` appelle
exactement `hmi_reference.py compile --no-publish` avec le Python PlatformIO.
Le comportement de `compile`, `force` et `apply` reste inchangé.

Christophe a ajouté l'option `--no-publish` aux actions Python `compile`, `force`
et `apply`. Elle permet de reconstruire les HMI/TFT et d'examiner les vraies
simulations PNG sans commit ni push automatique ; les artefacts locaux restent
validés et synchronisés. Par exemple :

```bash
python nextion/scripts/hmi_reference.py apply --model NX8048P050_011 --no-publish
```

La commande standard `pio run -e nextion` possède un mécanisme de publication
automatique pour les artefacts Nextion modifiés ; **son existence ne vaut pas
validation graphique**. Pour tout changement visuel, n'autoriser ce mécanisme
qu'après vérification explicite des trois verrous ci-dessus, sinon utiliser
`--no-publish` et empêcher la publication automatique.

## Publication automatique sur GitHub (détection automatique)

**Toute compilation locale valide d'abord les HMI, sources nxwright, TFT et
manifeste.** La compilation fonctionne aussi pour un simple clone public,
sans compte GitHub et sans configuration spéciale.

Après validation, le script recherche des changements Nextion à publier,
sans toucher aux autres modifications du dépôt :

1. **Aucun changement ou commit Nextion en attente :** il termine
   immédiatement, sans accès réseau, commit ni push. Les modifications
   d'horodatage du manifeste, ainsi que les changements de firmware ESP32 ou
   SPIFFS dans ce manifeste partagé, ne déclenchent PAS de publication Nextion.
2. **Changements à publier :** il vérifie l'URL effective de push de `origin`,
   puis fait un **`git push --dry-run` non interactif** vers une référence
   temporaire *simulée*. Aucune référence distante n'est créée et le test
   ne modifie ni l'index ni le HEAD local.
3. **Droits non confirmés (clone en lecture seule, sans authentification,
   connexion indisponible ou délai dépassé) :** les fichiers validés restent
   en local, sans commit ni push automatique ; PlatformIO termine avec
   `SUCCESS`.
4. **Pré-vérification réussie :** seuls les HMI, les sources nxwright,
   les reçus de synchronisation et les trois TFT natifs (dont leurs copies
   `binary/`) sont publiés vers `origin/<branche courante>` sans `--force`.

Le manifeste HTTP `binary/manifest.json` est toujours actualisé après
compilation, mais **jamais** publié automatiquement par Nextion : son entrée
dans Git constitue uniquement une version initiale destinée aux nouveaux clones.
Le cache Git local `skip-worktree` masque les changements générés, et le
manifeste de diagnostic `.pio/local-release/manifest.json` conserve une copie
identique.

Le test est non interactif (`GIT_TERMINAL_PROMPT=0`,
`GCM_INTERACTIVE=never`, SSH sans demande de mot de passe) et limité
à 15 secondes en cas de problème réseau. Les mécanismes de compilation et
de publication sont identiques sur Windows, Linux et macOS.

**Limite importante :** un push `--dry-run` est une indication, pas une
garantie définitive des droits. Les règles de protection de branche, les
changements de permissions et les courses réseau peuvent encore empêcher
le push réel. Dans ce cas, l'échec reste explicite : le commit local et
les fichiers validés sont conservés pour une nouvelle tentative.

Le clone doit conserver une seule destination `origin` légitime sous
`github.com/<propriétaire>/Flow.io-Waveshare` (HTTPS ou SSH) pour que la
publication soit envisageable. Aucun autre projet n'est ciblé par la
publication automatique.

Sur GitHub Actions, aucun commit ni push automatique n'est exécuté.

## Manifeste OTA : clone initial et mises à jour locales

Un `git clone` récupère `binary/manifest.json`, conservé dans Git
comme **version initiale**. Dès la première compilation, le même fichier
est régénéré atomiquement à partir des BIN et TFT réellement présents dans
`binary/`, avec leurs tailles et empreintes SHA-256. Les builds suivants
continuent de l'actualiser. Le serveur HTTP, ses URL et `manifest.json`
restent inchangés.

Après génération, le script marque localement
`binary/manifest.json` `skip-worktree` dans l'index Git. Une mise à jour
normale de sources/HMI/TFT peut alors être récupérée par `git pull --ff-only`
sans perte des données OTA locales et sans stash du manifeste. La publication
automatique Nextion n'inclut plus le manifeste initial : elle ne pousse que
les fichiers HMI, sources, reçus et TFT validés.

**Limite de Git :** si un commit distant modifie explicitement
`binary/manifest.json` lui-même, Git peut encore refuser le pull.
Ces publications du manifeste de référence sont donc réservées aux demandes
explicites, pas aux compilations automatiques.

Pour retrouver volontairement la version du dernier commit Git (en perdant
les entrées locales générées) :

```bash
git update-index --no-skip-worktree -- binary/manifest.json
git restore --source=HEAD --worktree -- binary/manifest.json
```

La prochaine compilation recrée le manifeste à partir des binaires présents
et réactive sa protection. Les manifestes A/B, ZIP OTA et l'export indépendant
`NextionRemoteDisplay/binary/manifest.json` restent inchangés.

## Cas 3 — Aucun changement

```bash
pio run -e nextion
```

Un reçu HMI-first de format 3 est exigé : les anciens reçus format 2
ne prouvent pas que les TFT provenaient du HMI et imposent une migration
initiale. Les SHA des HMI et des TFT dans le manifeste sont ensuite vérifiés.
Si tout est cohérent, aucune compilation,
écriture du HMI ou modification du manifeste n'est réalisée.

## Cas 4 — Une source nxwright a été modifiée en dehors du HMI

Le processus **s'arrête** : ces changements ne peuvent pas prendre autorité
sur un HMI plus récent. La procédure correcte consiste à les reporter dans
une décomposition fraîche du HMI avec `prepare`, puis à utiliser `apply`.
La source d'origine n'est pas écrasée silencieusement.

## Validations et récupération

- Version nxwright épinglée ; environnement virtuel isolé dans `.pio`.
- Tests de reconstruction sans perte de pages, événements, composants,
  coordonnées, polices ou pixels d'images (le champ d'affichage `app.name`
  peut être normalisé par le nom du fichier HMI reconstruit).
- Simulations PNG réelles par page :
  `.pio/nextion-output/<MODELE>/7.0.0/hmi-master-pages/`.
- Vérification native des identifiants TFT 5″ et 7″ et des SHA-256 du manifeste.
- Sauvegarde/restauration des fichiers suivis en cas d'échec de publication.
- Aucune mise à jour OTA directe : le commit/push GitHub intervient après validation ;
  tester les TFT sur les écrans physiques avant déploiement OTA.

**Commandes avancées :** `pio run -e nextion -t sync` utilise le même
processus HMI-first ; `-t force` recalcule les TFT depuis les HMI de référence
sans prendre d'anciennes sources nxwright comme point de départ.

### Empreintes identiques sous Windows, Linux et macOS

Le reçu HMI format 3 calcule désormais les empreintes des scripts et des
sources nxwright (.nx, .toml, .py) avec une normalisation limitée aux fins de
ligne CRLF/LF. Un checkout Windows n'est ainsi plus interprété comme une
modification indépendante du HMI, tandis que les images PNG et polices ZI
restent comparées octet pour octet. Les chemins macOS avec espaces et caractères
Unicode sont également couverts par un test de non-régression. Les véritables
modifications des sources restent bloquées tant que le HMI maître n'a pas
été préparé et validé par le processus officiel.

### Catalogue OTA sur la branche RemoteDisplay

Les commandes `pio run`, `pio run -e NextionRemoteDisplay`, `pio run -e all`
et `pio run -e nextion -t manifest` actualisent le **même** catalogue HTTP
`binary/manifest.json`, avec la version RemoteDisplay réellement compilée.
Le manifeste de diagnostic `.pio/local-release/manifest.json` est son miroir
identique, non versionné. Aucune modification du serveur HTTP n'est nécessaire.
