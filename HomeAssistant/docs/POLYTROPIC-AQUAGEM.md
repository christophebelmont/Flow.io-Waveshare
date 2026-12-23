# PAC Polytropic et pompe AquaGem : cartes Home Assistant

Deux blocs de la carte unique `flowio-card`, suivant le style des cartes Flow.io existantes (en-tête, couleurs du thème, composants natifs Home Assistant, présentation compacte). Ils lisent exclusivement l'état des entités Home Assistant déjà exposées par Flow.io. Ils ne font **aucune interrogation Modbus, aucun polling et aucun envoi MQTT direct**.

## PAC Polytropic

~~~yaml
type: custom:flowio-card
sections:
  - type: polytropic
    config:
      title: PAC Polytropic
      device_slot: 7
      power_entity: switch.unit_a_io_wat_htr
      setpoint_entity: number.unit_a_pd7_setpoint
~~~

La carte affiche, d'après la table Modbus RS485 Polytropic : le **mode de fonctionnement** (registre 1000, bits 0 à 3 : Standby, Auto, Cooling ou Heating avec Smart, Boost ou Eco), la **circulation d'eau** (mot 0, bit 3), le **dégivrage** (mot 3, bit 15), la consigne, les températures compresseur sortie et entrée, entrée et sortie d'eau, échangeur, extérieure et IPM, la **vitesse brute du ventilateur 1** en tr/min (jamais en %), la tension (V), le courant (A) et le **code défaut compresseur** (EA01 à EA19). L'interrupteur marche/arrêt de l'en-tête est une option (`show_switch`, affiché par défaut) ; l'état de la PAC s'affiche à côté. Le **mode de fonctionnement** se choisit dans une liste déroulante alimentée par `select.<instance>_pd7_mode` (libellés configurés dans le firmware, sans confirmation, le premier mode, Standby, arrête la PAC). Présentation compacte : rangée d'icônes d'état (mode, circulation d'eau, ventilateur avec sa vitesse brute, compresseur, dégivrage), cadran (centre : température réelle de l'eau = entrée d'eau ; arc et pastille orange : consigne, avec − et +) et blocs Eau, Extérieur, Compresseur (avec IPM), Échangeur et Électrique (tension, courant, code défaut). Le statut « En chauffe » requiert une fréquence compresseur positive et l'interrupteur chauffage ON. À défaut de télémétrie, la carte affiche « Marche demandée » et ne prétend jamais confirmer un démarrage physique.

## Pompe de filtration AquaGem

~~~yaml
type: custom:flowio-card
sections:
  - type: aquagem
    config:
      title: Pompe de filtration AquaGem
      device_slot: 0
      power_entity: switch.unit_a_io_flt_pmp
      setpoint_entity: number.unit_a_pd0_setpoint
      eco_rpm: 1200
      normal_rpm: 1800
      boost_rpm: 2700
~~~

Affiche séparément la vitesse **réelle** (métrique `observed` du slot) et la vitesse **demandée** (entité HA `number`). Le curseur et les boutons +/− servent à modifier la consigne, jamais à inférer la vitesse réelle. Le curseur n'envoie sa commande **qu'au relâchement**. Les trois profils Éco/Normal/Boost sont configurables dans l'éditeur. Leurs valeurs initiales sont des exemples, pas des limites matérielles.

## Identités vérifiées dans le catalogue de Flow.io

Pour l’instance détectée (`unit_a` dans cet exemple), les métriques de base ont l'adresse `176 + slot * 32 + offset`.

| Mesure | Slot 7 Polytropic | Slot 0 AquaGem |
|---|---|---|
| Fan1 (offset 29, tr/min) | `sensor.unit_a_data_429` | — |
| Température ambiante (22) | `sensor.unit_a_data_422` | — |
| Entrée eau (19) | `sensor.unit_a_data_419` | — |
| Sortie eau (20) | `sensor.unit_a_data_420` | — |
| Défaut compresseur (26, EA01 à EA19) | `sensor.unit_a_data_426` | — |
| Compresseur sortie (17) / entrée (18) | `sensor.unit_a_data_417` / `sensor.unit_a_data_418` | — |
| Échangeur (21) / IPM (23) | `sensor.unit_a_data_421` / `sensor.unit_a_data_423` | — |
| Tension (24, V) / Courant (25, A) | `sensor.unit_a_data_424` / `sensor.unit_a_data_425` | — |
| Mot de commande (27 = registre 1000, mode dans les bits 0 à 3) | `sensor.unit_a_data_427` | — |
| Circulation d'eau (10, booléen) | `binary_sensor.unit_a_data_186` | — |
| Dégivrage (16, booléen) | `binary_sensor.unit_a_data_192` | — |
| Vitesse observée (1) | — | `sensor.unit_a_data_177` |
| Fréquence compresseur (métrique étendue) | `sensor.unit_a_data_746` | — |

La température bassin vient de `sensor.unit_a_io_wat_tmp`. Les entités `number.unit_a_pd7_setpoint` et `number.unit_a_pd0_setpoint` sont créées par le driver RS485 lorsqu'un profil de consigne numérique est disponible. La présence effective de ces entités doit être vérifiée dans Home Assistant.

## Commandes et sécurités

- Marche/arrêt : `switch.turn_on` / `switch.turn_off`, sans confirmation.
- Consignes : `number.set_value` sans confirmation, avec bornes min/max imposées par l'entité HA.
- Les commandes sont désactivées en l'absence d'entité, de lecture de consigne ou de limites numériques.
- Une mesure `unknown`, `unavailable` ou non numérique apparaît comme **Indisponible**, jamais comme zéro.
- L'appel de service réussi n'atteste pas l'application physique. Les sécurités, interlocks, modes, le séquenceur RS485 et les délais AquaGem restent gérés par Flow.io.

## Développement et intégration

Les deux blocs sont des composants de la carte unique, importés par `src/flowio-cards.ts`. Le bundle HACS est construit ensuite via `npm ci`, `npm test`, `npm run build` et les tests Chromium de la CI. Aucun changement du firmware ESP32-S3 n'est nécessaire. Après validation de la branche et essai réel Home Assistant, fusionner via PR ; la publication de la distribution HACS reste une étape distincte.

## Pas de la vitesse AquaGem

Les boutons − / + et le curseur règlent la vitesse par pas de **50 tr/min** par défaut ; l'option `speed_step` (1 à 1000) modifie ce pas.

## Autres équipements RS485

Ces équipements s'affichent dans les mêmes sections de la carte unique Flow.io (`type: aquagem` ou `type: polytropic`) ; ajoutées seules dans un tableau de bord, ces cartes affichent un avis d'obsolescence.

- **Pompes Aquagem InverPro IP30S** : la section `aquagem` passe en **%** dès que l'entité consigne est en %. Le pas (5 %) vient alors de l'entité, et les préréglages sont `eco_percent` (40), `normal_percent` (60) et `boost_percent` (100). Pendant l'amorçage, la vitesse réelle peut dépasser 100 %.
- **Pompes Speck BADU VS et Emaux SPV/EPV** : section `aquagem`, en tr/min. Régler `eco_rpm`, `normal_rpm` et `boost_rpm` dans leur plage (600 à 3000 et 800 à 3400 tr/min).
- **PAC PHNIX et Fairland** : section `polytropic`. Le mode (chaud, froid, auto), le débit d'eau, le compresseur, le dégivrage, les températures et les défauts en clair sont lus dans le capteur `sensor.<instance>_pd<slot>_diagnostics`, sans activer la diffusion des données.

Pour toutes ces pompes, la puissance s'affiche si `sensor.<instance>_pd<slot>_power` existe.
