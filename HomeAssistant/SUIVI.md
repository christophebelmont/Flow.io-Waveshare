# SUIVI — Portage des cartes Home Assistant Flow.io

Fichier de reprise : à relire en entier au début de chaque session, à mettre à jour à chaque lot.

## Contexte
- Dépôt : Flow.io-Waveshare, dossier `HomeAssistant/`.
- Branche de travail : `feature/ha-cards-restart` (créée depuis `dev`, jamais depuis `main`).
- Ancienne branche `feature/home-assistant-cards` (dernier commit `8e3090c1`) : conservée intacte, **référence d'idées uniquement** (RegistryController, `registry-resolution.ts`, `ha-registry.ts`, fixtures). Ne pas la supprimer, ne pas la fusionner.
- Source des cartes à porter : dépôt `flowio-home-assistant-cards` (branche `main` v0.3.5, commit `c588587`) **+** branche `feature/polytropic-aquagem-cards` (fusionnée en local dans la copie source).

## Consignes (données par l'utilisateur, 2026-12-16)
1. Porter **toutes** les cartes (16 + Polytropic + AquaGem), en **gardant le design visuel d'origine**.
2. **Aucune référence à `fio`** : ni préfixe `entity_prefix`, ni valeur par défaut `fio`, ni dans la doc/exemples/tests.
3. **Détection automatique** des instances Flow.io dans Home Assistant (registre d'appareils/entités). Plusieurs instances possibles (`flowio`, `flowiolab`) : jamais mélangées, pas de repli silencieux ; ambigu ou absent = vide.
4. **Aucun appel MQTT direct** (pas de `mqtt.publish`, pas de `mqtt/subscribe`, pas de `mqtt_topic`) : uniquement des services/entités Home Assistant natifs.
5. Compilation, tests et audit **uniquement via PlatformIO** : `pio run -e homeassistant [-t check|test|e2e|audit|package|release]` (`e2e` = Playwright dans Docker, compte rendu `playwright.txt`).
6. Distribution dans HA via **HACS depuis GitHub** (préféré) ou fichier local. **Ne pas écrire en dur `stephdust`** (ni aucun propriétaire de dépôt) dans le code, les scripts ou la doc : l'URL du dépôt se déduit ou se configure.
7. Économiser temps et jetons : changements étroits et centralisés, pas de refonte, pas de fonctionnalités nouvelles non demandées.
8. Rester hors de `main`, `dev` et du firmware ; pas de fusion ni de release sans accord ; ne jamais committer `playwright.local.config.ts`, `node_modules`, `dist`, `test-results`.
9. Réponses en français.
10. Les noms d'instance (`flowio`, `flowiolab`…) ne sont que des exemples : jamais en dur dans le code ni les tests (tests : `unit_a`, `unit_b`).
11. **Tests Playwright (e2e) toujours dans Docker** (image officielle `mcr.microsoft.com/playwright`, navigateurs inclus) : `pio run -e homeassistant -t e2e` (script `scripts/e2e_docker.py`), compte rendu dans `playwright.txt` (non versionné). Ne pas lancer Playwright directement sur l'hôte (système non pris en charge, ex. Debian 11).
12. **Compilation et tests possibles sous Windows, Linux et macOS** (`pio run -e homeassistant -t …` identique partout) : pas de commande propre à un système (chemins, `rm`, `sh`, `/` en dur) dans `scripts/` ni `package.json` ; Playwright via Docker (`-t e2e`) reste le même sur les trois.

## Décisions techniques
- Résolution par le registre HA, **par `unique_id`** (contrat firmware `deviceId_objectId[_nom]`, suffixe délimité par `_`), jamais par la forme de l'`entity_id` (renommable, nommé par HA). Module `src/instance-registry.ts` : `entityFor(instance, domaine, suffixe)` ('' si absente/désactivée/ambiguë ; `io_ph` ≠ `io_ph_pmp` par priorité à la fin d'identité), `instanceEntries` pour les listes (alarmes, historiques, éditeurs). Instance détectée = id d'appareil (`src/instance.ts`, ≥3 rôles firmware). Instance non enregistrée (tests/démo) : construction `domaine.préfixe_suffixe`.
- Configuration utilisateur : clé `device` (id d'appareil du registre, sélecteur `device` HA). Absente + une seule instance détectée = utilisée ; plusieurs instances = choix obligatoire (message explicite).
- Détection d'une instance Flow.io : appareil avec au moins 3 signatures de rôle firmware parmi les entités.
- Alarmes (ex-MQTT) : à remplacer par l'entité native d'évaluation des alarmes (interrupteur HA) ; à confirmer côté firmware.
- HACS : comme l'ancienne branche — `hacs.json` à la racine du dépôt firmware (`filename: flowio-home-assistant-cards.js`), CI racine `.github/workflows/home-assistant-cards.yml`, bundle publié en release GitHub (dépôt déduit de `github.repository`, aucun propriétaire en dur). Les workflows release/prerelease/lock de `HomeAssistant/.github/` sont inertes dans un sous-dossier : à déplacer à la racine (lot 6).
- Version : celle du firmware (`platformio.ini` `firmware_version`, 2026.12.15) ; `package.json` et lockfile alignés.
- Alarmes : interrupteur natif firmware `alm_enabled` (`AlarmModule.cpp`, repris de l'ancienne branche, autorisé par l'utilisateur) ; la carte le retrouve par le registre (suffixe `alm_enabled`).

## Points ouverts
- Documenter `alm_enabled` dans `docs/modules/HAModule.md` et le test `scripts/tests/test_ha_*.py` si besoin.
- Tests Playwright/Windows/Linux et test réel HA : exécutés par l'utilisateur (commandes fournies par Claude).

## Lots
| Lot | Contenu | État |
|---|---|---|
| 0 | Base : sources du dépôt de cartes + Polytropic/AquaGem copiées dans `HomeAssistant/`, scripts PlatformIO, env `homeassistant`, `hacs.json` racine, CI racine, `alm_enabled` firmware, version firmware | fait (non validé) |
| 1 | Découverte par le registre HA + résolution par unique_id (`instance.ts`, `instance-registry.ts`, `InstanceController` dans chaque carte) | fait, 144 tests OK ; à valider en HA réel (beta.17 : détection par entity_id insuffisante, corrigée) |
| 2 | Éditeurs : sélecteur d'appareil `controller`, suppression `entity_prefix`/`fio`/`mqtt_topic`, noms d'instance en dur retirés (tests : `unit_a`/`unit_b`) | fait |
| 3 | Suppression `maintenance-mqtt.ts`, alarmes via `switch.<instance>_alm_enabled` | fait |
| 4 | Cartes Polytropic/AquaGem sur le même mécanisme (`powerEntity`/`setpointEntity` calculés au rendu) | fait |
| 5 | Tests unitaires, build, `pio run -e homeassistant`, e2e Playwright | unitaires + bundle OK en local (Node 22) ; pio/e2e à lancer par l'utilisateur |
| 6 | Doc/exemples sans propriétaire ni `fio` | doc fait ; test réel HA (2 instances) à faire |

## Journal
- 2026-12-16 : redémarrage depuis `dev`, lot 0 en place.
- 2026-12-17 : beta.17 installée : liste d'instances vide dans HA (détection par forme d'entity_id). Remplacée par la résolution par unique_id (comme l'ancienne branche). Éditeurs : liste des instances + pré-sélection de la première. Version de test publiée directement, tag `v<version>.<N>` avec N incrémenté automatiquement (`pio run -e homeassistant -t release` ; `FLOWIO_HA_RELEASE=N` force, `FLOWIO_HA_DRAFT=1` brouillon). Correctif build RemoteDisplay sur dev et cette branche.
- 2026-12-16 : lots 1 à 4 et doc faits ; consigne ajoutée : aucun nom d'instance (`flowio`, `flowiolab`…) en dur, ce ne sont que des exemples.
- 2026-12-17 : détection validée en HA réel (v2026.12.15.20). Ajouts : `design` sur toutes les cartes (`design.ts` : `withDesign`, `designClass`, feuille de style commune appliquée par `InstanceController`), échelles et zones pH/ORP du firmware (`gauge-model.ts` : `FIRMWARE_SCALES`/`FIRMWARE_BANDS`), YAML sans `instance`, message d'instance manquante, `alm_enabled` documenté (`HAModule.md`) et ajouté au test natif `test_ha_alarm_discovery.py` (à lancer sous pio). Reste : valeurs fausses carte par carte, non-admins (registre HA), Playwright à relancer.
- 2026-12-17 : « Vitesse réelle » AquaGem vide = mesure non diffusée : activer « Valeur relue » dans « Diffusion des données » du firmware (les nouvelles mesures d'équipements sont désactivées par défaut pour HA). Les cartes Polytropic/AquaGem affichent « Non diffusée vers HA » quand l'entité est absente. Bornes de jauges réglables (entête), pression 0–1,8.
- 2026-12-17 : `entity_prefix` refusé explicitement (message), icônes des listes d'états déduites de l'unique_id. Non-admins : HA n'a aucun stockage partagé lisible par tous (seulement `frontend/get_user_data` par utilisateur) → seule une copie des entités dans chaque carte serait possible ; non fait. Playwright : lancé par l'utilisateur, échecs à analyser.
- 2026-12-17 : cible `beta` supprimée ; `-t release` publie directement `v<version>.<N>` (N auto).
- 2026-12-17 (passe « go ») : éditeurs résolvent l'instance (listes filtrées, jamais toutes les entités HA ; alarmes dédupliquées) ; entête en arcs 270° avec min/max par défaut affichés ; design `flowio` par défaut ; carte Sonde supprimée ; pompe et PAC animées (`flowio-machine.ts`, images `machine-art.ts` découpées dans l'illustration du skin Anim, rotation partagée) ; demo/tests sans `fio` (`unit_a`/`unit_b`). À valider : Playwright, rendu réel HA.
- 2026-12-17 : e2e Playwright : les 134 tests échouaient tous (`browserType.launch: Executable doesn't exist`) car l'image Docker utilisée est en Debian 11, non prise en charge par Playwright 1.64.1 (`playwright install --with-deps chromium` refuse). Ce n'est pas une erreur de code. Solution ajoutée : `pio run -e homeassistant -t e2e` (script `scripts/e2e_docker.py`) lance les e2e dans l'image officielle `mcr.microsoft.com/playwright:v<version du lock>-noble` et écrit `HomeAssistant/playwright.txt`. Ne jamais commiter `playwright.txt`.
- 2026-12-17 : e2e corrigés (23 échecs réels) : instances unit_a/unit_b, design standard via `?design=standard` (cards.html) et `design:'standard'` (démo), échelles firmware (pH 6,4–8,4 ; ORP 350–900 ; pression 0–2,5), `maintenance.spec` supprimé (mqtt_topic retiré), captures README régénérées. Reste connu : en local (Chromium 1243) `card.spec` « actions firmware » lit `flow-start` au lieu de `flex-start` (propre à ce Chromium, passait chez l'utilisateur) ; démo pool-card : télémétrie « Entité absente » et pression 12,3 psi « Hors échelle » visibles sur la capture README.
- 2026-12-17 : e2e dans Docker : 125 passent ; seules les 4 captures README diffèrent (rendu propre à l'image). Les régénérer dans Docker : `FLOWIO_HA_UPDATE_SNAPSHOTS=1 pio run -e homeassistant -t e2e` puis commiter `docs/*.png`.
