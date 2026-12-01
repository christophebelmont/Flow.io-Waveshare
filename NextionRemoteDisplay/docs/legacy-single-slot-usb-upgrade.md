# RemoteDisplay 0.7.1 — migration depuis une partition unique

Le tout premier firmware RemoteDisplay `0.7.1` (historique GitHub
`dd39c1e`, 4 novembre 2026) n'a **aucune route HTTP permettant d'écrire
un firmware**. Il utilise un unique emplacement applicatif `app0`
(`0x10000`, taille `0x200000`), un SPIFFS distinct et une partition NVS.

**Il est impossible d'activer une mise à jour OTA dans ce firmware déjà
installé par une simple modification de Flow.io ou du nouveau firmware.**
Le nouveau firmware ne peut pas être exécuté sur l'ancien pour ajouter ce
qui manque. Cela concerne uniquement ce premier build à partition unique ;
la version 0.7.1 ultérieure avec deux emplacements OTA est prise en charge
par le relais OTA de Flow.io.

## Solution avec conservation de la partition unique

Ce dépôt fournit un utilitaire USB sécurisé qui contrôle d'abord que le
matériel utilise exactement l'ancienne table à un seul emplacement, puis :

1. sauvegarde la table de partitions, la NVS et l'application initiale ;
2. réécrit **uniquement** l'application `app0` à l'adresse `0x10000` ;
3. relit le nouveau firmware et vérifie son SHA-256 ;
4. **ne modifie ni le bootloader ni la table de partitions ni la NVS ni le
   SPIFFS**.

Un accès USB/série physique à l'ESP32 est indispensable. Le matériel
reste avec une partition applicative unique ; les prochaines mises à jour
de cette variante devront donc également être réalisées par USB.

### Commandes

Depuis la racine du dépôt, sur la branche
`feature/nextion-remote-display-integration` :

```bash
pio run -e NextionRemoteDisplay
python scripts/flash_remote_legacy_single_slot.py --dry-run
python scripts/flash_remote_legacy_single_slot.py --port COM6
python scripts/flash_remote_legacy_single_slot.py --port COM6 --yes
```

Sous Linux, remplacer `COM6` par `/dev/ttyUSB0` (ou le port réel).
La commande sans `--yes` lit les partitions et crée les sauvegardes,
mais ne programme pas l'application. Le fichier utilisé est
`.pio/build/NextionRemoteDisplay/firmware.bin`.

Le module Python `esptool` doit être présent dans le Python utilisé
(`python -m pip install esptool` si nécessaire). Utiliser un débit plus
lent en cas d'erreurs série, par exemple `--baud 115200`.

**Important :** les sauvegardes sous `.pio/remote-single-slot-backups`
peuvent contenir des identifiants Wi-Fi ; elles ne doivent pas être
publiées. Une perte d'alimentation pendant l'écriture d'un firmware sur
une partition unique implique de récupérer l'appareil par USB.

Le numéro `2026.12.1` sera visible après redémarrage si le bon
`firmware.bin` a été compilé. La conservation des octets NVS ne garantit
pas que toutes les anciennes configurations soient interprétées à
l'identique par le nouveau firmware : contrôler les paramètres au
premier redémarrage.
