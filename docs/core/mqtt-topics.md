# Topologie MQTT détaillée

## Préfixe commun

Tous les topics sont formatés ainsi:
- `<baseTopic>/<deviceId>/<suffix>`
- `baseTopic`: config `mqtt.baseTopic`
- `deviceId`: `mqtt.topicDeviceId` si défini, sinon `ESP32-XXXXXX` (dérivé MAC)

Le helper `MqttService::formatTopic(...)` applique ce préfixe.

## RX (souscriptions)

`MQTTModule` souscrit:
- `<base>/<device>/cmd` (QoS 0)
- `<base>/<device>/cfg/set` (QoS 1)

### `cmd`

Payload attendu:
```json
{"cmd":"pooldevice.write","args":{"slot":1,"value":true}}
```
Réponse:
- `<base>/<device>/ack`

Tous les PoolDevices ON/OFF compatibles acceptent également un
[forçage temporaire persistant](../modules/TimedActuatorOverrides.md) avec
`pooldevice.override` (`slot`, `value`, `duration_s`) et son annulation
`pooldevice.release` (`slot`). L'ACK confirme l'enregistrement durable ;
l'état de forçage est publié dans les snapshots PDM et de la sortie digitale.
Les topics `rt/pdm/override/selected` et `rt/pdm/override/all` alimentent un panneau
Discovery commun de sept entités ; `actuators` contient les attributs de chaque
équipement. Les anciennes commandes PoolLogic par rôle restent compatibles.

### `cfg/set`

Payload patch config multi-modules:
```json
{"poollogic/modes":{"auto_mode":true},"pdm/pd1":{"flow_l_h":1.4}}
```
Réponse:
- `<base>/<device>/cfg/ack`

## TX (publication unifiée)

Le TX ne publie pas directement depuis les modules métier.
Chaque publication passe par un job logique:
- `(producerId, messageId, priority)`
- build tardif topic/payload via `MqttBuildContext`

### Priorités

- `High`
- `Normal`
- `Low`

Ordonnancement: `High -> Normal -> Low`.

### Capacités TX

- slots jobs: `80`
- queue high: `80`
- queue normal: `80`
- queue low: `60`
- budget traitement boucle MQTT: `8 jobs/tick`

### Retry transport

- build `Ready` + publish KO -> requeue backoff (`250 ms` à `10 s`)
- build `RetryLater` -> requeue différé
- build `NoLongerNeeded`/`PermanentError` -> drop logique

## Topics fonctionnels

### Status / ACK

- `<base>/<device>/status` (retain)
  - online: `{"online":true}`
  - offline (LWT): `{"online":false}`
- `<base>/<device>/ack`
- `<base>/<device>/cfg/ack`

### Runtime (`rt/*`)

Publié par `RuntimeProducer` + publishers périodiques:
- `rt/io/*`
- `rt/pdm/*`
- `rt/poollogic/*`
- `rt/network/state` (périodique)
- `rt/system/state` (périodique)
- `rt/alarms/*` (meta/pack/id, retained et resynchronisés à la connexion MQTT)

`rt/pdm/state/pdN` alimente l'état du switch Home Assistant et ses attributs
`forced`, `uptime_day_s`, `uptime_week_s`, `uptime_month_s` et `uptime_total_s`.
Les durées sont exprimées en secondes et proviennent des compteurs de
fonctionnement de l'équipement. Quand MQTT est connecté, le producteur remet
l'état complet en file d'envoi après 120 secondes sans publication réussie,
même si le switch est resté dans le même état. Le délai de livraison dépend
de la file et du transport MQTT.

### RemoteDisplay distant (`rt/remotedisplay/*`)

Les quatre valeurs ci-dessous proviennent du pairage HMI UDP avec le RemoteDisplay
actif ; leur publication est MQTT QoS 1, retained, avec contrôle toutes les 3
secondes et **envoi seulement si la valeur a changé** :

- `rt/remotedisplay/ip` : IP de l'ESP32 distant, ou `-` hors ligne ;
- `rt/remotedisplay/connected` : `True` ou `False` ;
- `rt/remotedisplay/firmware_version` : version firmware de l'ESP32 RemoteDisplay
  (ex. `1.0.1+20261130.211056`), ou `-` hors ligne ;
- `rt/remotedisplay/nextion_version` : version du projet TFT actuellement
  exécuté par le Nextion branché au RemoteDisplay (ex. `7.0.0`), ou
  `-` si absente/inconnue/hors ligne. Elle ne représente **ni** la version
  du firmware ESP32 **ni** le numéro de modèle physique Nextion.

Home Assistant expose également `remotedisplay_nextion_version` comme capteur
diagnostic sur le même appareil Flow.io ; la valeur `-` rend l'entité
indisponible. Aucun sondage UART ni HTTP n'est déclenché par la publication :
la dernière version validée par la couche HMI est lue en mémoire.

### Config (`cfg/*`) module-owned

La publication config est pilotée par producteurs locaux (modules).
`MqttConfigRouteProducer` fournit la mécanique (pending/retry), mais le mapping reste local au module.

Exemples:
- `cfg/poollogic`
- `cfg/poollogic/filtration`
- `cfg/poollogic/chlorine`
- `cfg/pdm`
- `cfg/pdm/pd0`

Règle topic:
- suffixe vide -> base (`cfg/<module>`)
- suffixe non vide -> `cfg/<module>/<suffix>`

## Home Assistant discovery

Publication via `HAModule` (producteur dédié), en conservant le même cœur TX MQTT.
Topics discovery typiques:
- `<discovery_prefix>/<component>/<node>/<object>/config`

## Logs MQTT: signification

### Occupation max depuis boot

`queue occ max/boot jobs=A/240 qh=B/80 qn=C/80 ql=D/192`
- niveau log: `DEBUG` (métrologie d'occupation max depuis boot)
- `jobs`: max slots jobs utilisés
- `qh/qn/ql`: max profondeur observée par queue priorité

### Rejets enqueue du cœur

`enqueue reject reason=slot_full|queue_full producer=P msg=M prio=R ...`
- `slot_full`: plus aucun slot job libre
- `queue_full`: queue de priorité cible pleine

### Publications acceptées en attente

`enqueue deferred reason=promotion_full producer=P msg=M prio=R ...`
- la publication reste acceptée : l'ancienne entrée reste valide si la promotion échoue
- la priorité souhaitée est conservée et la promotion est retentée automatiquement
- les diagnostics enqueue sont limités à un par seconde et respectent `SilentRejectLog`

`queue state jobs=A queued=B processing=C waiting=D`
- niveau `DEBUG`, occupation instantanée relevée sous le même verrou, toutes les 5 s
- `jobs = queued + processing + waiting`
- `waiting` : jobs conservés en attente d'une place ou de l'échéance de retry
- les compteurs physiques `qh/qn/ql` peuvent aussi inclure des références obsolètes

Les jobs acceptés ont un état explicite : libre, en file, en traitement ou en
attente de file. Les reprises et promotions sont parcourues par priorité puis
avec un curseur circulaire, sans remettre à zéro les délais de retry. Une nouvelle
demande sur le même couple producteur/message est fusionnée avec le job conservé.
Les jobs survivent à la déconnexion et reprennent après reconnexion. Une nouvelle
publication sans slot ou sans place initiale reste refusée (`enqueue=false`).

Validation native : `python3 -m unittest scripts.tests.test_mqtt_queue`.

### Admission des configurations et états de fond

Les configurations, états runtime non urgents et entités de discovery HA utilisent
une fenêtre partagée de 32 jobs, avec au maximum une nouvelle admission par cycle
MQTT et rotation entre producteurs. `Deferred` conserve la demande chez le
producteur, sans timeout d'admission. Les payloads sont construits à l'émission.
Les états immédiats d'actionneurs, ACK et alarmes gardent leurs priorités.

`queue background=A/32 deferred=N` (DEBUG) indique l'occupation de la fenêtre et
le nombre cumulé de tentatives différées, distinct des rejets. Les anciens logs
`cfgq` et l'abandon de configuration après dix secondes sont retirés.

Voir [MQTTModule](../modules/MQTTModule.md) pour le contrat, les invariants et
les limites de cette régulation.

## Variables de configuration MQTT (`module: mqtt`)

- `enabled`
- `host`
- `port`
- `user`
- `pass`
- `baseTopic`
- `topicDeviceId` (optionnel, segment `<deviceId>` stable pour les topics)
- `deviceName` (optionnel, nom d'appareil utilisé par Home Assistant Discovery)
