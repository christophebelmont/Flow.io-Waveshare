# Guide utilisateur — cartes Flow.io pour Home Assistant

Ce guide explique comment installer les cartes Flow.io dans Home Assistant (HA), les retrouver et les utiliser. Un addendum en fin de document s'adresse à ceux qui modifient les cartes, les compilent et publient les releases.

## 1. Avant de commencer

- Un contrôleur Flow.io (firmware à jour) visible dans Home Assistant : son appareil et ses entités (`sensor`, `switch`, `button`, `select`…) doivent apparaître dans **Paramètres → Appareils et services**.
- HACS installé dans Home Assistant (le magasin HACS est aussi appelé « Marketplace »).
- Un compte Home Assistant **administrateur** pour installer et pour configurer les cartes : les éditeurs lisent le registre des appareils, réservé aux administrateurs.
- Plusieurs Flow.io sont possibles : chaque carte demande de choisir l'instance et ne mélange jamais deux contrôleurs.

## 2. Installer les cartes avec HACS (Marketplace)

1. Ouvrir **HACS** dans le menu latéral de Home Assistant.
2. Menu **⋮** en haut à droite → **Dépôts personnalisés**.
3. Coller l'adresse GitHub du dépôt Flow.io (`https://github.com/<propriétaire>/<dépôt>`), choisir la catégorie **Dashboard** (ou **Plugin** selon la version de HACS), puis **Ajouter**.
4. Rechercher **Flow.io Home Assistant Cards** dans HACS, ouvrir la fiche, choisir la dernière version et cliquer sur **Télécharger**.
5. Recharger le navigateur sans cache (Ctrl + F5, ou vider le cache de l'application mobile). Redémarrer Home Assistant n'est en principe pas nécessaire pour une carte.
6. Contrôler la ressource : **Paramètres → Tableaux de bord → ⋮ → Ressources**. Elle doit contenir :
   `/hacsfiles/flowio-home-assistant-cards/flowio-home-assistant-cards.js` de type **Module JavaScript**. HACS l'ajoute normalement seul ; ne pas en ajouter une seconde copie (ancienne installation manuelle).

**Méthode rapide (lien « My Home Assistant »)** : au lieu des étapes 1 à 3, ouvrir ce lien en remplaçant `<propriétaire>` par le propriétaire du dépôt GitHub. La première fois, la page demande l'adresse de votre Home Assistant, puis ouvre directement la fiche du dépôt dans HACS :

`https://my.home-assistant.io/redirect/hacs_repository/?owner=<propriétaire>&repository=Flow.io-Waveshare&category=plugin`

Il reste ensuite à cliquer sur **Télécharger** (étape 4). Le lien installe le paquet ; il ne place pas les cartes sur un tableau de bord (voir la section 4).

L'installation manuelle (copie du fichier) est décrite dans [HACS.md](HACS.md).

## 3. Mettre à jour

HACS signale les nouvelles versions (numéro `année.mois.jour.N`, par exemple `2026.12.15.23`). Ouvrir la fiche, **Mettre à jour**, puis recharger le navigateur sans cache.

## 4. Trouver et ajouter une carte

1. Ouvrir un tableau de bord, puis **⋮ → Modifier le tableau de bord** (ou le crayon).
2. **+ Ajouter une carte**.
3. Taper **Flow.io** dans la recherche : toutes les cartes apparaissent avec un aperçu.
4. Choisir la carte. Dans l'éditeur, sélectionner **Instance Flow.io** (pré-sélectionnée si vous n'avez qu'un contrôleur), puis régler les options et **Enregistrer**.

### Les cartes disponibles

| Carte (nom dans la liste) | Usage |
|---|---|
| Flow.io État du bassin | Bandeau d'état et jauges Eau, ORP, Air, pH, Pression |
| Flow.io Piscine | Vue complète : mesures, équipements, modes, cuves, filtration |
| Flow.io Filtration | Plage de filtration (frise), pompe animée quand elle tourne |
| Flow.io Traitement | Chlore/brome, électrolyse, oxygène actif |
| Flow.io Équipements | Tuiles des équipements (bascule par l'icône) |
| Flow.io Lien | Logo Flow.io et lien `http://<IP>` vers l'interface web (nouvel onglet) |
| Flow.io Modes | Trois boutons : Auto, Manuel, Hiver |
| Flow.io Sondes | Sondes en barres ou jauges |
| Flow.io Alarmes / Gestion des alarmes | Synthèse, détail et acquittement |
| Flow.io État système | IP, mémoire, durée de fonctionnement, versions Flow.io / Nextion / Remote Display |
| Flow.io Forçage | Marche/arrêt temporaire d'un équipement |
| Flow.io Graphique / Historiques / Historique des états | Courbes et frises sur l'historique HA |
| Flow.io Équipements du bassin | Durées de fonctionnement et remises à zéro |
| Flow.io PAC Polytropic / AquaGem | Pompe à chaleur et pompe à vitesse variable (RS485) |

Le détail de chaque carte (options, exemples YAML) est dans le [README](../README.md).

## 4 bis. La carte unique « Flow.io »

Une seule carte remplace les cartes séparées. On la compose **élément par élément** dans l'éditeur visuel.

**Réglages généraux** : titre, instance Flow.io (détectée automatiquement), design (Flow.io ou standard), nombre de colonnes (automatique, ou 1 à 4).

**Ajouter des éléments** (groupes déroulants, une carte neuve ne contient que le logo Flow.io) :
- **Piscine** : logo, mesures Eau, Air, pH, ORP, Pression (jauge en demi-cercle par défaut, ou 3/4 de cercle, barre, valeur seule ; les zones de couleur indiquent la qualité), lien.
- **Entrées** : une entrée analogique (jauge) ou numérique (pastille d’état, case à cocher), choisie directement par son nom dans la liste ; boutons « Toutes les entrées analogiques / numériques » pour tout ajouter d'un coup.
- **Équipements** : une sortie (interrupteur, case à cocher, bouton, tuile ou pastille d'état), un choix (liste ou boutons, par exemple le mode de traitement), un réglage (champ, curseur ou boutons + et −, par exemple une consigne), « Toutes les sorties », puis les blocs Filtration, Traitement, Actionneurs et forçage.
- **Appareils RS485** : PAC Polytropic et AquaGem (toujours proposées : à ajouter à la main).
- **Alarmes** : « Toutes les alarmes », synthèse et gestion des alarmes.
- **Système** : une valeur (ligne, tuile ou texte), état système.
- **Historique** : historique, historique des états, graphique.
- **Séparateur** : une ligne, avec titre et icône facultatifs, entre deux éléments.

Chaque élément a son **nom**, son **icône** (sélecteur d'icônes de Home Assistant), son **mode d'affichage** et son **entité**. Les éléments se déplacent avec les flèches, se masquent avec la case ou se suppriment.

Exemple de YAML :

```yaml
type: custom:flowio-card
title: Piscine
design: flowio
columns: 2
sections:
  - type: logo
  - type: measure
    role: ph
    display: three_quarter
  - type: switch
    entity: switch.mon_flowio_io_flt_pmp
    display: toggle
  - type: separator
    title: Alarmes
  - type: alarms
```

Les anciennes cartes séparées ne sont plus proposées : recréer la carte en ajoutant les éléments équivalents. Les cartes « État du bassin », « Modes », « Équipements » et « Sondes » sont remplacées par des éléments.

## 5. Réglages communs

- **Instance Flow.io** : le contrôleur à afficher. Les listes d'entités de l'éditeur sont filtrées sur cette instance.
- **Design** : *Flow.io* (par défaut, fond bleu et vague) ou *Standard* (thème Home Assistant).
- **État du bassin** :
  - *Forme des jauges* : demi-cercle (par défaut), 3/4 de cercle (`three_quarter`), barre (`bar`) ou valeurs seules (`value`) ;
  - *Échelles* : minimum et maximum modifiables (par défaut ceux de l'entité, sinon ceux du firmware) ;
  - *Couleurs des températures* : couleur au choix pour l'eau et l'air ;
  - pH, ORP et pression sont colorés par zones (vert, jaune, orange, rouge).
- **YAML** : chaque carte peut aussi s'écrire à la main, par exemple :

```yaml
type: custom:flowio-header-card
controller: <instance Flow.io>
gauge_style: bar
colors:
  water_temperature: teal
```

## 6. Si quelque chose ne s'affiche pas

| Symptôme | Cause et solution |
|---|---|
| La carte n'apparaît pas dans la liste | Ressource absente ou en double, cache : recharger sans cache, contrôler la ressource (§ 2) |
| « Choisir l'instance Flow.io » | Aucune instance sélectionnée ou compte non administrateur : choisir l'instance dans l'éditeur, utiliser un compte administrateur |
| Message d'erreur sur `entity_prefix` | Ancienne configuration : l'option n'existe plus, choisir l'instance dans l'éditeur |
| « Non diffusée vers HA » | La mesure n'est pas publiée par le firmware : activer-la dans la page web Flow.io **Diffusion des données** (les nouvelles mesures d'équipements sont désactivées par défaut) |
| Valeur « Indisponible » | L'entité existe mais HA ne reçoit pas de valeur : vérifier le contrôleur et la connexion |
| Le commutateur d'alarmes manque | Nécessite un firmware récent (interrupteur `alm_enabled`) |

## 7. Addendum — modifier les cartes, compiler et publier une release

*Pour les contributeurs. Toutes les commandes sont identiques sous Windows, Linux et macOS.*

### 7.1 Règles de travail

- Code dans `HomeAssistant/src` (TypeScript, composants Lit), tests unitaires dans `HomeAssistant/tests`, tests de bout en bout dans `HomeAssistant/e2e`, démos dans `HomeAssistant/demo`.
- Pas de nom d'instance en dur (utiliser `unit_a` / `unit_b` dans les tests et démos), pas de préfixe `fio`, aucun appel MQTT direct (services et entités natifs de HA), jamais de propriétaire de dépôt en dur.
- Un seul endroit pour chaque élément commun : design et vague dans `src/design.ts`, instances dans `src/instance.ts` et `src/instance-registry.ts`, jauges dans `src/gauge-model.ts` et `src/gauge-quality.ts`. Les normaliseurs de configuration passent par `withDesign`.
- Travailler sur la branche de développement des cartes, jamais directement sur `main`.
- Suivre l'avancement et les décisions dans [SUIVI.md](../SUIVI.md) et [CHANGELOG.md](../CHANGELOG.md).

### 7.2 Compiler et tester (PlatformIO uniquement)

Depuis la racine du dépôt firmware :

| Commande | Effet |
|---|---|
| `pio run -e homeassistant` | Tests unitaires, vérification TypeScript, bundle `dist/` |
| `pio run -e homeassistant -t check` | Vérification TypeScript seule |
| `pio run -e homeassistant -t test` | Tests unitaires (vitest) |
| `pio run -e homeassistant -t e2e` | Tests Playwright dans Docker ; compte rendu dans `HomeAssistant/playwright.txt` |
| `pio run -e homeassistant -t audit` | Audit des dépendances npm |
| `pio run -e homeassistant -t package` | Paquet HACS local dans `HomeAssistant/binary/<version>` |

- Node 24 minimum ; PlatformIO le télécharge au besoin.
- Les tests e2e **doivent** tourner dans Docker (image officielle Playwright) : sinon les captures README diffèrent d'une machine à l'autre. Docker est requis.
- Régénérer les captures README après un changement visuel : `FLOWIO_HA_UPDATE_SNAPSHOTS=1 pio run -e homeassistant -t e2e` (Windows PowerShell : `$env:FLOWIO_HA_UPDATE_SNAPSHOTS=1`), puis commiter les images de `HomeAssistant/docs/`.
- Ne jamais commiter `playwright.txt`, `playwright.local.config.ts`, `node_modules`, `dist`, `test-results`.

### 7.3 Aperçu rapide

`HomeAssistant/demo/index.html` (carte Piscine) et `demo/cards.html` (autres cartes, avec `?design=standard` ou `?g=bar`) servent à vérifier le rendu avec des données fictives (`npm run demo` dans `HomeAssistant`, puis `http://127.0.0.1:4173/demo/`).

### 7.4 Commiter et publier une release

1. Vérifier : `pio run -e homeassistant -t test` puis `-t e2e` (tout doit passer, y compris les captures).
2. Mettre à jour `CHANGELOG.md` et `SUIVI.md`.
3. **Commiter puis pousser** sur la branche distante : `git push origin <branche>`. La publication utilise le commit `HEAD` exact ; s'il n'est pas sur GitHub, la création de la release échoue (`target_commitish is invalid`).
4. Publier : `pio run -e homeassistant -t release`. La version suit le firmware (`firmware_version` dans `platformio.ini`, par exemple `2026.12.15`) et le tag prend un numéro final automatique : `v2026.12.15.23`, puis `.24`…
   - `FLOWIO_HA_RELEASE=<N>` impose le numéro final ;
   - `FLOWIO_HA_DRAFT=1` crée un brouillon sans publier.
5. Dans Home Assistant : HACS → mettre à jour → recharger sans cache.

La publication nécessite la commande `gh` (GitHub CLI) authentifiée. Aucune fusion vers `main` ni publication officielle sans accord. Détails : [RELEASE.md](RELEASE.md).
