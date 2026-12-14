# Suivi — Résilience du ModuleManager

Dernière mise à jour : 2026-12-14.
État : EN ATTENTE — 0/8 étapes d'implémentation réalisées.
Branche de travail envisagée : feature/module-manager-resilient-boot (à créer à la reprise).

## Objectif et contexte

Éviter qu'une défaillance isolable d'un module empêche le démarrage de Flow.io, sans compromettre la sécurité des équipements physiques.

Incident de référence : sur flash vierge, Modbus TCP Server exigeait HA alors que HA n'était pas enregistré lorsque MQTT était désactivé. buildInitOrder échouait. Le correctif conditionne cette dépendance et conserve la publication HA lorsqu'elle est activée.

Références dev :
- 0cae0a55dc81e7c0fa3f19f02fda106a33c77c5f : correctif de démarrage.
- b6f44ed6c9fd590fd8bcb31b310da33d50f3ce0e : correctif d'import ConfigStore.

## Décisions validées et contraintes

- Chantier indépendant, sur branche dédiée, fusion dev après validation.
- Mutualiser dans le cœur de Flow.io ; ne pas masquer les erreurs.
- Préserver les performances normales, limiter RAM/PSRAM, préserver OTA et ConfigStore.
- Priorité absolue à la sécurité physique ; aucune économie de tokens au détriment des contrôles.
- Analyse incrémentale par défaut, réutilisation des analyses précédentes, prise en compte des derniers commits ; aucune réanalyse complète sans justification.
- Un audit initial, cartographie automatisée des dépendances si possible, contrat technique unique, tests automatisés et compilation ciblée.
- Maintenir ce document à chaque étape : décisions, fichiers/commits, résultats des tests, blocages et prochaine action.

## Conception proposée — à valider avant implémentation

Trois classes de modules : critiques, essentiels, optionnels. La classification exacte et les états sûrs des équipements restent à valider.
Trois modes : normal, dégradé (fonctions indépendantes et sûres), secours (équipements en état sûr, diagnostic et réparation lorsque possible).
Ne pas ignorer globalement les dépendances manquantes ; distinguer dépendances obligatoires et optionnelles, propager les échecs obligatoires et traiter les cycles. Ne pas promettre la disponibilité réseau/OTA si leurs propres prérequis sont défaillants.

## Plan de travail

| Étape | Travail | État |
|---|---|---|
| 1 | Audit ModuleManager : graphe, initialisation, démarrage, tâches, points de blocage | À faire |
| 2 | Classification des modules et validation utilisateur | À faire |
| 3 | Contrat des dépendances obligatoires/optionnelles, détection des absences et cycles | À faire |
| 4 | Isolation des modules défaillants et propagation aux dépendants obligatoires | À faire |
| 5 | États sûrs des relais, pompes, doseuses, chauffage, électrolyseur ; validation des règles | À faire |
| 6 | Modes dégradé/secours ; maintien réseau, Web, logs, ConfigStore et OTA si sûr et possible | À faire |
| 7 | Diagnostic par module : état, cause, dépendances, conséquences | À faire |
| 8 | Tests automatisés, validation matérielle, CI et documentation | À faire |

Lots : 1 = étapes 1–2 et conception ; 2 = étapes 3–4 ; 3 = étapes 5–6 ; 4 = étapes 7–8.

## Tests

Baseline dev déclarée validée par l'utilisateur le 2026-12-14 :
- [x] Installation sur flash vierge et démarrage
- [x] Démarrage sans MQTT/HA
- [x] Interface Web
- [x] OTA firmware + SPIFFS
- [x] Import ConfigStore (sauvegarde avec 64 cartes)
- [x] Persistance après redémarrage
- [x] Publication Modbus TCP vers HA

Ces résultats concernent les correctifs existants, pas le futur chantier.

Tests à concevoir et exécuter pour le chantier :
- [ ] Dépendance obligatoire absente, optionnelle absente, cycle
- [ ] Échec d'initialisation/démarrage/création de tâche et propagation
- [ ] Isolation d'un module optionnel et fonctionnement des modules indépendants
- [ ] Défaillance critique, état sûr des équipements, absence de commande dangereuse
- [ ] Modes normal/dégradé/secours, diagnostic et réparation OTA si disponible
- [ ] Régression des sept tests baseline, mesure RAM/PSRAM et performances
- [ ] Validation matérielle et accord utilisateur avant fusion dev

## Journal et reprise

2026-12-14 : conception initiale et plan acceptés pour un chantier ultérieur ; aucun code du chantier implémenté. Pause jusqu'au renouvellement des crédits.
Prochaine action : sur demande explicite de reprise, vérifier les derniers commits dev, créer la branche dédiée et effectuer l'audit initial ciblé. Présenter la cartographie et la classification pour validation avant implémentation.
Aucun travail automatique ou workflow lancé par ce document.
