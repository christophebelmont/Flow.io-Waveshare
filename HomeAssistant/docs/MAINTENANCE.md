# Maintenance : alarmes et forçage

La fenêtre Maintenance de la carte principale regroupe deux fonctions, toutes deux passées par Home Assistant (aucun accès MQTT direct).

## Évaluation des alarmes

La section Alarmes pilote l’interrupteur natif `switch.<instance>_alm_enabled`, exposé par le firmware (module d’alarmes, entité de configuration « Alarm Evaluation Enabled »). L’état affiché est celui de l’entité ; la commande utilise `switch.turn_on` / `switch.turn_off`.

- L’interrupteur reste bloqué tant que l’état est inconnu ou qu’une commande est en cours.
- Désactivation et réactivation demandent confirmation. La désactivation suspend l’évaluation ; elle n’acquitte pas les alarmes mémorisées et ne garantit pas la levée des interlocks. Réactiver après maintenance.
- L’état ne change qu’au retour de configuration du firmware : l’interface n’affiche pas d’état optimiste.
- Si l’entité est introuvable pour l’instance choisie, un avertissement s’affiche ; le forçage reste utilisable.

## Forçage temporaire

Voir [DISPLAY.md](DISPLAY.md) : entités `select.<instance>_pdm_ovr_target`, `number.<instance>_pdm_ovr_min`, `sensor.<instance>_pdm_ovr_state` et `button.<instance>_pdm_ovr_{on,off,release}`.

## Prérequis

L’intégration MQTT de Home Assistant doit avoir découvert l’appareil Flow.io. Aucun compte administrateur ni droit de publication MQTT n’est requis par les cartes.
