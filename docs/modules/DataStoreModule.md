# DataStoreModule (`moduleId: datastore`)

## Rôle

Expose l'instance partagée `DataStore` et la connecte à `EventBus`.

Type: module passif.

## Dépendances

- `eventbus`

## Services exposés

- `datastore` -> `DataStoreService` (`DataStore* store`)

## Services consommés

- `eventbus` pour `DataStore::setEventBus(...)`

## Config / NVS

Aucune variable `ConfigStore`.

## EventBus / DataStore

Le module ne publie pas directement d'événement.
Mais après wiring:
- toute écriture runtime via helpers `*Runtime.h` appelant `DataStore::notifyChanged` émet:
  - `DataChanged` (avec `DataKey`)

## MQTT

Aucune publication directe.
Les changements runtime passent par `DataChanged` et sont consommés par le cœur MQTT unifié (`MQTTModule` + `RuntimeProducer`).

## Diffusion des sorties et des équipements

Le catalogue décrit 893 références possibles. Seules les mesures déclarées par les pilotes sont proposées pour chaque équipement. Les identifiants historiques sont conservés. Les nouvelles mesures ont la diffusion HA et l’historisation désactivées par défaut. L’utilisation dans les interfaces et les formules se règle séparément.

- `d00` à `d15` donnent le dernier état logique appliqué à la sortie. Une sortie non initialisée reste indisponible. Ce signal ne prouve pas la marche du moteur.
- `pdXX.running` indique la marche observée, `desired` la demande et `forced` le forçage, y compris un arrêt forcé. Un retour RS485 absent ou périmé ne vaut pas OFF.
- `uptime_week_s`, `uptime_month_s` et `uptime_total_s` complètent la durée journalière, en secondes.
- `interlock_state`, `block` et `quality` reprennent les codes numériques PoolDevice. `driver_ready`, `driver_error` et `communication_degraded` sont des indicateurs booléens.

Les réponses Web partagent un plafond de 1 408 Kio en PSRAM avec une réserve de 512 Kio. Les mesures disponibles dépendent de la configuration et de la validité des échantillons.

Dans **Diffusion des données**, les mesures principales sont visibles dès l’ouverture. Les groupes sont triés de D00 à D15 avec le nom de la sortie. Chaque groupe rassemble les états et consignes, les durées, les mesures de cuve puis les diagnostics et la télémétrie. Un clic sur le titre déplie un équipement ou les mesures indisponibles. La recherche affiche les correspondances dans tous les groupes. Effacer la recherche restaure les groupes ouverts et conserve les modifications en cours.
