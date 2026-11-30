# Documentation technique de flow.io

Voir [Modes PoolLogic : Auto / Manu / Hiver](integration/poollogic-operating-modes.md).

Cette documentation s'adresse aux personnes qui installent le matériel, compilent le firmware, adaptent les raccordements ou interviennent sur le logiciel. La présentation fonctionnelle destinée aux utilisateurs reste disponible dans le [README principal](../README.md).

Le dépôt contient une seule cible matérielle et un seul environnement PlatformIO : `Flowio-waveshare-esp32-s3`.

## Démarrage rapide

Prérequis : [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
**6.2.0 ou supérieur**. La plateforme pioarduino `55.03.313` épinglée dans
`platformio.ini` exige un Core `>=6.2.0-0`.

Vérifier et mettre à jour le Core utilisé par les commandes ci-dessous :

```sh
~/.platformio/penv/bin/python -m pip install --upgrade 'platformio>=6.2,<7'
~/.platformio/penv/bin/pio --version
```

Si `pip show platformio` indique déjà 6.2.0 mais que `pio --version` affiche
encore 6.1.19, vérifier les distributions installées :

```sh
~/.platformio/penv/bin/python -m pip show platformio pioarduino-core pioarduino
```

Ces distributions fournissent le même module Python `platformio` ; elles ne
doivent pas cohabiter dans le même environnement. Pour réparer une installation
où l'ancien `pioarduino-core` a écrasé PlatformIO, retirer les deux distributions,
puis réinstaller un seul Core :

```sh
~/.platformio/penv/bin/python -m pip uninstall -y pioarduino-core platformio
~/.platformio/penv/bin/python -m pip install 'platformio==6.2.0'
~/.platformio/penv/bin/pio --version
~/.platformio/penv/bin/python -m pip check
```

La commande `pio --version` doit alors afficher `PlatformIO Core, version 6.2.0`.
Dans VS Code, utiliser une seule extension PlatformIO/pioarduino active pour ce
projet et vérifier que son terminal utilise le même Core.

Compiler le firmware :

```sh
~/.platformio/penv/bin/pio run -e Flowio-waveshare-esp32-s3
```

Téléverser le firmware et ouvrir le moniteur série :

```sh
~/.platformio/penv/bin/pio run -e Flowio-waveshare-esp32-s3 -t upload
~/.platformio/penv/bin/pio device monitor -b 115200
```

Les dépendances déclarées dans `platformio.ini` sont installées automatiquement par PlatformIO. Les identifiants Wi-Fi et MQTT ne sont pas inscrits dans le code source : ils sont renseignés lors du provisioning ou depuis l'interface de configuration, puis conservés en NVS.

Le mot de passe par défaut du point d'accès de provisioning Wi-Fi et du compte administrateur de l'interface web est `flowio1234`. Il doit être changé à la première connexion; voir [Identifiants par défaut](integration/mise-en-service.md#8-identifiants-par-défaut).

## Mesures de performance à la compilation

Les chronométrages de diagnostic sont désactivés par défaut. Pour les activer,
remplacer `-D FLOW_PERFORMANCE_DIAGNOSTICS=0` par
`-D FLOW_PERFORMANCE_DIAGNOSTICS=1` dans les `build_flags` de `platformio.ini`,
puis recompiler le firmware. La valeur par défaut du code est également `0`
si la directive est absente.

Cette option couvre les durées des cycles de tâches, retards de réveil,
relevés CPU pendant les attentes, chronométrages DS18B20, lectures de pile,
captures SDK, latences EventBus, MQTT, HTTP, boucles Modbus TCP et durées
des phases de mise à jour OTA.
À `0`, les tampons de traces de réveil et CPU ne sont pas alloués et les
lectures CPU avant/après les attentes sont supprimées.
Les mesures de pile libre, compteurs de pertes et surveillances mémoire/web
restent actifs, ainsi que les temporisations fonctionnelles des protocoles.
Les champs temporels optionnels des snapshots restent à zéro sans profilage.

`EVENTBUS_PROFILE` permet encore de désactiver le détail des handlers et du
dispatch lorsque le profilage global est activé. `FLOW_WEB_HEAP_FORENSICS`
reste une option supplémentaire, qui nécessite aussi le profilage global.
Les diagnostics mémoire `FLOW_MEMORY_DIAGNOSTICS` conservent leur option dédiée.

## Parcours recommandé

### Installer et raccorder

- [Construire et assembler le matériel flow.io](hardware/README.md)
- [Nomenclature complète et fichiers BOM](hardware/bill-of-materials.md)
- [Mise en service du profil Waveshare](integration/mise-en-service.md)
- [Cartographie complète des entrées, sorties et raccordements](core/waveshare-io-map.md)
- [Protocole entre l'ESP32 et l'écran Nextion](integration/nextion-esp-protocol.md)

### Comprendre le dépôt et l'architecture

- [Structure du dépôt et responsabilités des répertoires](core/repository-structure.md)
- [Architecture générale](core/architecture.md)
- [Profils, carte, domaine et bootstrap](core/profiles-board-domain-app.md)
- [Services Core](core/services.md)
- [Modèle ConfigStore, DataStore, EventBus et MQTT](core/data-event-model.md)
- [Exposition des données dans l'interface Runtime UI](core/runtime-ui-exposure.md)
- [Chargement modulaire des ressources web](core/webinterface-assets-modular.md)
- [Releases A/B et packages d’upgrade](core/release-upgrade-ab.md)
- [Logique métier de la piscine](integration/flowio-poollogic-business.md)

### Intégrer et diagnostiquer

- [Topologie et conventions MQTT](core/mqtt-topics.md)
- [Intégrer un équipement RS485 / Modbus RTU](modules/ModbusMaster.md)
- [Définir une pompe à vitesse variable Modbus](modules/PoolActuators.md)
- [Matrice de qualité des modules](core/module-quality-gates.md)
- [Historique de la spécialisation Waveshare](../MIGRATION.md)

## Repères d'architecture

Le démarrage suit une chaîne volontairement explicite :

```text
src/main.cpp
  -> App::Bootstrap
  -> profil Waveshare
  -> description de la carte et domaine Pool
  -> enregistrement des modules et des services
  -> boucle d'exécution
```

Les responsabilités sont séparées en quatre niveaux :

| Niveau | Responsabilité | Emplacement principal |
|---|---|---|
| Carte | broches, bus, périphériques et capacités statiques | `src/Board/` |
| Domaine | rôles et comportements propres à la piscine | `src/Domain/Pool/` |
| Profil | assemblage matériel/logiciel de la cible Waveshare | `src/Profiles/Waveshare/` |
| Modules | fonctions autonomes exposées par services et événements | `src/Modules/` |

La chaîne d'affectation des entrées et sorties est :

```text
domain_slot (fonction piscine) -> io_slot (point logique) -> binding_port (ressource physique)
```

La [cartographie IO](core/waveshare-io-map.md) contient les valeurs par défaut et les ressources réservées.

## Référence par module

### Infrastructure et stockage

- [LogHubModule](modules/LogHubModule.md)
- [LogDispatcherModule](modules/LogDispatcherModule.md)
- [LogSerialSinkModule](modules/LogSerialSinkModule.md)
- [LogAlarmSinkModule](modules/LogAlarmSinkModule.md)
- [EventBusModule](modules/EventBusModule.md)
- [ConfigStoreModule](modules/ConfigStoreModule.md)
- [DataStoreModule](modules/DataStoreModule.md)
- [CommandModule](modules/CommandModule.md)
- [SystemModule](modules/SystemModule.md)
- [SystemMonitorModule](modules/SystemMonitorModule.md)

### Réseau, temps et interfaces

- [WifiModule](modules/WifiModule.md)
- [TimeModule](modules/TimeModule.md)
- [MQTTModule](modules/MQTTModule.md)
- [HAModule](modules/HAModule.md)
- [HMIModule](modules/HMIModule.md)

### Piscine et entrées/sorties

- [AlarmModule](modules/AlarmModule.md)
- [IOModule](modules/IOModule.md)
- [Maître RS485 / Modbus RTU](modules/ModbusMaster.md)
- [Pilotage des équipements](modules/PoolActuators.md)
- [PoolLogicModule](modules/PoolLogicModule.md)
- [PoolDeviceModule](modules/PoolDeviceModule.md)
- [PoolHistoryModule](modules/PoolHistoryModule.md)
- [AiInsightModule](modules/AiInsightModule.md)

La [matrice de qualité](core/module-quality-gates.md) complète ces fiches pour les modules d'infrastructure qui ne disposent pas encore d'une page dédiée.

## Fichiers générés

La compilation prépare automatiquement les métadonnées de configuration, le manifeste Runtime UI, les ressources SPIFFS et les binaires exportés. Les sorties de `.pio/`, `data/wc/` et `binary/` ne constituent pas la source de référence : leurs générateurs sont dans `scripts/` et leurs entrées versionnées se trouvent notamment dans les dossiers `text/` des modules et dans `data/webinterface/`.

Avant de modifier directement un fichier généré, consulter la [structure du dépôt](core/repository-structure.md) pour identifier sa source.
