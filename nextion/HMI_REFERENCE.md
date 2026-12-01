# Nextion V7 — HMI comme référence unique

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

La commande standard `pio run -e nextion` garde sa politique de publication
automatique sécurisée, si des artefacts Nextion ont réellement changé.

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
4. **Pré-vérification réussie :** seuls les deux HMI, leurs sources nxwright,
   leurs reçus, les trois TFT natifs, leurs copies `binary/` et, seulement
   lorsque son contenu Nextion a réellement changé, le manifeste OTA
   sont pris en compte pour un commit automatique, puis publiés sur
   `origin/<branche courante>` sans `--force`.

Le manifeste est partagé avec ESP32 et SPIFFS : des modifications limitées à
ces autres firmwares n'entraînent aucun commit Nextion. Lorsqu'une modification
Nextion et une modification ESP32/SPIFFS sont simultanément présentes dans le
même manifeste, l'auto-publication s'abstient de créer un commit mélangé :
les fichiers sont conservés localement, en attendant une publication cohérente.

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

## Manifestes publiés et manifestes locaux

Le fichier versionné `binary/manifest.json` représente le catalogue OTA
**publié**. La compilation normale du firmware ESP32/SPIFFS (`pio run`)
ne doit jamais l'écraser avec les empreintes des binaires construits localement.
Son catalogue de diagnostic est généré sous
`.pio/local-release/manifest.json` (non suivi par Git). Les binaires et
manifestes de release locale restent disponibles comme auparavant dans
`binary/`, notamment `release.json` et les ZIP A/B.

Les builds Nextion explicites peuvent actualiser `binary/manifest.json`,
mais uniquement les entrées Nextion : ils conservent sans modification les
entrées ESP32 et SPIFFS publiées, même lorsqu'une compilation locale a produit
des binaires différents. Cela évite les modifications involontaires du
manifeste entre deux synchronisations, sans masquer les éditions HMI.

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

### Branche RemoteDisplay intégrée

Le catalogue versionné `binary/manifest.json` est réservé aux publications
Nextion effectivement modifiées et validées. Il n'est jamais régénéré par
`pio run`, `pio run -e NextionRemoteDisplay`, `pio run -e nextion -t manifest`
ou `pio run -e all`. Ces commandes alimentent le catalogue ignoré
 `.pio/local-release/manifest.json`, dans un répertoire HTTP autonome qui
contient aussi les BIN, TFT, manifestes A/B et ZIP référencés. Les copies
sont vérifiées par SHA-256, actualisées uniquement si leur contenu change,
et le catalogue est écrit en dernier. Les exports habituels restent dans
`binary/`.

Pour les OTA locales, utiliser le serveur HTTP habituel avec
`.pio/local-release` comme racine, ou ce chemin dans la configuration
`updatePath` si le serveur sert la racine du dépôt. Le nom `manifest.json`,
les URL relatives, les routes OTA et le catalogue GitHub restent inchangés.
`pio run -e all` vérifie le catalogue local, le ZIP A/B et le firmware
RemoteDisplay actif, y compris si SCons a réutilisé son build.
