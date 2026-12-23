# PoolLogicModule (`moduleId: poollogic`)

Le [guide Auto / Manu / Hiver](../integration/poollogic-operating-modes.md) présente
les modes, la correction pH, les commandes et la migration.

## Rôle

`PoolLogicModule` est l'orchestrateur métier principal de la piscine.
Il:
- calcule et maintient la fenêtre quotidienne de filtration à partir de la température d'eau
- pilote les équipements via `PoolDeviceService` (filtration, pompe pH, pompe ORP/chlore liquide, robot, électrolyse, remplissage)
- applique les règles automatiques (modes, seuils, délais, sécurités)
- exécute la régulation pH/ORP en **PID temporel** (duty-cycle dans une fenêtre fixe)
- pilote l'oxygène actif liquide par volume calculé, sans sonde ORP, lorsque `disinfection_type=2`
- pilote un protocole de **chauffage assisté** (`heat_assist`) quand la température d'eau dépend de la filtration
- expose des snapshots runtime MQTT (`rt/poollogic/ph`, `rt/poollogic/orp`, `rt/poollogic/heat_assist`, `rt/poollogic/disinfection`)
- enregistre des commandes métier et des entités Home Assistant
- surveille la pression via `AlarmService`

Type: module actif.

Le popup « Gérer les équipements » commande les slots via
`poollogic.device.write` (`slot`, `value`). Cette commande route vers les
commandes métier existantes selon les rôles configurés dans `poollogic/devices`,
indépendamment de leur visibilité sur le tableau de bord. Les commandes directes
des rôles PoolLogic nécessitent Manu ; Auto et Hiver utilisent les forçages
temporaires des équipements compatibles.
Les équipements sans rôle PoolLogic utilisent la commande `pooldevice.write`.
Les switches d'équipement Home Assistant Waveshare utilisent le même point
d'entrée, avec le slot de leur état runtime, pour partager ce comportement.

Les affectations de `poollogic/devices` acceptent `pd0` à `pd15`. Après chargement
et validation de la configuration, `PoolConfigurationService::getDeviceAssignments`
expose les slots effectifs à la découverte HA. Les noms et identifiants des entités
métier restent stables ; leurs topics et commandes ciblent les appareils choisis.
Les annonces sont figées jusqu'au prochain démarrage : après une modification
d'affectation, redémarrer avant d'utiliser les anciennes commandes HA. L'éclairage
reste associé à `pd6`, car il n'a pas d'affectation configurable dans PoolLogic.

| Équipement (rôle configuré) | Commande manuelle résolue |
| --- | --- |
| Filtration | `poollogic.filtration.write` |
| Pompe pH | `poollogic.ph_pump.write` |
| Pompe chlore / ORP | `poollogic.dis_pump.write` |
| Robot | `poollogic.robot.write` |
| Chauffage | `poollogic.heater.write` |
| Électrolyseur | `poollogic.chlorine_generator.write` |
| Éclairage (`pd6`) | `poollogic.lights.write` |
| Remplissage et slots sans rôle PoolLogic | `pooldevice.write` |

Les commandes directes conservent le mode et les types de produits configurés.
Le contrôle d'autorisation est commun dans PoolDevice, via le service typé
PoolConfiguration. Les commandes de consigne restent disponibles dans les trois
modes. L'éclairage et les slots sans rôle PoolLogic conservent leur contrôle direct.

## Filtration en Manu et calendrier du robot

En Manu, les changements de plage et le recalcul quotidien n’imposent aucune
commande à la filtration. Les alarmes de pression, les dépendances, les limites
journalières et les arrêts de sécurité restent prioritaires.

Dans **ConfigStore → PoolLogic → Robot**, cocher les jours de nettoyage
(`robot_day_1` pour lundi à `robot_day_7` pour dimanche). À la première installation
et lors de la mise à jour, les sept cases sont décochées. Le délai
`robot_delay_min` et la durée `robot_dur_min` conservent leurs valeurs.

En Auto, un jour coché autorise un cycle après le délai de filtration effective.
L’heure locale doit être synchronisée. Un délai de zéro et une durée de 240 minutes
autorisent un départ immédiat pour quatre heures au maximum. La perte de filtration,
un jour non sélectionné ou une horloge indisponible coupe la demande automatique.
Le marqueur de fin de cycle est réinitialisé chaque jour. Les jours ne limitent
ni la commande manuelle ni le forçage temporaire, qui conservent leurs sécurités.

## Forçage temporaire persistant

Tous les PoolDevices ON/OFF compatibles disposent de commandes `pooldevice.override`
et `pooldevice.release`. PoolDevice possède les temporisateurs ; PoolLogic fournit
les contraintes de sécurité et conserve les anciennes commandes par rôle comme
adaptateurs. Le forçage conserve les modes automatiques, expire automatiquement
et reprend après reboot pour la durée restante. Le MQTT Discovery expose un
panneau commun de sept entités et les états individuels dans les attributs. Voir [le fonctionnement, les protections et le contrat MQTT](TimedActuatorOverrides.md).

## Dépendances

- `loghub`
- `eventbus`
- `time` (`TimeSchedulerService`)
- `io` (`IOServiceV2`)
- `pooldev` (`PoolDeviceService`)
- `ha` (`HAService`)
- `cmd` (`CommandService`)
- `alarms` (`AlarmService`)

## Affinité / cadence

- core: `1`
- task: `poollogic`
- loop: `200 ms` (`vTaskDelay(pdMS_TO_TICKS(200))`)

## Interfaces exposées

Services Core exposés:
- aucun service public direct

Interfaces runtime exposées:
- `IRuntimeSnapshotProvider`
  - `rt/poollogic/ph`
  - `rt/poollogic/orp`
  - `rt/poollogic/heat_assist`
  - `rt/poollogic/disinfection`

Ces snapshots sont routés vers MQTT via `MQTTModule::RuntimeProducer` (providers enregistrés dans le bootstrap Waveshare), pas publiés directement par `PoolLogicModule`.

## Guide utilisateur: protocole chauffage assisté (`heat_assist`)

### Pourquoi ce protocole existe

Sur certaines installations, la température d'eau n'est fiable que si la pompe de filtration a tourné un peu.
Le protocole `heat_assist` résout ce point: il fait d'abord un cycle court de filtration pour mesurer, puis décide si le chauffage doit réellement démarrer.

### Conditions d'activation

- `operating_mode=1` (Auto)
- `heater_auto_mode` activé
- pas d'alarme pression PSI bloquante

Si une de ces conditions n'est pas remplie, `heat_assist` reste inactif.

### Fonctionnement pas à pas

1. Si la pompe est déjà en marche, le chauffage suit une hystérésis classique autour de la consigne.
2. Si la pompe est arrêtée en mode auto, le système lance une **filtration de sondage de 5 minutes**.
3. Cette phase est répétée selon un intervalle adaptatif de **20 à 60 minutes entre deux mesures validées**.
4. À la fin des 5 minutes, la température est lue.
5. Si l'eau est sous le seuil bas d'hystérésis, la pompe reste ON et le chauffage passe ON jusqu'au seuil haut d'hystérésis.
6. Quand le seuil haut est atteint, le chauffage s'arrête. Hors fenêtre journalière, la pompe s'arrête aussi et le cycle de sondage reprend à la cadence calculée; pendant la fenêtre, la filtration continue normalement.

Sur Waveshare ESP32-S3, la fin de la filtration journalière est traitée comme une transition continue:

- si la dernière température validée demande du chauffage, la pompe reste en marche et Heat Assist active directement la chauffe
- si aucun chauffage n'est nécessaire, la pompe s'arrête et le prochain sondage est calculé depuis cette dernière mesure
- si la température finale est indisponible, la pompe s'arrête et l'intervalle de secours est armé, sans redémarrage immédiat
- si la consigne de chauffage est atteinte pendant la fenêtre journalière, seul le chauffage s'arrête; la filtration continue jusqu'à la fin de sa fenêtre

### Cadence adaptative Waveshare ESP32-S3

Le calcul utilise uniquement la dernière température d'eau validée après au moins 5 minutes de circulation. La température de la canalisation lorsque la pompe est arrêtée n'est donc jamais utilisée comme température du bassin.

L'écart thermique est calculé ainsi:

`écart = max(0, température d'eau validée - température extérieure)`

- écart inférieur ou égal à 10 °C: mesure toutes les 60 minutes
- écart supérieur ou égal à 20 °C: mesure toutes les 20 minutes
- entre 10 et 20 °C: interpolation linéaire, à raison de 4 minutes de moins par degré supplémentaire

La pompe démarre 5 minutes avant l'échéance. Ainsi, un intervalle calculé de 20 minutes produit 15 minutes d'arrêt puis 5 minutes de circulation avant la nouvelle mesure. Si la température extérieure n'est pas disponible ou n'est plus fraîche, l'intervalle de secours est de 30 minutes.

### Exemples concrets

1. Eau froide le matin (pompe arrêtée): 08:00 sondage 5 min, 08:05 eau sous seuil bas donc chauffage ON + pompe ON, puis 10:10 seuil haut atteint donc chauffage OFF + pompe OFF. Sur Waveshare, le prochain sondage est alors planifié selon l'écart entre cette dernière température d'eau validée et la température extérieure.

2. Eau proche de la consigne (pompe arrêtée): sondage 5 min, mesure au-dessus du seuil bas, pas de chauffe, retour en attente jusqu'au prochain sondage.

3. Passage en manuel: en Manu ou Hiver, `heat_assist` n'orchestre plus la chauffe automatique et la raison affichée passe à `MANUAL_MODE` ou `WINTER_MODE`.

### Lecture des motifs (`reason`) pour comprendre le comportement

- `DISABLED`: mode auto chauffage désactivé.
- `MANUAL_MODE`: mode Manu.
- `WINTER_MODE`: mode Hiver.
- `PSI_BLOCKED`: chauffage bloqué par la sécurité pression.
- `SETPOINT_INVALID`: consigne chauffage invalide.
- `TEMP_UNAVAILABLE`: température indisponible au moment de la décision.
- `PROBE_WAIT_30M`: attente avant le prochain sondage (profil historique, cadence normale).
- `PROBE_WAIT_20M`: attente avant le prochain sondage (profil historique, après cycle de chauffe).
- `PROBE_WAIT_ADAPTIVE`: attente adaptative du profil Waveshare ESP32-S3.
- `PROBE_RUNNING`: cycle de sondage 5 min en cours.
- `HEATING`: chauffe active (pompe + chauffage).
- `IDLE_PUMP_ON`: pompe en marche mais pas de demande de chauffe.
- `SETPOINT_REACHED`: seuil haut atteint, arrêt chauffe/pompe effectué.

## Guide utilisateur: désinfection par oxygène actif liquide (`O2`)

### Principe

Le mode oxygène actif liquide est conçu pour les traitements qui ne peuvent pas être pilotés par la sonde ORP.
Avec ce type de produit, la mesure ORP peut être fortement perturbée ou inhibée: flow.io ne cherche donc pas à atteindre une consigne ORP et ne lance pas de PID chlore/brome.

À la place, flow.io injecte un **volume calculé** d'oxygène actif à des jours et heures définis. Le volume dépend du bassin, du dosage produit choisi, de la température et d'un facteur manuel de charge.

### Ce qui change par rapport au chlore/brome

En mode `Chlore/Brome`, la pompe de désinfection est pilotée par le PID ORP: si l'ORP est sous la consigne, flow.io injecte par fenêtres temporisées.

En mode `Oxygène actif`, la même sortie de pompe de désinfection est pilotée autrement:
- la sonde ORP n'est pas utilisée pour décider l'injection
- les paramètres PID de désinfection liquide ne déclenchent pas la pompe
- la pompe injecte le volume O2 restant à doser (`pending_ml`)
- la filtration est demandée automatiquement quand une dose O2 est en attente

La régulation pH reste indépendante: le pH peut continuer à être régulé automatiquement en Auto avec `correction_type=1` ou `2`.

### Conditions pour que le protocole O2 fonctionne

Les conditions principales sont:

- `operating_mode=1` (Auto)
- `disinfection_type=2` (`Oxygène actif`)
- heure système synchronisée
- pas de défaut pression PSI bloquant
- niveau de bidon désinfection OK (`chl_lvl_io_id`, réutilisé pour le bidon O2)
- débit de la pompe de désinfection configuré dans PoolDevice (`flow_l_h`)
- filtration en marche depuis au moins `min_filter_run_min`
- pompe de désinfection non bloquée par PoolDevice

PoolDevice conserve ses protections habituelles: appareil désactivé, interlock, erreur I/O et `max_uptime_day_s`. Si PoolDevice bloque la pompe, flow.io ne force pas l'injection et affiche un blocage O2.

### Calcul de la dose

La dose hebdomadaire calculée est:

`dose_hebdo_ml = pool_volume_m3 / 10 * dose_ml_10m3_week * load_factor * facteur_temperature`

Exemple:
- bassin: `50 m3`
- dose produit: `500 ml / 10 m3 / semaine`
- facteur charge: `1.0`
- compensation température: `1.0`

Dose hebdomadaire calculée:

`50 / 10 * 500 * 1.0 * 1.0 = 2500 ml / semaine`

Si `split_count=2`, flow.io prépare deux doses de `1250 ml`: une le lundi et une le jeudi.

### Compensation température

Si `temp_comp=true`, flow.io ajuste la dose selon la température de l'eau:

- entre 18 °C et 24 °C: facteur `1.0`
- sous 18 °C: réduction progressive de 2% par °C, limitée à `0.75`
- au-dessus de 24 °C: augmentation progressive de 3% par °C, limitée à `1.50`

Si la température d'eau est indisponible, flow.io utilise un facteur `1.0`. Le dosage reste donc possible, mais sans adaptation automatique à la température.

### Fractionnement dans la semaine

`split_count` indique combien d'injections sont prévues sur une semaine:

- `1`: lundi uniquement
- `2`: lundi et jeudi
- `3`: lundi, mercredi et vendredi

Le fractionnement réduit les gros volumes injectés en une seule fois et répartit mieux le traitement dans la semaine. Pour un bassin très sollicité, `2` ou `3` est généralement plus confortable qu'une dose unique.

### Heure de dosage

`main_hour` indique l'heure à partir de laquelle flow.io peut créer la dose du jour.
Par exemple, avec `main_hour=20`, une dose prévue le lundi ne sera créée qu'à partir de 20h00.

Si flow.io redémarre après l'heure prévue, il peut reprendre le protocole:
- si la dose du jour n'a pas encore été faite, elle peut être créée
- si un volume était déjà en attente (`pending_ml`), il reprend ce volume
- si la dose a été terminée, `last_dose_day` empêche une deuxième injection le même jour

### Filtration avant injection

L'oxygène actif doit être injecté avec une eau en circulation.
Quand une dose O2 est en attente, flow.io demande donc la filtration, puis attend que la filtration soit réellement active depuis `min_filter_run_min` minutes.

Ce délai permet:
- d'éviter une injection dans une canalisation immobile
- de laisser la température et la circulation se stabiliser
- de limiter les injections juste au démarrage de la pompe

### Injection au volume

flow.io calcule le volume injecté à partir du débit configuré dans PoolDevice:

`volume_injecte_ml = flow_l_h / 3600 * temps_ms`

Le paramètre important est donc `flow_l_h` du slot PoolDevice utilisé par la pompe de désinfection. Ce débit doit correspondre au débit réel de la pompe péristaltique. Une erreur de débit entraîne directement une erreur de volume injecté.

Exemple avec une pompe à `1.5 L/h`:
- débit = `1500 ml/h`
- soit environ `25 ml/min`
- une dose de `500 ml` demande environ `20 min` de pompe

### Paramètres à régler

Dans `poollogic/modes`:

- `disinfection_type`: choisir `Oxygène actif`
- `operating_mode` : doit être Auto (`1`) pour piloter le protocole

Dans `poollogic/o2`:

- `pool_volume_m3`: volume du bassin en m3
- `dose_ml_10m3_week`: dose hebdomadaire du produit pour 10 m3
- `main_hour`: heure principale de dosage
- `split_count`: nombre d'injections par semaine
- `temp_comp`: active l'ajustement par température
- `load_factor`: multiplicateur manuel de charge
- `min_filter_run_min`: durée minimale de filtration avant injection
- `protocol_state`, `last_dose_day`, `weekly_done_ml`, `pending_ml`: curseurs internes persistants

Dans PoolDevice, sur le slot de la pompe de désinfection:

- `flow_l_h`: débit réel de la pompe
- `tank_cap_ml` et `tank_init_ml`: suivi du volume restant dans le bidon, si utilisé
- `max_uptime_day_s`: limite journalière de sécurité de la pompe
- `enabled`: autorise ou non le pilotage de la pompe
- `depends_on_mask`: interlock matériel, généralement filtration

### Facteur de charge (`load_factor`)

`load_factor` permet d'ajuster manuellement le dosage sans changer la dose produit de référence.

Exemples:
- `1.0`: dose nominale
- `1.2`: +20% pour forte fréquentation, eau chaude ou épisode difficile
- `0.8`: -20% pour bassin peu utilisé ou eau froide

Ce réglage ne remplace pas les recommandations du produit utilisé. Il sert à adapter la stratégie flow.io au contexte réel du bassin.

### Etats et diagnostics

Le snapshot `rt/poollogic/disinfection` expose l'état O2:

- `o2.state_s=idle`: aucune dose à faire
- `o2.state_s=pending`: dose en attente, filtration ou conditions pas encore prêtes
- `o2.state_s=dosing`: injection en cours
- `o2.state_s=blocked`: protocole bloqué

Les raisons de blocage les plus utiles sont:

- `inactive`: mode O2 non actif ou mode auto désactivé
- `time_unsynced`: heure non synchronisée
- `psi`: défaut pression
- `tank_low`: bidon désinfection bas
- `flow_invalid`: débit pompe non configuré ou invalide
- `filtration_wait`: filtration pas encore prête
- `pump_service`: service PoolDevice indisponible
- `pump_blocked`: pompe bloquée par PoolDevice (`disabled`, interlock, I/O, max uptime)
- `config`: dose impossible à calculer

Home Assistant expose aussi les diagnostics O2:
- `O2 Protocol State`
- `O2 Block Reason`
- `O2 Weekly Injected`
- `O2 Pending Volume`
- `O2 Planned Dose`
- `O2 Pump Flow`
- `O2 Last Dose Day`

### Reprise après reboot

Le protocole O2 persiste les éléments nécessaires pour reprendre correctement:

- `pending_ml`: volume restant à injecter
- `weekly_done_ml`: volume déjà injecté depuis le début de semaine
- `last_dose_day`: dernier jour où une dose a été terminée
- `protocol_state`: état courant du protocole

Après redémarrage, flow.io ne repart donc pas aveuglément de zéro. Si une dose était en attente, elle reste en attente. Si une dose a déjà été terminée le même jour, elle n'est pas répétée.

### Points d'attention

- L'O2 n'est pas régulé par une mesure en boucle fermée: le bon réglage du volume bassin, du dosage produit et du débit pompe est essentiel.
- Le bidon O2 utilise aujourd'hui l'entrée niveau désinfection (`chl_lvl_io_id`) et les alarmes associées au bidon chlore.
- `max_uptime_day_s` n'est pas modifié automatiquement quand on passe en O2. Il doit être vérifié pour être compatible avec les volumes à injecter et le débit pompe.
- Si la dose calculée nécessite plus de temps de pompe que le `max_uptime_day_s`, PoolDevice bloquera l'injection avant la fin et O2 restera avec un volume en attente.
- Les produits O2 ont souvent des recommandations spécifiques selon la marque, la température, la présence d'activateur, la fréquentation et les UV. `dose_ml_10m3_week` doit être aligné sur le produit réellement utilisé.

## Config / NVS

Module config: `poollogic`
Identité config: `moduleId = ConfigModuleId::PoolLogic`
Branches locales utilisées:
- `1`: `modes`
- `2`: `filtration`
- `3`: `sensors`
- `4`: `safety`
- `5`: `regulation`
- `6`: `ph`
- `7`: `chlorine`
- `8`: `swg`
- `9`: `o2`
- `10`: `devices`
- `11`: `heater`
- `12`: `robot`
- `13`: `refill`

Persistance: `ConfigStore` + `NvsKeys::PoolLogic::*`

### Paramètres modes et stratégie

- `operating_mode` : `0` Manu, `1` Auto, `2` Hiver
- `disinfection_type`
  - `0`: `Chlore/Brome`
  - `1`: `Electrolyse`
  - `2`: `Oxygène actif`
  - `3`: `Désactivé` (aucune désinfection automatique)

### Régulation pH (`poollogic/ph`)

- `correction_type` : `0` désactivée, `1` pH−, `2` pH+
- `ph_setpoint`
- `ph_kp`, `ph_ki`, `ph_kd`
- `ph_window_ms`

### Désinfection chlore/brome liquide (`poollogic/chlorine`)

- `dis_setpoint`
- `dis_kp`, `dis_ki`, `dis_kd`
- `dis_window_ms`

### Régulation commune (`poollogic/regulation`)

- `dly_pid_min`
- `pid_min_on_ms`
- `pid_sample_ms`

### Paramètres électrolyse (`poollogic/swg`)

- `swg_control_mode`
- `secure_elec_t`
- `dly_electro_min`

### Paramètres oxygène actif (`poollogic/o2`)

- `pool_volume_m3`
- `dose_ml_10m3_week`
- `main_hour`
- `split_count`
- `temp_comp`
- `load_factor`
- `min_filter_run_min`
- `protocol_state` (persisté pour reprise après reboot)
- `last_dose_day` (persisté pour reprise après reboot)
- `weekly_done_ml` (persisté pour reprise après reboot)
- `pending_ml` (persisté pour reprise après reboot)

La dose O2 hebdomadaire calculée est:

`pool_volume_m3 / 10 * dose_ml_10m3_week * load_factor * facteur_temperature`

Le facteur température vaut `1.0` si `temp_comp=false` ou si la température eau est indisponible. Sinon il réduit la dose sous 18 °C (minimum `0.75`) et l'augmente au-dessus de 24 °C (maximum `1.50`).

Le protocole fractionne la dose selon `split_count`:
- `1`: lundi
- `2`: lundi et jeudi
- `3`: lundi, mercredi et vendredi

À partir de `main_hour`, si une dose est due, `pending_ml` est créé et persisté. Le protocole demande ensuite la filtration, attend `min_filter_run_min` minutes de filtration effective, puis pilote la pompe de désinfection par débit PoolDevice (`flow_l_h`) jusqu'à consommer le volume en attente.

Les curseurs `protocol_state`, `last_dose_day`, `weekly_done_ml` et `pending_ml` sont persistés pour reprendre correctement après reboot. La limite `max_uptime_day_s` de la pompe reste gérée par `PoolDeviceModule`; si elle bloque la pompe, le protocole O2 passe en état bloqué sans modifier cette configuration.

### Fenêtre de filtration (calcul quotidien)

- `wat_temp_lo_th`
- `wat_temp_setpt`
- `filtr_start_min`
- `filtr_stop_max`
- `filtr_start_clc` (calculé)
- `filtr_stop_clc` (calculé)

### Bindings capteurs IO

- `ph_io_id`
- `dis_io_id`
- `psi_io_id`
- `wat_temp_io_id`
- `air_temp_io_id`
- `pool_lvl_io_id`
- `ph_lvl_io_id`
- `chl_lvl_io_id`

### Sécurités (`poollogic/safety`)

- `psi_low_th`
- `psi_high_th`
- `psi_start_dly_s`
- `winter_start_t`
- `freeze_hold_t`

### Robot (`poollogic/robot`)

- `robot_delay_min`
- `robot_dur_min`

### Remplissage (`poollogic/refill`)

- `fill_min_on_s`
- `fill_max_min` (60 minutes par défaut, 0 sans limite par cycle)

### Chauffage (`poollogic/heater`)

- `heater_auto_mode`
- `heater_setpoint`

### Slots équipements (PoolDevice) (`poollogic/devices`)

- `filtration_slot`
- `swg_slot`
- `robot_slot`
- `filling_slot`
- `ph_pump_slot`
- `dis_pump_slot`
- `heater_slot`

## Commandes

Enregistrées via `CommandService`:

Transport MQTT (`<base>/<device>/cmd`) :
- payload attendu: `{"cmd":"<nom_commande>","args":{...}}`

Commande de mode :
- `poollogic.operating_mode.set`, args `{"value":0|1|2}` : Manu, Auto, Hiver.
- Le mode utilise une valeur numérique validée ; une valeur hors domaine est refusée.
- Les anciennes commandes booléennes Auto/Hiver/pH/ORP sont retirées.
- `poollogic.heater_auto_mode.set` / `.toggle` restent des réglages du chauffage,
  effectifs uniquement en Auto.

Commandes actionneurs :
- `poollogic.filtration.write` / `.toggle`
- `poollogic.ph_pump.write` / `.toggle`
- `poollogic.dis_pump.write` / `.toggle` (alias `orp_pump`)
- `poollogic.robot.write` / `.toggle`
- `poollogic.fill_pump.write` / `.toggle`
- `poollogic.heater.write` / `.toggle`
- `poollogic.chlorine_generator.write` / `.toggle` (alias `swg`)
- `poollogic.lights.write` / `.toggle` (alias `light`)

Les écritures prennent `{"value":true|false}` et les toggles inversent l'état
réel. Les rôles PoolLogic nécessitent Manu. En Auto et Hiver, une commande
directe est refusée avec `InterlockBlocked` ; utiliser un forçage temporaire
compatible ou choisir Manu. Les paramètres de correction et de traitement ne
sont jamais modifiés par une commande manuelle.

Commande utilitaire:
- `poollogic.filtration.recalc`
  - met en file une recomputation de la fenêtre
  - traitement asynchrone dans la loop

Les réponses d'erreur suivent `ErrorCode` (`MissingArgs`, `MissingValue`, `NotReady`, `Disabled`, `InterlockBlocked`, etc.).

## EventBus et Scheduler

### Abonnements EventBus

- `EventId::SchedulerEventTriggered`
  - `POOLLOGIC_EVENT_DAILY_RECALC` + `Trigger` -> queue recalc de filtration
  - `TIME_EVENT_SYS_DAY_START` + `Trigger` -> reset quotidien interne (`cleaningDone_ = false`)
  - `POOLLOGIC_EVENT_FILTRATION_WINDOW` + `Start/Stop` -> mise à jour `filtrationWindowActive_`

### Slots scheduler gérés

- slot `3` (`POOLLOGIC_EVENT_DAILY_RECALC`)
  - rappel quotidien à 15:00
- slot `4` (`POOLLOGIC_EVENT_FILTRATION_WINDOW`)
  - fenêtre start/stop calculée dynamiquement
  - `replayStartOnBoot=true` pour reconstruire l'état après reboot

## Algorithme de contrôle

### Entrées runtime

- capteurs analogiques: pH, ORP, PSI, température eau, température air
- capteur digital: niveau bassin
- états actionneurs: lecture `pooldev.readActualOn(...)`
- états alarmes PSI: via `alarmSvc->isActive(...)`

Convention logique des capteurs digitaux de niveau (règle harmonisée):
- `true` (`ON`) = problème détecté (niveau bas / défaut)
- `false` (`OFF`) = état normal (pas de problème)
- cette convention est appliquée à `pool_lvl_io_id`, `ph_lvl_io_id`, `chl_lvl_io_id`

### Priorité des règles (filtration)

Ordre de décision appliqué à chaque cycle (`200 ms`):
1. état réel et capteurs relus (`syncDeviceState_`, IO analog/digital)
2. statut sécurité PSI recalculé (`psiError_`)
3. si `psiError_==true` -> **filtration forcée OFF**, même en manuel
4. sinon:
   - mode Manu (`operating_mode=0`): consigne manuelle conservée
   - Auto : fenêtre calculée, demandes chauffage/O₂ éventuelles
   - Hiver : fenêtre calculée et antigel
5. actionnement via `PoolDeviceService::writeDesired` (avec interlocks `PoolDeviceModule`)

### Pilotage filtration / robot / SWG / remplissage

Logique principale:
- filtration:
  - sécurité PSI prioritaire: coupe sur erreur PSI (auto **et** manuel)
  - Auto : fenêtre calculée ; Hiver : fenêtre calculée et maintien antigel
  - en Manu (`operating_mode=0`): `PoolLogic` n'impose pas de demande auto hors sécurité PSI
- robot (Auto uniquement):
  - démarre après `robot_delay_min` de filtration
  - s'arrête après `robot_dur_min`
  - un cycle/jour (`cleaningDone_`)
- électrolyse (Auto uniquement):
  - nécessite filtration active, température mini (`secure_elec_t`) et délai (`dly_electro_min`)
  - active uniquement si `disinfection_type == 1`
  - en mode `swg_control_mode == 0`, asservissement ORP avec hystérésis implicite (`<= 100%` pour maintenir, `<= 90%` pour démarrer)
  - en mode `swg_control_mode == 1`, marche continue pendant la filtration autorisée
- remplissage (Auto uniquement):
  - démarre si `Pool Level` est actif (`pool_lvl_io_id == true`)
  - respecte un minimum de marche `fill_min_on_s`
  - coupe la marche confirmée à `fill_max_min`, y compris en manuel et en forçage, avec priorité sur le minimum. Le blocage reste actif en mémoire jusqu’à l’arrêt confirmé et au retour du niveau normal, ou à la désactivation de cette limite. Le redémarrage du contrôleur réinitialise le suivi du cycle.

### Alarmes pression d'eau (bar)

La mesure de l'entrée analogique a02, ses coefficients C0/C1 et les seuils
de sécurité sont exprimés en bar. Les anciens libellés « PSI » ont été corrigés
sans conversion numérique. Les identifiants persistants `psi_io_id`,
`psi_low_th`, `psi_high_th` et les identifiants d'alarme restent
inchangés pour ne pas rompre les intégrations existantes.


- `AlarmId::PoolPsiLow`
  - latched
  - délai ON `2000 ms`, OFF `1000 ms`, répétition `60000 ms`
  - condition active seulement si filtration ON et `runSec > psi_start_dly_s`
- `AlarmId::PoolPsiHigh`
  - latched
  - sévérité critique
  - délai ON `0 ms`, OFF `1000 ms`, répétition `60000 ms`
  - condition active seulement si filtration ON

### Alarmes niveau cuves dosage

- `AlarmId::PoolWaterLevelLow`
  - non-latched (auto-clear quand entrée inactive)
  - délai ON `500 ms`, OFF `1000 ms`, répétition `60000 ms`
  - condition: entrée digitale `pool_lvl_io_id == true`
- `AlarmId::PoolPhTankLow`
  - non-latched (auto-clear quand entrée inactive)
  - délai ON `500 ms`, OFF `1000 ms`, répétition `60000 ms`
  - condition: entrée digitale `ph_lvl_io_id == true`
- `AlarmId::PoolChlorineTankLow`
  - non-latched (auto-clear quand entrée inactive)
  - délai ON `500 ms`, OFF `1000 ms`, répétition `60000 ms`
  - condition: entrée digitale `chl_lvl_io_id == true`

### Réarmement PSI

- en fonctionnement normal, l'état PSI vient de `alarmSvc->isActive(PoolPsiLow|PoolPsiHigh)`
- tant qu'une alarme PSI latched reste `active`, `psiError_` reste vrai et la filtration est bloquée
- si la condition est redevenue fausse, un `reset` manuel est alors autorisé pour clear l'alarme
- si la filtration est redémarrée alors que la pression reste anormale:
  - `psi_high` peut reraiser immédiatement
  - `psi_low` reraisera après `psi_start_dly_s` (délai de démarrage)

### Mode dégradé sans `AlarmService`

Si le service alarmes est indisponible, `PoolLogic` applique un latch local PSI minimal:
- détection locale `psi < low` (après délai de démarrage) ou `psi > high`
- `psiError_` passe à vrai
- pas de clear automatique local (mode dégradé conservatif)

## Régulation PID temporelle (pH / ORP)

La régulation est implémentée dans `PoolLogicModule` avec deux états internes (`TemporalPidState`), un pour pH, un pour ORP.

### Activation

Le mode PID est autorisé seulement si:
- filtration en marche
- pas de mode hiver
- délai de stabilisation atteint (`dly_pid_min`)
- mode Auto, correction pH active pour la boucle pH, traitement Chlore/Brome pour la boucle ORP

Le calcul et la commande sont ensuite conditionnés par:
- capteur disponible (`ph_io_id` / `dis_io_id`)
- pas de défaut PSI latched (`psiError_==false`)
- pas de niveau bas cuve actif:
  - pH: `phTankLowError_==false`
  - ORP/chlore/O2: `chlorineTankLowError_==false`
- pour ORP péristaltique: `disinfection_type == 0` (en mode électrolyse ou oxygène actif, la régulation ORP liquide est inhibée)

### Convention d'erreur

- pH: `error = ph_input - ph_setpoint`
  - injection acide seulement si `error > 0`
- désinfection liquide: `error = dis_setpoint - orp_input`
  - injection chlore liquide seulement si `error > 0`

### Calcul périodique

À chaque `pid_sample_ms` (par défaut `30000 ms`):
- intégrale:
  - accumulée si `Ki != 0`
  - remise à zéro si `Ki == 0` ou `error <= 0`
- dérivée:
  - `dE/dt` entre l'échantillon précédent et courant
- sortie:
  - `u = Kp*e + Ki*I + Kd*D`
  - clampée sur `[0, window_ms]`
  - filtrée par seuil minimal: si `u < pid_min_on_ms`, alors `0`

### Fenêtre temporelle (PWM temporel)

Chaque boucle a une fenêtre cyclique fixe (`ph_window_ms` / `dis_window_ms`):
- la fenêtre est avancée par pas de `window_ms`
- `output_on_ms` représente la durée ON au début de la fenêtre
- demande pompe:
  - ON si `elapsed_in_window < output_on_ms`
  - OFF sinon

### Reset état PID

Si les conditions d'autorisation ne sont plus remplies:
- sortie forcée à `0`
- demande OFF
- reset de l'état interne (fenêtre, intégrale, erreur, échantillons)

### Actionnement

Le module n'écrit pas directement les GPIO.
Il passe par `PoolDeviceService::writeDesired` sur:
- slot pH (`POOL_IO_SLOT_PH_PUMP`)
- slot ORP/chlore liquide (`POOL_IO_SLOT_CHLORINE_PUMP`)

Les interlocks `PoolDeviceModule` restent appliqués.

Codes de blocage renvoyés par `PoolDevice` (`blockReason`):
- `0` = `none`
- `1` = `disabled`
- `2` = `interlock`
- `3` = `io_error`
- `4` = `max_uptime` (limite journalière `max_uptime_day_s` atteinte)

## Runtime MQTT (`rt/poollogic/*`)

Snapshots publiés (via `RuntimeProducer` du `MQTTModule`):
- `rt/poollogic/ph`
- `rt/poollogic/orp`
- `rt/poollogic/heat_assist`
- `rt/poollogic/disinfection`

Payload (champs principaux):
- `id`: `ph` ou `orp`
- `input`: valeur **échantillonnée lors du dernier compute PID** (pas la mesure live instantanée)
- `setpoint`: setpoint utilisé lors du dernier compute
- `error`: erreur utilisée lors du dernier compute
- `compute_ts`: timestamp du dernier compute PID
- `enabled`: boucle autorisée côté logique
- `demand`: demande ON/OFF calculée dans la fenêtre
- `actual`: état ON/OFF réel lu sur le device
- `kp`, `ki`, `kd`
- `window_ms`, `sample_ms`, `min_on_ms`
- `output_on_ms`
- `window_elapsed_ms`
- `disinfection_type`
- `swg_control_mode`
- `ts`: timestamp snapshot

Sémantique importante:
- `input/setpoint/error` sont des valeurs latched au compute PID
- `rt/io/input/*` reste la source des mesures live brutes

### Snapshot `rt/poollogic/heat_assist` (lecture orientée usage)

- `en`: protocole autorisé (mode Auto + `heater_auto_mode`)
- `pr`: sondage 5 min en cours
- `ha`: chauffe active
- `fc`: cadence rapide historique active (toujours `false` sur Waveshare ESP32-S3)
- `ri`: motif courant brut (code interne)
- `prm`: temps restant du sondage courant (ms)
- `irm`: temps restant avant le démarrage du prochain sondage (ms)

La température d'eau validée, la température extérieure, leur écart et l'intervalle adaptatif restent des états internes. Ils ne sont pas publiés dans ce snapshot MQTT; leurs changements significatifs sont visibles uniquement dans les logs de niveau `DEBUG`.

### Snapshot `rt/poollogic/disinfection`

- `dt`: type numérique (`0` chlore/brome, `1` électrolyse, `2` oxygène actif)
- `dts`: libellé machine du type
- `swgm`: mode SWG numérique (`0` suivi ORP, `1` continu filtration)
- `swgms`: libellé machine du mode SWG
- `o2.state`, `o2.state_s`: état protocole O2 (`idle`, `pending`, `dosing`, `blocked`)
- `o2.block`, `o2.block_s`: raison de blocage O2 (`inactive`, `time_unsynced`, `psi`, `tank_low`, `flow_invalid`, `filtration_wait`, `pump_service`, `pump_blocked`, `config`)
- `o2.last_day`, `o2.done_ml`, `o2.pending_ml`: curseur O2 persistant
- `o2.plan_ml`, `o2.flow_l_h`: dose élémentaire calculée et débit pompe utilisé

## Config MQTT (`cfg/poollogic*`)

Publication autoportée via `MqttConfigRouteProducer` local:
- `cfg/poollogic` (agrégat base)
- `cfg/poollogic/modes`
- `cfg/poollogic/filtration`
- `cfg/poollogic/sensors`
- `cfg/poollogic/safety`
- `cfg/poollogic/regulation`
- `cfg/poollogic/ph`
- `cfg/poollogic/chlorine`
- `cfg/poollogic/swg`
- `cfg/poollogic/o2`
- `cfg/poollogic/devices`
- `cfg/poollogic/heater`
- `cfg/poollogic/robot`
- `cfg/poollogic/refill`

Le mapping `ConfigChanged -> messageId -> topic` est local au module.

## Home Assistant

Entités enregistrées par `PoolLogicModule`:
- selects :
  - `pl_operating_mode` : Auto / Manu / Hiver
  - `pl_ph_correction` : Désactivée / pH− / pH+
  - type de désinfection et paramètres spécifiques existants
- switch : chauffage automatique (autorisé seulement en Auto)

Aucun effacement des anciennes entités HA n'est publié par cette migration.
Leur suppression et l'adaptation des automatisations existantes sont manuelles.

- sensors:
  - `calculated_filtration_start`
  - `calculated_filtration_stop`
  - `heat_assist_status`
- numbers (section configuration):
  - `dly_pid_min`
  - `ph_setpoint`
  - `dis_setpoint`
  - `ph_pid_window_min` (conversion vers `ph_window_ms`)
  - `dis_pid_window_min` (conversion vers `dis_window_ms`)
  - `psi_low_threshold`
  - `psi_high_threshold`
- button:
  - `filtration_recalc` -> `{"cmd":"poollogic.filtration.recalc"}`

## DataStore / EventStore

- pas d'écriture directe `DataStore` par `PoolLogicModule`
- interactions runtime via services (`IOServiceV2`, `PoolDeviceService`, `AlarmService`)
- pas d'`EventStore` persistant côté `PoolLogic` (événements runtime via `EventBus`, config persistante via `ConfigStore`)

### Calendrier du robot dans le Web

Dans PoolLogic → Robot, les sept interrupteurs sont regroupés du lundi au dimanche avec une aide commune. Les clés `robot_day_1` à `robot_day_7` restent indépendantes. Sans jour sélectionné, le nettoyage automatique est désactivé.

## Comprendre un arrêt ou un refus

L'[arbre des causes d'arrêt](PoolLogicBlockingTree.md) décrit, pour chaque équipement, ce qui le retient et le message affiché.
