# Sélection automatique Nextion au démarrage (Flow.io ESP32-S3)

## Choix du transport — une seule fois au boot

1. Flow.io essaie de reconnaître **physiquement** le Nextion sur les broches UART HMI utilisables : réponse `connect`/identité ou version HMI. Il effectue une nouvelle tentative courte si le Nextion est encore endormi ou en cours de démarrage.
2. **Nextion local reconnu** : utilisation exclusive de l'UART local. Aucun écran UDP distant ne prend le relais pendant cette session.
3. **Pas de Nextion local** : utilisation exclusive du transport Remote Display UDP. Flow.io se met en écoute **sans exiger que le Remote Display soit présent au boot**, puis accepte son annonce `Hello` authentifiée lorsqu'elle arrive (même des minutes plus tard).
4. **Pas de bascule à chaud** : couper le Wi-Fi, allumer ou arrêter le Remote Display, brancher ou débrancher le Nextion local ne modifie pas la sélection avant le prochain redémarrage de Flow.io.

## Découverte réseau économe

Le Remote Display est responsable de la découverte : tant que l'appairage n'est pas établi, il envoie périodiquement une petite annonce UDP `Hello` (par défaut, toutes les **500 ms**). Flow.io **ne balaie aucune plage d'adresses IP** et n'émet aucune requête de découverte active.

Sans Remote Display appairé, Flow.io écoute la socket existante au maximum toutes les **250 ms** ; après appairage, il reprend son traitement UDP normal pour les événements tactiles, mises à jour de jauges, RTC et OTA. À chaque reconnexion Wi-Fi, la socket est recréée si nécessaire. Il n'y a **aucune date limite de découverte**.

Un `Hello` accepté est nécessaire pour connaître l'IP de mise à jour OTA ; il ne suffit pas d'observer un paquet ou une adresse IP sur le LAN. Le jeton d'appairage dans `hmi/nextion_udp/token` est conservé.

## ConfigStore, MQTT et Home Assistant

- `hmi/nextion/transport` : champ d'état **en lecture seule**, non persisté, valant `local`, `remote` ou `none`. En général `none` uniquement avant que la sélection initiale soit terminée ou lorsqu'aucun transport n'a été sélectionné. `remote` signifie que **l'UDP est choisi**, pas nécessairement qu'un écran distant est déjà connecté.
- `hmi/nextion/motion_io_id` : réglage existant conservé.
- `hmi/nextion_udp/token` : jeton de pairage existant conservé en NVS.
- Les anciens `hmi/nextion/enabled` et `hmi/nextion_udp/enabled` ne sont plus enregistrés ni consultés. Leurs anciennes **clés NVS restent intactes mais ignorées**. La détection est toujours activée.
- MQTT : **arborescence unique** `rt/nextion/` avec `transport`, `connected`, `firmware_version` (TFT de l'écran actif), `remote/ip` et `remote/esp32_firmware_version` (firmware de l'ESP32 Remote Display, jamais celui du TFT). Toutes les valeurs sont retenues, QoS 1, vérifiées toutes les 3 secondes et publiées uniquement sur changement. L'état `connected` indique l'écran actif : local avec version HMI validée au boot, ou distant appairé dont la version TFT a été annoncée. Il ne déclenche aucun nouveau sondage série ou réseau. En mode `local`, les valeurs `remote/*` sont `-`; en mode `remote` hors ligne la version TFT et les informations distantes sont `-` et `connected=False`.
- Home Assistant : cinq diagnostics sur l'appareil Flow.io : « Transport Nextion », « Nextion connecté », « Version firmware Nextion », « IP ESP32 Remote Display », et « Firmware ESP32 Remote Display ». Il n'existe plus de double capteur de version TFT.
- Migration MQTT/HA : au prochain établissement de la connexion MQTT, Flow.io publie quatre messages MQTT vides *retained* pour effacer `rt/remotedisplay/ip`, `connected`, `firmware_version` et `nextion_version`. Le producteur HA envoie de la même façon les quatre découvertes obsolètes vers `homeassistant/{sensor|binary_sensor}/<node>/<object>/config`, avec une charge vide *retained*, QoS 1. Les anciens capteurs HA disparaissent lorsque ces messages ont été acceptés par le broker. Opération idempotente et compatible avec les nouveaux capteurs. Si les préfixes, device IDs ou brokers ont été changés depuis la précédente version, leurs anciens topics sur l'ancien broker restent à nettoyer séparément.

Les méthodes HMI utilisées par l'OTA ne renvoient que le matériel sélectionné au boot ; une interface UDP non appairée n'expose pas d'adresse OTA et un UART local inutilisé n'est pas sondé.

## Essais recommandés

| État au démarrage | Transport | Ce qui se passe ensuite |
|---|---|---|
| Local UART + Remote Display présents | `local` | L'UART reste prioritaire |
| UART seul | `local` | Aucune session UDP active |
| Remote Display seul | `remote` | Appairage dès la réception du `Hello` |
| Aucun écran, Remote Display allumé 5 min plus tard | `remote` | Appairage tardif automatique |
| Perte et retour du Wi-Fi en mode `remote` | `remote` | Nouvelle session UDP sur le même transport |
| Nextion local branché après le boot en mode `remote` | `remote` | Pas de bascule avant reboot |
| Aucun écran ni Remote Display | `remote` | Attente UDP économe, état `connected=false` |

Vérifications automatiques :
`python scripts/tests/test_hmi_boot_autodetect.py`,
`python scripts/tests/test_remote_display_mqtt_ha.py`.

Build :
`pio run -e Flowio-waveshare-esp32-s3`,
`pio run -e NextionRemoteDisplay`.
