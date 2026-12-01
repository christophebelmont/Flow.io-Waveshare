# Sélection automatique Nextion au démarrage (Flow.io ESP32-S3)

## Choix du transport (une seule fois au boot)

1. Si les deux anciens réglages `hmi/nextion.enabled` et
   `hmi/nextion_udp.enabled` sont désactivés, aucun écran n'est utilisé.
2. Sinon, si l'UART HMI dispose de broches utilisables (sans conflit avec
   l'USB CDC natif), Flow.io ouvre cet UART et interroge le Nextion :
   trame `connect` avec identité matérielle reconnue ou version HMI lisible.
   Une réponse valide **privilégie toujours l'écran local**, même si un
   RemoteDisplay se trouve sur le réseau. Un affichage endormi reçoit une
   tentative de réveil et de relecture limitée au démarrage.
3. En l'absence de réponse du Nextion local, Flow.io libère l'UART et
   **sélectionne l'UDP distant**. Le serveur attend le `Hello`
   authentifié du RemoteDisplay et continuera de l'écouter quand le Wi-Fi
   démarrera. Un RemoteDisplay absent ne peut pas recevoir d'OTA ni
   présenter de fausse adresse IP.
4. Le choix local/UDP ne change **jamais à chaud**. Une perte/reprise Wi-Fi
   reconnecte uniquement le même transport UDP ; brancher ou débrancher
   un Nextion sur l'UART nécessite un redémarrage de Flow.io pour changer
   de transport.

Les anciens champs de configuration `enabled` sont conservés sans
migration NVS ; ils servent conjointement d'autorisation d'affichage.
Ils ne permettent plus de forcer la préférence local/distant. Après les
avoir modifiés, **redémarrer Flow.io** pour appliquer le nouveau choix.
En situation normale, laisser au moins un des deux activé.

Les méthodes HMI utilisées par la page OTA, MQTT et Home Assistant
renvoient le transport effectivement sélectionné, pas une préférence
configurée. Une présence UDP signifie un `Hello` accepté par Flow.io,
pas simplement une IP découverte. Le Nextion OTA cible donc soit le
matériel local, soit le Nextion derrière RemoteDisplay, jamais les deux.

## Essais recommandés

| État au démarrage | Transport choisi | Après le démarrage |
|---|---|---|
| Nextion UART local + RemoteDisplay | local UART | RemoteDisplay inactif pour les commandes/OTA |
| Nextion UART local seul | local UART | même transport |
| Pas de Nextion local + RemoteDisplay | UDP distant | appairage, contrôle et OTA via RemoteDisplay |
| Aucun écran, puis RemoteDisplay allumé | UDP distant | appairage lorsque le RemoteDisplay se manifeste |
| Nextion local présent après boot UDP | UDP distant | pas de bascule avant reboot |
| Perte de Wi-Fi après boot UDP | UDP distant | attente de la reconnexion, pas de bascule UART |
| Deux options d'affichage désactivées | désactivé | redémarrage requis pour réactiver |

Commande de vérification du choix logique :
`python scripts/tests/test_hmi_boot_autodetect.py`

Compilation : `pio run -e Flowio-waveshare-esp32-s3`, puis
`pio run -e NextionRemoteDisplay`. Le firmware RemoteDisplay ne change
pas de protocole et ne nécessite aucune adaptation pour cette sélection.
