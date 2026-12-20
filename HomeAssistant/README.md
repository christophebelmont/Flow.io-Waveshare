# Flow.io Home Assistant Cards

Cartes de supervision et de pilotage pour les entités Home Assistant du firmware Flow.io-Waveshare. Le brouillon de release et la publication restent des étapes distinctes.

| Carte unique — clair | Carte unique — sombre |
|---|---|
| ![Carte unique Flow.io en thème clair](docs/flowio-card.png) | ![Carte unique Flow.io en thème sombre](docs/flowio-card-dark.png) |

## Cartes

### Carte unique « Flow.io » (`custom:flowio-card`)

Une seule carte remplace toutes les autres dans le sélecteur de cartes de Home Assistant. L'éditeur permet d'y ajouter, dans l'ordre voulu, des éléments individuels (jauges, entrées, sorties, valeurs, choix, réglages), des blocs (filtration, traitement, PAC Polytropic, AquaGem, alarmes, historiques, graphique…) et des séparateurs, avec un titre et une icône par section et un nombre de colonnes réglable. Voir le guide utilisateur (`docs/GUIDE_UTILISATEUR.md`, section « La carte unique »).

Les anciennes cartes `custom:flowio-*-card` ne sont plus proposées. Utilisées seules dans un tableau de bord, elles affichent désormais un avis d'obsolescence invitant à passer à la carte unique. Les cartes Piscine, État du bassin (entête), Modes, Équipements et Sondes sont supprimées : leurs éléments se recomposent un à un dans la carte unique. Les autres cartes sont devenues des blocs (`type:` de section) ; il n'y a pas de migration automatique des anciens YAML vers `sections:`.

### PAC Polytropic et pompe AquaGem

**Exemples de configuration Lovelace :**

```yaml
type: custom:flowio-card
sections:
  - type: polytropic
    config:
      device_slot: 7
  - type: aquagem
    config:
      device_slot: 0
      eco_rpm: 1200
      normal_rpm: 1800
      boost_rpm: 2700
      speed_step: 50
```

Les deux cartes spécialisées RS485 (PAC Polytropic et pompe AquaGem) reprennent la présentation Flow.io. Elles lisent les entités Home Assistant déjà exposées par Flow.io, sans nouvelle charge réseau :

- `polytropic` : PAC Polytropic : mode de fonctionnement, circulation d'eau, consigne, températures, ventilateur 1, tension, courant et code défaut EAxx ; interrupteur marche/arrêt optionnel.
- `aquagem` : pompe AquaGem à vitesse variable, vitesses demandée et mesurée, curseur et préréglages Éco / Normal / Boost.

Voir [installation et correspondance des entités](docs/POLYTROPIC-AQUAGEM.md).

**Blocs disponibles** (sections de la carte unique, chacun avec ses propres réglages) :

- `link` : logo (vague) Flow.io et lien `http://<IP>` vers l'interface web du contrôleur, ouvert dans un nouvel onglet.
- `filtration` : plage de filtration calculée (frise, début, fin, durée prévue).
- `treatment` : informations du traitement actif, adaptées au type configuré (chlore/brome, électrolyse, oxygène actif, désactivé).
- `actuator` : tableau des actionneurs (nom, durées jour/semaine/mois/total) avec remise à zéro par ligne et globale.
- `override` : forçage d’un équipement en marche/arrêt pendant une durée choisie.
- `polytropic` / `aquagem` : PAC Polytropic et pompe AquaGem (voir ci-dessus).
- `alarms` et `alarm_detail` : synthèse des alarmes et tableau de gestion (acquittement par ligne et global).
- `status` : informations système du contrôleur (IP, mémoire, temps de fonctionnement, tension, courant).
- `history`, `state_history`, `graph` : courbes ApexCharts, frise des états booléens sur 24 h, graphique unique.

Les éléments individuels (`measure`, `sensor`, `switch`, `binary`, `value`, `select`, `number`, `logo`) et les séparateurs (`separator`) complètent ces blocs.

Les cartes reprennent le thème Home Assistant et les motifs visuels Flow.io déjà établis. Elles privilégient les composants natifs de l’instance, notamment `ha-switch`, `ha-button`, `ha-icon` et la carte native de titre ; aucun substitut de ces contrôles n’est inclus dans le bundle de production.

## Installation

Guide complet en français (installation HACS/Marketplace, trouver les cartes, dépannage, compilation et releases) : [Guide utilisateur](docs/GUIDE_UTILISATEUR.md).

Après publication d'une release vérifiée, ajouter `<propriétaire>/<dépôt>` aux dépôts personnalisés HACS, catégorie Dashboard. Le dépôt n'est pas ajouté automatiquement au catalogue HACS par défaut.

Ressource attendue : `/hacsfiles/flowio-home-assistant-cards/flowio-home-assistant-cards.js`, type module JavaScript. Ne pas charger simultanément une ancienne copie manuelle. Voir [installation HACS et manuelle](docs/HACS.md).

## Design et échelles

La carte unique accepte `design: flowio` (fond bleu Flow.io, défaut) ou `design: standard` (thème Home Assistant), au choix dans l’éditeur.

Les jauges utilisent les échelles du firmware : eau 0–40 °C, air −10–45 °C, pH 6,4–8,4, ORP 350–900 mV, pression 0–1,8 bar. Le pH et l’ORP affichent les zones du firmware : vert (pH 7,0–7,6 ; ORP 620–760 mV), orange (pH 6,8–7,0 et 7,6–7,8 ; ORP 500–620 et 760–820 mV), rouge au-delà. Ordre de priorité : valeurs saisies dans l’éditeur (Minimum / Maximum de chaque jauge : entête, carte principale, sondes), puis attributs `min`/`max` de l’entité, puis valeurs du firmware.

## Instances Flow.io

Les cartes détectent automatiquement les instances Flow.io dans le registre d’appareils et d’entités de Home Assistant : aucun préfixe à saisir. Les entités sont retrouvées par leur identité firmware (`unique_id`), pas par leur identifiant : elles peuvent être renommées. Avec une seule instance, elle est utilisée. Avec plusieurs, choisir l’appareil dans l’éditeur de la carte (champ `controller`, identifiant d’appareil Home Assistant) ; sans choix, la carte n’affiche rien plutôt que de mélanger deux instances. Les cartes n’utilisent que des services et entités Home Assistant natifs, jamais de commande MQTT directe. Les noms métier du firmware sont conservés ; aucun choix automatique d’une entité suffixée `_2`.

Les anciens champs `entities`, `features`, `show_tanks`, `treatment` et `measurements` au premier niveau de la synthèse sont rejetés. Recréer les anciennes configurations avec `display`. Pour les historiques, `measurements` reste au premier niveau.

Pour compatibilité, l’ancien champ `display.treatment` n’empêche pas le chargement d’une carte, mais n’a plus d’effet ; le mode actif vient de `select.<instance>_pl_modes_dis`.

## Filtration

![Carte Flow.io — Filtration](docs/flowio-filtration-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: filtration
    config:
      title: Filtration
```

La carte affiche la plage de filtration calculée par Flow.io depuis `sensor.<instance>_pl_flt_start` et `sensor.<instance>_pl_flt_stop` : frise sur 24 h, repère de l'heure courante, début, fin et durée prévue. C'est une fenêtre prévue, distincte des compteurs journaliers. `title` et `description` sont personnalisables. La pompe animée de l'en-tête s'affiche par défaut ; le réglage `show_pump` (case « Afficher la pompe animée » dans l'éditeur) permet de la masquer.

## Traitement

![Carte Flow.io — Traitement (Chlore / Brome)](docs/flowio-treatment-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: treatment
```

La carte lit le type de traitement depuis `select.<instance>_pl_modes_dis` et affiche uniquement les informations du traitement actif ; elle ne permet pas de le modifier. Chlore/Brome : `switch.<instance>_pl_dis_auto`, `number.<instance>_pl_dis_setpoint`, `number.<instance>_pl_dis_window`. Électrolyse : `select.<instance>_pl_swg_ctrl`, `number.<instance>_pl_swg_dly_elec`, `number.<instance>_pl_swg_min_temp`. Oxygène actif : `number.<instance>_pl_o2_vol`, `number.<instance>_pl_o2_dose`, `number.<instance>_pl_o2_split`, `sensor.<instance>_pl_o2_pending`. Une entité absente est signalée explicitement, jamais remplacée par zéro.

## Lien Flow.io

```yaml
type: custom:flowio-card
sections:
  - type: link
    config:
      controller: <instance Flow.io>
      design: flowio
```

Affiche le logo Flow.io suivi de `http://<adresse IP>` (capteur `wifi_ip` du firmware). Un clic ouvre l'interface web du contrôleur dans un nouvel onglet. Sans adresse IP valide, la carte indique « Adresse IP indisponible ».

## État du bassin

```yaml
type: custom:flowio-card
sections:
  - type: pool_status
```

Bandeau identique à l'accueil de l'interface web, sans jauges : « État normal », « Alarme - <nom> » ou « État indisponible », puis la phrase du mode de fonctionnement (Auto, Manu ou Hiver) avec la plage de filtration calculée. Les jauges s'ajoutent séparément (`type: measure`).

## Synoptique piscine

![Synoptique piscine](docs/flowio-synoptic.png)

```yaml
type: custom:flowio-card
sections:
  - type: synoptic
    show_meter: true      # compteur d'eau (désactivé par défaut)
    show_heater: false    # masquer la PAC
```

Dessin du bassin : température d'eau, cadrans pH / ORP / pression, doseurs et niveaux de cuves, pompe de filtration (hélice animée, clic = marche/arrêt), PAC, compteur d'eau, puis boutons Éclairage, Alertes, Robot et Réglages (interface web du contrôleur). Chaque accessoire s'active avec `show_ph`, `show_orp`, `show_pressure`, `show_ph_dosing`, `show_orp_dosing`, `show_filtration`, `show_heater`, `show_meter`, `show_filling` (vanne de remplissage, désactivée par défaut), `show_air`, `show_logo`, `show_lights`, `show_alerts`, `show_robot`, `show_settings`. Le compteur d’eau affiche uniquement le total, sur 9 chiffres (litres, les 3 derniers en rouge comme sur l’écran Nextion). Le total vient de l’entrée « Water Meter » (i01, `meter_input`), le débit de l’entrée « Flow Meter » (i05, `flow_input`, affiché en l/min sur l’écran de la pompe). Le total converti est à diffuser vers Home Assistant (« Diffusion des données »).

## Alarmes

![Carte Flow.io — Alarmes](docs/flowio-alarms-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: alarms
    config:
      title: Alarmes
```

Synthèse des alarmes surveillées (`binary_sensor.<instance>_alm_*_active`) : nombre total et état, puis liste des alarmes actives. `name_prefix` retire un texte devant les noms (vide = détection automatique). Aucune alarme n’est acquittée par cette carte.

## État système

![Carte Flow.io — État système](docs/flowio-status-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: status
    config:
      title: État système
      items: [wifi_ip, sys_hp_free, sys_upt_mn, fw_version, nextion_firmware_version, nextion_remote_esp32_firmware_version]
```

Informations réseau et système du contrôleur : adresse IP/MAC, signal Wi-Fi, temps de fonctionnement, mémoire libre/minimale/fragmentée, tension et courant. Le temps de fonctionnement est converti en jours, heures ou minutes.

**Versions** : `fw_version` (logiciel Flow.io, lu sur l'appareil dans Home Assistant), `nextion_firmware_version` (écran Nextion) et `nextion_remote_esp32_firmware_version` (Remote Display). Les deux versions de l'afficheur ne sont montrées que si le périphérique est présent (entité disponible).

## Forçage

![Carte Flow.io — Forçage temporaire](docs/flowio-override-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: override
    config:
      title: Forçage temporaire
      device: Filtration
      durations: [5, 15, 30, 60]
```

Force l’équipement choisi en marche ou à l’arrêt pendant une durée sélectionnée (5, 15, 30, 60 min), puis termine le forçage. L’équipement se choisit dans la liste publiée par Flow.io (`select.<instance>_pdm_ovr_target`) ; les durées sont modifiables. Les commandes demandent confirmation et Flow.io reste responsable des sécurités.

## Graphique

| Courbe (Temperature) | Courbe (ORP) |
|---|---|
| ![Graphique Flow.io — Température](docs/flowio-graph-card.png) | ![Graphique Flow.io — ORP](docs/flowio-graph-card-orp.png) |

```yaml
type: custom:flowio-card
sections:
  - type: graph
    config:
      title: Température de l’eau
      entities: [sensor.unit_a_io_wat_tmp]
      hours_to_show: 12
      chart_type: line
      colors:
        sensor.unit_a_io_wat_tmp: '#0288d1'
      shades:
        switch.unit_a_io_flt_pmp: ''
```

Un seul graphique ApexCharts, en courbe (`line`) ou en barres (`bar`). `entities` liste les séries (l’éditeur propose toutes les entités du préfixe) ; `name_prefix` retire un texte devant les noms (vide = détection automatique) ; chaque série peut recevoir une couleur via `colors` (choix par pastilles dans l’éditeur, ou code CSS). La couleur n’est portée que par le graphique : en-tête et pied restent au thème. Des boutons de période (6 h, 12 h, 24 h, 7 j) ajustent l’intervalle ; `hours_to_show` fixe la période par défaut (12 h, 1–168). `shades` liste des entités on/off (pdN) : leurs périodes allumées sont ombrées dans le graphique, avec une couleur pastel réglable dans l’éditeur (vide = palette par défaut). Avec une seule entité, l’en-tête affiche son nom, son unité et la valeur actuelle, et le pied le minimum, la moyenne des échantillons et le maximum ; `show_stats: false` masque ce bandeau Min · Moy · Max. Le titre (`title`) remplace ce nom : seul un titre vide reprend le nom de l’entité quand une seule série est affichée (aucun titre sinon), un titre saisi est affiché tel quel. Les données proviennent du Recorder ; aucune valeur indisponible n’est remplacée par zéro. Les valeurs sont consolidées selon la période (moyenne par intervalle) via les statistiques du Recorder : 5 min sur 6 h, 10 min sur 12 h, 15 min sur 24 h et 1 h sur 7 j, pour alléger le chargement ; les entités sans statistiques retombent sur l’historique brut, regroupé de la même façon.

## Historiques

```yaml
type: custom:flowio-card
sections:
  - type: history
    config:
      hours_to_show: 24
      measurements: [water_temperature, ph, orp, pressure]
      calculated_values: [v00, v01]
```

Le Recorder doit fournir les historiques des entités choisies. Les valeurs calculées peuvent aussi être affichées dans la carte piscine avec `display.calculated_values`. La carte ne remplace pas la configuration du Recorder.

## Historique des états

```yaml
type: custom:flowio-card
sections:
  - type: state_history
    config:
      title: Historique
      name_prefix: Flow.io Waveshare
      entities:
        - switch.unit_a_io_flt_pmp
        - switch.unit_a_io_lights
        - binary_sensor.unit_a_alm_any_active
```

Une frise par entité couvre les 24 heures de la journée en cours : la piste reste grise quand l'état est inactif et prend la couleur d'activation quand il est actif (`on` ou `true`), l'icône s'allume avec l'état et un badge en haut de la frise marque l'heure courante, avec la durée d'activation du jour à droite. Les entités se choisissent dans la liste des interrupteurs et capteurs binaires du préfixe (`switch.*` et `binary_sensor.*`) ; `name_prefix` retire un texte devant les noms (vide = détection automatique) et l'ordre d'affichage se règle par glisser-déposer dans l'éditeur. Chaque entité peut être personnalisée via `items[<entité>]` : `name` (nom affiché, remplace le préfixe retiré) et `color` (couleur d'activation, choisie par pastilles dans l'éditeur ou code CSS ; vide = couleur d'activation par défaut). Les données viennent du Recorder ; une entité absente n'est pas transformée en zéro.

## Équipements du bassin

![Carte Flow.io — Équipements du bassin](docs/flowio-actuator-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: actuator
    config:
      title: Équipements du bassin
      subtitle: Contrôle et suivi de consommation
      entities:
        - switch.unit_a_io_flt_pmp
        - switch.unit_a_io_ph_pmp
        - switch.unit_a_io_chl_pmp
        - switch.unit_a_io_robot
        - switch.unit_a_io_fill_pmp
        - switch.unit_a_io_chl_gen
      resets:
        switch.unit_a_io_robot: button.unit_a_pd_reset_upt_robot
```

Tableau des actionneurs sans interrupteur : nom, icône et durées de fonctionnement **jour / semaine / mois / total**, lues dans les attributs de chaque entité de commutation (`uptime_day_s`, `uptime_week_s`, `uptime_month_s`, `uptime_total_s` — en secondes — par défaut, modifiables via `runtime_keys`). L'icône prend la couleur d'activation quand l'actionneur est en marche (`on`), sinon elle reste neutre. Les durées nulles sont grisées. Un bouton ↺ en fin de ligne remet à zéro les compteurs de l'actionneur (`button.<instance>_pd_reset_upt_*`), et « Tout remettre à zéro » cible `button.<instance>_pd_reset_upt_all`. Le mapping rôle → remise à zéro couvre filtration, pompe pH, désinfection, électrolyseur et remplissage ; les autres actionneurs se règlent via `resets[<entité>]`. Les commandes demandent confirmation. L'éditeur permet de choisir le titre, le sous-titre, le préfixe, le texte à retirer devant les noms et la liste des actionneurs, et l'ordre se règle par glisser-déposer.

## Gestion des alarmes

![Carte Flow.io — Gestion des alarmes](docs/flowio-alarm-detail-card.png)

```yaml
type: custom:flowio-card
sections:
  - type: alarm_detail
    config:
      title: Gestion des alarmes
      alarms:
        - binary_sensor.unit_a_alm_1_active
        - binary_sensor.unit_a_alm_2_active
        - binary_sensor.unit_a_alm_3_active
```

Tableau des alarmes : nom, **condition** (`Active` en rouge ; `Inactive` en orange si l'alarme est active/latchée ; `Inactive` en vert sinon, d'après `attributes.condition` et l'état du `binary_sensor`) et **action**. L'icône de la ligne passe en rouge quand l'alarme est active. Les alarmes latchées (`latch_enabled`) proposent un bouton d'acquittement (icône ↻, `button.<instance>_alm_<id>_reset`, activé si `resettable`) ; les autres laissent la colonne vide. Un en-tête récapitule « N alarmes · M à acquitter » et un bouton **« Acquitter les disponibles »** traite toutes les alarmes acquittables. Les commandes demandent confirmation. Les alarmes se choisissent dans la liste `binary_sensor.<instance>_alm_*_active` (éditeur), avec `name_prefix` pour retirer un texte devant les noms et classement par glisser-déposer.

## Commandes et limites

- Consulter une valeur ouvre les informations de l'entité ; changer un contrôle peut commander la piscine.
- Les commandes (sorties, mode et consigne de la PAC, vitesse de la pompe AquaGem) sont envoyées sans confirmation ni verrou, et la carte lit l'état réel dans Home Assistant : pas d'affichage optimiste. Un appel de service accepté ne confirme pas physiquement la marche d'un appareil.
- Le forçage temporaire (bloc `override`) et la remise à zéro des compteurs gardent leur confirmation.
- Les protections, interlocks et règles de dosage restent dans Flow.io. La carte ne garantit pas la qualité de l'eau.
- Les zones de qualité des jauges suivent les zones du firmware (pH, ORP) et le cadran Nextion (pression 0–2,5 bar). Une valeur absente n'est jamais transformée en zéro.
- Les métriques de la PAC et de la pompe AquaGem n'apparaissent que si leur diffusion vers Home Assistant est activée dans Flow.io (page « Diffusion des données »).
- Les composants internes de Home Assistant peuvent évoluer : valider le rendu sur la version réellement utilisée. Aucune version minimale HA n'est annoncée sans vérification.

## Développement et release

Node.js 24 et ubuntu-24.04 sont conservés.

```sh
nvm install
nvm use
npm ci
npm test
npm run build
npx playwright install chromium
npm run test:e2e
```

Le lockfile est versionné et utilisé par la CI et les releases avec `npm ci`. Pour toute modification volontaire des dépendances, mettre à jour le lockfile via le workflow manuel de préparation, puis revoir et fusionner sa PR. Les tests unitaires incluent `tests/` et `src/`.

La démo (`demo/cards.html`) utilise des données fictives et un substitut de `ha-switch` limité à `demo/`. Elle ne valide ni le véritable frontend HA ni le matériel. Les tests ne commandent aucun équipement réel.

Voir [procédure de release](docs/RELEASE.md). Le workflow stable crée uniquement un brouillon après validation ; la publication reste une action manuelle distincte.

## Licence

Le code du projet est distribué sous [licence MIT](LICENSE). Les dépendances conservent leurs propres licences. La préparation de release copie leurs mentions depuis les paquets effectivement inclus dans le build et les joint au bundle.
