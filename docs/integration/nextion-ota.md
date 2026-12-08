# Mise à jour TFT Nextion — UART local et RemoteDisplay

Cette page décrit le fonctionnement actuel commun aux deux ESP32. Elle
concerne uniquement le firmware **TFT de l'écran**, pas le firmware ESP32
ni le SPIFFS. Pour les sources HMI et leur fabrication, voir
[la procédure officielle](../../nextion/PROCEDURE_FABRICATION_HMI_TFT.md).

## Transport et sélection du fichier

Le choix persistant `hmi/nextion/transport` est appliqué au démarrage :
`local` (défaut), `remote` ou `none`. Aucun basculement automatique
vers l'autre transport. Voir [sélection du transport](../hmi-nextion-boot-transport.md).

L'interface Mises à jour de Flow.io affiche un seul composant Nextion.
Le manifeste et les artefacts sont servis ensemble dans le répertoire HTTP
défini par `flow.io/system/fwupdate` (`update_host`, `update_path`).
La sélection normale utilise le modèle physique et sa clé
`display_compatibility`. En cas d'identité inconnue, une récupération
explicite peut sélectionner un modèle du manifeste ; une identité physique
à nouveau disponible et incompatible entraîne un refus. En mode distant,
le RemoteDisplay doit être appairé et en ligne. Ne jamais renommer un TFT
d'un autre modèle pour contourner ces vérifications.

| Taille | Clé de compatibilité | TFT publié (version 7.0.0) |
| --- | --- | --- |
| 3,5″ | `NX4832K035_011` | `FlowIO_Nextion_NX4832K035_011-7.0.0.tft` |
| 5″ | `NX8048P050_011` | `FlowIO_Nextion_NX8048P050_011-7.0.0.tft` |
| 7″ | `NX8048P070_011` | `FlowIO_Nextion_NX8048P070_011-7.0.0.tft` |

## Architecture de la mise à jour

```mermaid
flowchart TD
    A["Page Mises à jour Flow.io"] --> B{"Transport actif"}
    B -->|local| C["S3 : téléchargement HTTP et vérification PSRAM"]
    B -->|remote| D["S3 : commande au RemoteDisplay appairé"]
    D --> E["ESP32 distant : HTTP en deux passes"]
    C --> F["Session TFT commune"]
    E --> F
    F --> G["UART de l'écran actif"]
```

- **Local** : les données du fichier complet sont mises en PSRAM et
  contrôlées en taille et SHA-256 avant le transfert série.
- **RemoteDisplay**, sans PSRAM : le S3 transmet les métadonnées validées au
  pair UDP via HTTP. Le pair télécharge directement depuis le serveur de
  release, vérifie taille et SHA-256 à la première passe puis relit le flux
  à la seconde passe pour programmer son UART. Le second SHA-256 est aussi
  contrôlé : une divergence après écriture est explicitement signalée.
  Ni le navigateur, ni le S3, ni les datagrammes UDP ne relaient les octets
  du TFT. Le S3 reçoit les états réels dans la réponse HTTP de la commande ;
  le navigateur lit l'état du S3, sans polling HTTP vers le RemoteDisplay.
- **Commun** : `shared/hmi/NextionTftUpload.h` gère la session UART,
  les blocs de 4 096 octets, les ACK, la longueur exacte et les diagnostics.
  `NextionBaudDiscovery.h` gère la détection du débit de commande ;
  `shared/core/OtaSha256*.h` fournit les primitives SHA-256.
  L'acquisition du fichier, la mémoire et l'orchestration restent propres
  à chaque cible. Voir [sources HMI partagées](../../shared/hmi/README.md).

## Débits UART et confirmation

| Phase | Flow.io local | RemoteDisplay |
| --- | ---: | ---: |
| Communication normale | 115 200 bauds | 115 200 bauds |
| Transfert TFT | 460 800 bauds | 460 800 bauds |
| Tentative de commande de secours | 9 600 bauds | 9 600 bauds |
| Retour au débit normal | 115 200 bauds | 115 200 bauds |

La vitesse de transfert est imposée par la même constante
`NextionTftUpload::UploadBaud`, pas par un réglage de carte.
La commande initiale `whmi-wri` est envoyée au débit de commande détecté,
avec une tentative de secours à 9 600 bauds si nécessaire. Les données
sont envoyées à 460 800 bauds uniquement après l'ACK initial `0x05`.
Chaque bloc et le dernier bloc partiel doivent être acquittés ; l'ACK final
confirme la réception des données. Le pilote restaure ensuite le débit
normal et attend le message de démarrage `0x88 FF FF FF` de l'écran.
Une mise à jour TFT ne nécessite pas de redémarrer l'ESP32 pour être validée.
La vitesse série brute est quatre fois celle de l'ancien transfert local,
sans garantie d'un gain total de durée identique.

## Validation — 8 décembre 2026

Référence technique : commit
[`92f7895e`](https://github.com/stephdust/Flow.io-Waveshare/commit/92f7895e4ff2128ee6e813ebf6af885565f4a700)
sur `dev` (débit commun). Le mainteneur a confirmé les essais physiques
suivants, deux mises à jour successives dans chacune des configurations :

| Modèle | UART local | RemoteDisplay | Bilan physique |
| --- | --- | --- | --- |
| NX4832K035 (3,5″) | 2/2 OK | 2/2 OK | Validé |
| NX8048P050 (5″) | Non testé | Non testé | Matériel indisponible |
| NX8048P070 (7″) | 2/2 OK | 2/2 OK | Validé |
| Total | 4/4 OK | 4/4 OK | 8/8 OK |

Le mainteneur a accepté la clôture du chantier avec cette couverture physique.
Le 5″ utilise le même moteur ; sa taille de TFT est couverte par les simulations,
mais cela ne constitue pas une validation sur un écran 5″ réel.

Contrôles logiciels exécutés sur la référence technique : 91 scénarios UART
(84 succès attendus et 7 échecs attendus), 16 scénarios de session et essai de
l'adaptateur local réel sur UART simulé aux débits de commande 115 200 et
9 600 ; tests de veille, identité, récupération et écran OTA ; compilation
réussie des deux firmwares ESP32, sans augmentation de RAM.

Pour une modification du moteur partagé (et non une modification de
documentation), exécuter les tests de
[`nextion-shared-driver-check.yml`](../../.github/workflows/nextion-shared-driver-check.yml)
et compiler séquentiellement les deux cibles :

```bash
pio run -e Flowio-waveshare-esp32-s3
pio run -e NextionRemoteDisplay
```

Un changement C++ seul ne nécessite pas de reconstruire les HMI/TFT.
Une modification documentaire seule ne nécessite aucune compilation ni OTA.
