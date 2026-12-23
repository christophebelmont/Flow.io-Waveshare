# Arbre des causes d'arrêt de PoolLogic

But : donner à l'utilisateur la cause d'origine, jamais « le mode Auto ». Établi par lecture du code de
`src/Modules/PoolLogicModule`. PoolLogic n'est pas modifié : ses états sont lus par `PoolDeviceRefusal.cpp`.

## Ordre de recherche

1. **Contrôleur** : démarrage non terminé, puis changement de mode ou de réglage en cours.
2. **Protection** : alarme de pression, cuve basse, sonde absente, eau trop froide, limite journalière, défaut.
3. **Équipement requis** : s'il est arrêté ou bloqué, recommencer l'arbre pour lui jusqu'à la première cause.
4. **Programme** : horaire, délai de circulation, consigne atteinte, pause.
5. Sinon : « aucun obstacle, démarrage automatique en attente ».

```mermaid
flowchart TD
  A[Commande refusée] --> B{Contrôleur prêt ?}
  B -- non --> B1[Démarrage ou changement en cours]
  B -- oui --> C{Protection active ?}
  C -- oui --> C1[Pression, cuve, sonde, limite ou défaut]
  C -- non --> D{Équipement requis en marche ?}
  D -- non --> D1[Reprendre l'arbre pour cet équipement]
  D1 --> C
  D -- oui --> E{Le programme attend-il ?}
  E -- oui --> E1[Horaire, délai, consigne atteinte ou pause]
  E -- non --> F[Aucun obstacle : démarrage en attente]
```

Exception : le chauffage et l'oxygène actif lancent eux-mêmes la filtration. Filtration arrêtée, le message donne
donc ce qu'ils attendent (prochaine mesure, aucune dose due) et non l'arrêt de la filtration.

## Effets en cascade

```text
Alarme de pression (mémorisée jusqu'à sa réinitialisation)
└─ Filtration arrêtée
   ├─ Robot, chauffage, électrolyseur, pompe pH, pompe de désinfection : arrêtés
   └─ Délais de circulation remis à zéro : pH/chlore, électrolyseur, robot, mesure du chauffage
Le remplissage n'en dépend pas.
```

## Par équipement (automatique)

| Équipement | Ne démarre pas parce que | Ne s'arrête pas parce que | Source |
|---|---|---|---|
| Filtration | alarme pression ; hors plage | plage en cours ; antigel ou froid ; chauffage ou traitement en marche ; mesure d'eau ; dose d'oxygène | alarmes, `filtr_start_clc`/`filtr_stop_clc`, `heat_assist`, `disinfection` |
| Chauffage | température absente ou trop ancienne ; attente ou mesure en cours ; 5 min de circulation ; eau au-dessus du seuil ; consigne invalide | chauffe en cours | `heat_assist` (`ri`, `prm`, `irm`) |
| Pompe pH | cuve ; sonde ; `dly_pid_min` ; consigne atteinte ; écart trop faible ; pause entre injections | injection en cours | `ph` (`en`, `on`, `we`, `w`) |
| Pompe chlore/brome | idem avec l'ORP | injection en cours | `orp` |
| Pompe oxygène actif | aucune dose due ; heure ; cuve ; débit non réglé ; circulation ; dose nulle | cycle en cours | `disinfection` (`o2.block_s`, `o2.pending_ml`) |
| Électrolyseur | eau trop froide ; `dly_electro_min` ; ORP au-dessus de 90 % de la consigne | cycle en cours | configuration, sondes |
| Robot | heure ; jour non coché ; `robot_delay_min` ; nettoyage déjà fait | nettoyage en cours | configuration |
| Remplissage | niveau suffisant ; capteur absent ; durée maximale | niveau bas | capteur, configuration |

En Hiver, seule la filtration est commandée : les autres équipements restent à l'arrêt pour l'hivernage.

## Déduit, car non publié par PoolLogic

À adapter si `PoolLogicControl.cpp` change : 5 min de circulation et 0,3 °C pour le chauffage, 90 % de la consigne
ORP pour l'électrolyseur, nettoyage du jour déjà fait, durée maximale de remplissage.
