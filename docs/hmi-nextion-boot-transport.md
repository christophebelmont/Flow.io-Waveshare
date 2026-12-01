# Sélection automatique Nextion au démarrage (Flow.io ESP32-S3)

## Choix du transport — une seule fois au boot

1. Flow.io essaie de reconnaître **physiquement** le Nextion sur les broches UART HMI utilisables : réponse `connect`/identité ou version HMI. Il effectue une nouvelle tentative courte si le Nextion est encore endormi ou en cours de démarrage.
2. **Nextion local reconnu** : utilisation exclusive de l'UART local. Aucun écran UDP distant ne prend le relais pendant cette session.
3. **Pas de Nextion local** : utilisation exclusive du transport RemoteDisplay UDP. Flow.io se met en écoute **sans exiger que le RemoteDisplay soit présent au boot**, puis accepte son annonce `Hello` authentifiée lorsqu'elle arrive (même des minutes plus tard).
4. **Pas de bascule à chaud** : couper le Wi-Fi, allumer ou arrêter le RemoteDisplay, brancher ou débrancher le Nextion local ne modifie pas la sélection avant le prochain redémarrage de Flow.io.

## Découverte réseau économe

Le RemoteDisplay est responsable de la découverte : tant que l'appairage n'est pas établi, il envoie périodiquement une petite annonce UDP `Hello` (par défaut, toutes les **500 ms**). Flow.io **ne balaie aucune plage d'adresses IP** et n'émet aucune requête de découverte active.

Sans RemoteDisplay appairé, Flow.io écoute la socket existante au maximum toutes les **250 ms** ; après appairage, il reprend son traitement UDP normal pour les événements tactiles, mises à jour de jauges, RTC et OTA. À chaque reconnexion Wi-Fi, la socket est recréée si nécessaire. Il n'y a **aucune date limite de découverte**.

Un `Hello` accepté est nécessaire pour connaître l'IP de mise à jour OTA ; il ne suffit pas d'observer un paquet ou une adresse IP sur le LAN. Le jeton d'appairage dans `hmi/nextion_udp/token` est conservé.

## ConfigStore, MQTT et Home Assistant

- `hmi/nextion/transport` : champ d'état **en lecture seule**, non persisté, valant `local`, `remote` ou `none`. En général `none` uniquement avant que la sélection initiale soit terminée ou lorsqu'aucun transport n'a été sélectionné. `remote` signifie que **l'UDP est choisi**, pas nécessairement qu'un écran distant est déjà connecté.
- `hmi/nextion/motion_io_id` : réglage existant conservé.
- `hmi/nextion_udp/token` : jeton de pairage existant conservé en NVS.
- Les anciens `hmi/nextion/enabled` et `hmi/nextion_udp/enabled` ne sont plus enregistrés ni consultés. Leurs anciennes **clés NVS restent intactes mais ignorées**. La détection est toujours activée.
- MQTT : états retenus `rt/nextion/transport` et `rt/nextion/firmware_version` (version de l'application TFT du Nextion actif, local ou distant) sous le préfixe de topics existant. La valeur de version devient `-` si elle est inconnue ou si le RemoteDisplay sélectionné est déconnecté. Maintien pour compatibilité de `rt/remotedisplay/connected`, `ip`, `firmware_version` (firmware ESP32 distant) et `nextion_version` (TFT distant).
- Home Assistant : capteurs de diagnostic « Transport Nextion » et « Version firmware Nextion » pour l'écran actif ; les anciennes entités RemoteDisplay restent présentes. Le capteur `connected` différencie le transport sélectionné d'un RemoteDisplay effectivement appairé.

Les méthodes HMI utilisées par l'OTA ne renvoient que le matériel sélectionné au boot ; une interface UDP non appairée n'expose pas d'adresse OTA et un UART local inutilisé n'est pas sondé.

## Essais recommandés

| État au démarrage | Transport | Ce qui se passe ensuite |
|---|---|---|
| Local UART + RemoteDisplay présents | `local` | L'UART reste prioritaire |
| UART seul | `local` | Aucune session UDP active |
| RemoteDisplay seul | `remote` | Appairage dès la réception du `Hello` |
| Aucun écran, RemoteDisplay allumé 5 min plus tard | `remote` | Appairage tardif automatique |
| Perte et retour du Wi-Fi en mode `remote` | `remote` | Nouvelle session UDP sur le même transport |
| Nextion local branché après le boot en mode `remote` | `remote` | Pas de bascule avant reboot |
| Aucun écran ni RemoteDisplay | `remote` | Attente UDP économe, état `connected=false` |

Vérifications automatiques :
`python scripts/tests/test_hmi_boot_autodetect.py`,
`python scripts/tests/test_remote_display_mqtt_ha.py`.

Build :
`pio run -e Flowio-waveshare-esp32-s3`,
`pio run -e NextionRemoteDisplay`.
