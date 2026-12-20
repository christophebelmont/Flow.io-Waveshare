# Flow.io Home Assistant Cards 2026.12.15

Version de développement : pas encore validée dans une installation Home Assistant réelle.

- Détection automatique des instances Flow.io par le registre Home Assistant, plusieurs instances possibles ; sélecteur d'instance `controller` dans les éditeurs.
- Suppression du préfixe `entity_prefix` : aucune valeur par défaut, aucun nom d'instance en dur.
- Plus aucun accès MQTT direct ; évaluation des alarmes via l'interrupteur natif `switch.<instance>_alm_enabled` (firmware).
- Cartes Polytropic et AquaGem intégrées.
- Version alignée sur celle du firmware ; construction indépendante via `pio run -e homeassistant`.
