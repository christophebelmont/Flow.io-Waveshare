# Flow.io Remote Display

Firmware PlatformIO dédié à `FlowConnectDisplay`. Il s'exécute sur un ESP32
standard (ESP32 DevKit V1, sans PSRAM) et pilote un écran Nextion local par UART.
La communication avec le contrôleur Flow.io/Waveshare se fait en UDP sur le
réseau Wi-Fi.

## Périmètre du firmware

Le profil `FlowConnectDisplay` est volontairement réduit aux fonctions
nécessaires à l'afficheur distant :

- connexion Wi-Fi et portail de configuration/provisionnement ;
- logs série et configuration persistée ;
- pilote Nextion et client UDP Remote Display ;
- protocole binaire partagé avec Flow.io sur le port UDP `42110`.

Le firmware ne contient pas de client MQTT ni de configuration broker. Il
n'active pas PSRAM et n'utilise pas le serveur HTTP asynchrone. Le portail
utilise les composants réseau inclus dans le framework Arduino ESP32. Ses
ressources web compressées sont embarquées dans le firmware; le portail AP ne
monte pas SPIFFS. Le dépôt
conserve les sources communes Flow.io pour aligner le profil et les interfaces
de modules sur le firmware principal ; le filtre PlatformIO du profil exclut
les fonctions qui ne servent pas à l'afficheur.

## Compilation et téléversement

Depuis la racine du dépôt intégré, sélectionner explicitement l'environnement `NextionRemoteDisplay` :

```sh
pio run -e NextionRemoteDisplay
pio run -e NextionRemoteDisplay -t upload
pio device monitor -b 115200
```

La cible est définie dans `platformio.ini` avec `board = esp32doit-devkit-v1`.
Le terminal série est configuré à `115200` bauds.

## Mise en service

1. Flasher le firmware sur l'ESP32 et ouvrir le moniteur série.
2. Configurer le Wi-Fi depuis le portail de provisionnement si aucun réseau
   enregistré n'est disponible.
3. Raccorder le Nextion en UART à `115200` bauds : TX Nextion vers GPIO16/RX
   ESP32, RX Nextion depuis GPIO17/TX ESP32, avec une masse commune.
4. Choisir `hmi/nextion/transport=remote` côté Flow.io et redémarrer le S3.
   Mettre les deux appareils sur le même réseau. Le client distant
   diffuse `Hello`, puis établit le lien avec le contrôleur sur UDP/42110.
5. Laisser le token UDP vide des deux côtés pour l'appairage par défaut. Si un
   token est activé dans `hmi/nextion/token` côté Flow.io, Remote Display doit recevoir le même
   token dans `fcd/udp/token` via sa configuration persistante.

Le portail captif configure le Wi-Fi et permet les mises à jour ESP32 et
Nextion. La section **Appairage Flow.io / Nextion UDP** permet maintenant de
configurer le token dans `fcd/udp/token` sans l'exposer via l'API :
seul son état configuré/non configuré est affiché. La configuration par
défaut, avec token vide, permet l'appairage sans étape supplémentaire.

En mode point d'accès, la page permet aussi de téléverser un firmware ESP32
`.bin`. L'image est écrite par blocs dans le slot OTA inactif et vérifiée avant
le redémarrage. La table de partitions comprend deux slots OTA de 1,5 Mio.
Les appareils encore dotés de l'ancienne table à slot unique doivent recevoir
une première installation complète par USB/série avant d'accepter une mise à
jour OTA depuis la page web.

## Contrat UDP

Le format, les contrôles et le transport fiable sont définis dans
[`shared/hmi/`](../shared/hmi/README.md) ; `src/Core/Hmi/HmiUdpProtocol.h`
est un adaptateur. Le client distant gère découverte, `Welcome`,
keepalive, ACK/retransmission, rendu de l'écran d'accueil et du menu de
configuration, événements tactiles et synchronisation RTC. Les messages sont
binaires compacts et ne transportent pas de JSON.

La documentation d'intégration du firmware Flow.io est disponible dans
`docs/remote-display-udp.md`.

## Mise à jour TFT

Le moteur commun transfère le TFT à 460 800 bauds et restaure 115 200 bauds ;
la commande de secours à 9 600 bauds ne change pas le débit de transfert.
Depuis Flow.io, le RemoteDisplay appairé télécharge directement le TFT
HTTP en deux passes et confirme les ACK UART. Voir [OTA et validation physique](../docs/integration/nextion-ota.md).

## Synchronisation avec Flow.io-Waveshare

La navigation ConfigStore et ses chemins virtuels sont définis **uniquement dans Flow.io**. Ce firmware distant reçoit les vues HMI par UDP et renvoie les actions de l'écran Nextion ; il n'embarque pas de copie des alias. Après toute évolution du pilote partagé, vérifier les deux cibles et le [contrat UART/UDP](docs/remote-display-udp.md). Depuis la racine, exécuter `python NextionRemoteDisplay/scripts/tests/test_nextion_udp_menu_compat.py` puis compiler séquentiellement `pio run -e Flowio-waveshare-esp32-s3` et `pio run -e NextionRemoteDisplay`.
