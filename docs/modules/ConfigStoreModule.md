# ConfigStoreModule (`moduleId: config`)

## Rôle

Expose l'instance globale de `ConfigStore` dans le `ServiceRegistry` sous `ServiceId::ConfigStore`.

Le contrat exposé couvre les opérations JSON (`applyJson`, exports, inventaire des modules) ainsi que certaines opérations de stockage runtime (`readRuntimeBlob`, `writeRuntimeBlob`, `eraseKey`).

Le module possède une tâche `cfg.persist` sur le cœur 0 pour les écritures
asynchrones. Sa pile de 3 584 octets reste en RAM interne pendant les
opérations NVS.

## Dépendances

- `loghub`

## Services exposés

- `config` (`ServiceId::ConfigStore`) -> `ConfigStoreService`
  - `applyJson`
  - `toJson`
  - `toJsonModule`
  - `listModules`
  - `erase`
  - `readRuntimeBlob`
  - `writeRuntimeBlob`
  - `eraseKey`

## Services consommés

- `loghub` (log d'initialisation)

## Config / NVS

Ne déclare pas ses propres variables.

Il enregistre l'instance globale `ConfigStore` comme service partagé pour les autres modules.

La lecture offerte par le service reste aujourd'hui orientée export global ou export de module complet. Cette forme est pertinente pour l'inspection, les endpoints de supervision et les snapshots de configuration, sans être une API dédiée à la lecture unitaire fine.

Dans l'état actuel du code, les consommateurs devraient privilégier `ConfigStoreService`. Certains chemins gardent toutefois un accès direct à `ConfigStore` quand ils ont besoin d'un comportement non porté par le service, par exemple `toJsonModule(..., maskSecrets)` avec contrôle explicite du masquage des secrets.

## EventBus / DataStore / MQTT

Directement: aucun.

Indirectement via `ConfigStore`:
- un `applyJson` qui modifie une variable persistante publie `EventId::ConfigChanged`
- utilisé par `MQTTModule` pour `cfg/set`

## Utilisation dans le firmware

Exemple d'application d'un patch:

```cpp
#include "Core/ServiceId.h"

const ConfigStoreService* cfg = services.get<ConfigStoreService>(ServiceId::ConfigStore);
if (cfg) cfg->applyJson(cfg->ctx, "{\"poollogic/modes\":{\"auto_mode\":true}}");
```

### Présentation des branches IO

Sur le Web, les entrées Axx regroupent le nom, la précision et l’unité, puis les deux ports avec leurs coefficients C0 et C1. Un port déconnecté (0 ou 65535) rend ses coefficients indisponibles sans les effacer. Les entrées Ixx regroupent le nom, les ports et la polarité, puis le mode et les champs applicables. Le mode État masque le comptage. Le débit instantané affiche son unité et masque la remise à zéro.

Chaque Dxx utilise le numéro de slot logique de PoolLogic / Devices. Le Web place PoolLogic avant Paramètres spécifiques. Toutes les fonctions affectées sont présentées. Une sortie sans affectation conserve ses autres sections.

| Clé dans poollogic/devices | Branche partagée |
| --- | --- |
| dis_pump_slot | poollogic/chlorine |
| fill_slot | poollogic/refill |
| filtr_slot | poollogic/filtration |
| heater_slot | poollogic/heater |
| ph_pump_slot | poollogic/ph |
| robot_slot | poollogic/robot |
| swg_slot | poollogic/swg |

Les champs conservent leur branche et leur clé de sauvegarde. Les onglets Web de même origine communiquent les changements de branche via BroadcastChannel lorsque disponible. Un brouillon en cours est préservé. La réouverture relit les affectations et les valeurs.

Nextion conserve sa liste paginée sans encart. Le firmware Flow.io construit les lignes à partir des mêmes branches et refuse une modification si le champ a changé de position depuis le dernier affichage. Les coefficients d’un port déconnecté et la description structurée du pilote restent en lecture seule. La configuration détaillée du pilote et les actions Web sur le cumul restent disponibles dans le navigateur.
