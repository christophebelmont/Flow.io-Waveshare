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

Pour examiner les artefacts compilés et les comparaisons PNG avant tout commit,
utiliser `apply --model NX8048P050_011 --no-publish` (ou le modèle 035).
Cette option conserve tous les contrôles de compilation, de synchronisation et
de manifeste et met à jour les fichiers locaux, mais ne lance aucun commit/push.
Elle est également disponible pour les actions Python `compile` et `force`.
La publication automatique de `pio run -e nextion` reste inchangée.

## Publication automatique sur GitHub

**Chaque compilation locale réussie exécute la publication GitHub automatiquement.**
Le HMI reste la référence : nxwright le décompose, contrôle les pages/images,
compile les trois TFT, puis **après réussite uniquement** le système :

1. Vérifie les empreintes des deux HMI, des sources dérivées et des trois TFT
   contre le manifeste OTA et les reçus de synchronisation format 3.
2. Prépare **seulement** les deux HMI, les deux dossiers de sources nxwright,
   leurs reçus, les trois TFT versionnés, leurs copies binary/ et le manifeste.
3. Crée un commit Git Nextion automatique et le pousse sur
   **origin/<branche courante>** du dépôt Flow.io-Waveshare configuré dans le
   clone, quel que soit son propriétaire GitHub. L'URL effective de push de
   `origin` doit désigner un seul dépôt `github.com/<propriétaire>/Flow.io-Waveshare`
   en HTTPS ou SSH (`git remote get-url --push --all origin`).

Le push n'utilise **jamais --force**, n'ajoute pas les modifications d'autres
parties du dépôt et ne fonctionne pas lorsque origin vise le dépôt de Christophe.
Le dépôt local doit avoir Git, un compte authentifié avec droits d'écriture
et une branche active (par exemple dev). Sur les runners GitHub Actions,
l'étape de push est volontairement désactivée : les jobs de test sont
toujours en lecture seule et ne créent pas de boucle de commits.

**Si l'envoi échoue :** le message [NEXTION ÉCHEC] indique si la cause est
l'authentification, le réseau, un conflit avec la branche distante,
une identité Git absente, un TFT invalide ou une erreur nxwright.
Les fichiers HMI/TFT validés et le commit local sont préservés.
Le retour PlatformIO est alors un échec de **publication**, même si
la compilation locale est passée. Après avoir corrigé la cause, exécuter
à nouveau pio run -e nextion : le système retente le push du commit local.

Lorsque les fichiers n'ont pas changé et que le dernier commit Nextion
est déjà en ligne, aucun commit ni accès réseau supplémentaire n'est effectué.
En cas de besoin d'un diagnostic Python complet, utiliser NEXTION_DEBUG=1.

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
