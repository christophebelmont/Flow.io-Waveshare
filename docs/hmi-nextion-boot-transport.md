# Sélection manuelle du transport Nextion au démarrage (Flow.io ESP32-S3)

## Choix du transport — une seule fois au boot

Dans ConfigStore, `hmi/nextion/transport` est affiché en première position
de la page Nextion sur le Web et enregistré en NVS. Le réglage est appliqué
au prochain redémarrage de Flow.io.

- **local (UART)** : valeur par défaut pour toute nouvelle installation ou
  migration. Seul l'UART est initialisé. L'identité et la version du TFT
  restent vérifiées pour le rendu et la sécurité OTA ; si le TFT est absent
  ou les broches indisponibles, aucun écran ne prend le relais.
- **remote (UDP)** : seul le transport Remote Display est initialisé. Il
  attend un Hello accepté selon le jeton configuré même si le Remote Display est absent au boot.
- **none** : aucun transport Nextion actif, aucun sondage UART ou UDP,
  aucune mise à jour TFT. Les autres fonctions de Flow.io restent actives.
- **Aucune bascule automatique**, y compris après un branchement, une perte
  du Wi-Fi ou une modification de ConfigStore avant redémarrage.

## Découverte réseau économe

Le Remote Display est responsable de la découverte : tant que l'appairage n'est pas établi, il envoie périodiquement une petite annonce UDP `Hello` (par défaut, toutes les **500 ms**). Flow.io **ne balaie aucune plage d'adresses IP** et n'émet aucune requête de découverte active.

En mode `remote`, sans Remote Display appairé, Flow.io écoute la socket existante au maximum toutes les **250 ms** ; après appairage, il reprend son traitement UDP normal pour les événements tactiles, mises à jour de jauges, RTC et OTA. À chaque reconnexion Wi-Fi, la socket est recréée si nécessaire. Il n'y a **aucune date limite de découverte**.

Un `Hello` accepté est nécessaire pour connaître l'IP de mise à jour OTA ; il ne suffit pas d'observer un paquet ou une adresse IP sur le LAN. Le jeton d'appairage dans `hmi/nextion/token` est conservé.

## ConfigStore, MQTT et Home Assistant

- `hmi/nextion/transport` : valeur persistante et éditable, `local` (défaut), `remote` ou `none`. Redémarrage requis après modification.
- `hmi/nextion/motion_io_id` : réglage existant conservé, utilisé uniquement en UART local.
- `hmi/nextion/token` : jeton de pairage existant conservé en NVS.
- Les anciens champs `hmi/nextion/enabled` et `hmi/nextion_udp/enabled` ne sont plus enregistrés ni consultés ; leurs clés NVS restent intactes mais ignorées.
- MQTT : **arborescence unique** `rt/nextion/` avec `transport`, `connected`, `firmware_version` (TFT de l'écran actif), `remote/ip` et `remote/esp32_firmware_version` (firmware de l'ESP32 Remote Display, jamais celui du TFT). Le champ `transport` indique le choix réellement appliqué au boot et non une modification en attente. Toutes les valeurs sont retenues, QoS 1, vérifiées toutes les 3 secondes et publiées uniquement sur changement. L'état `connected` indique l'écran actif : local avec version HMI validée au boot, ou distant appairé dont la version TFT a été annoncée. Il ne déclenche aucun nouveau sondage série ou réseau. En mode `local`, les valeurs `remote/*` sont `-`; en mode `remote` hors ligne la version TFT et les informations distantes sont `-` et `connected=False`.
- Home Assistant : cinq diagnostics sur l'appareil Flow.io : « Transport Nextion », « Nextion connecté », « Version firmware Nextion », « IP ESP32 Remote Display », et « Firmware ESP32 Remote Display ». Il n'existe plus de double capteur de version TFT.
- Migration MQTT/HA : au prochain établissement de la connexion MQTT, Flow.io publie quatre messages MQTT vides *retained* pour effacer `rt/remotedisplay/ip`, `connected`, `firmware_version` et `nextion_version`. Le producteur HA envoie de la même façon les quatre découvertes obsolètes vers `homeassistant/{sensor|binary_sensor}/<node>/<object>/config`, avec une charge vide *retained*, QoS 1. Les anciens capteurs HA disparaissent lorsque ces messages ont été acceptés par le broker. Opération idempotente et compatible avec les nouveaux capteurs. Si les préfixes, device IDs ou brokers ont été changés depuis la précédente version, leurs anciens topics sur l'ancien broker restent à nettoyer séparément.

Les méthodes HMI utilisées par l'OTA ne renvoient que le matériel sélectionné au boot ; une interface UDP non appairée n'expose pas d'adresse OTA et un UART local inutilisé n'est pas sondé.

Le protocole commun utilise `HmiUdpTiming.h` : heartbeat 1 s et expiration
du bail 4 s, y compris pendant la veille du TFT. La mise à jour série est
commune à 460 800 bauds ; voir [OTA Nextion](integration/nextion-ota.md).

## Essais recommandés

| Choix | État au démarrage | Résultat |
|---|---|---|
| local (défaut) | UART et UDP présents | UART uniquement |
| local | Aucun écran ou UART bloqué | Mode local, non connecté, pas de repli UDP |
| remote | UART présent et écran distant connecté | UDP uniquement, aucun sondage UART |
| remote | Remote Display éteint puis allumé | Appairage tardif UDP |
| remote | Perte et retour Wi-Fi | Reconnexion UDP, même transport |
| none | Écrans présents ou absents | Aucun transport ni OTA TFT |
| Changement de la préférence | Système déjà démarré | MQTT et OTA suivent le choix actif jusqu'au reboot |

Vérifications automatiques :
`python scripts/tests/test_hmi_boot_autodetect.py`,
`python scripts/tests/test_remote_display_mqtt_ha.py`.

Build :
`pio run -e Flowio-waveshare-esp32-s3`,
`pio run -e NextionRemoteDisplay`.
