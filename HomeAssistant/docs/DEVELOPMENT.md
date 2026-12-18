# Développement

Node.js 24 via .nvmrc. Utiliser nvm install, nvm use, npm ci, npm test et npm run build. Pour Chromium : npx playwright install chromium puis npm run test:e2e. Le lockfile versionné garantit l'installation des versions résolues ; après une modification volontaire des dépendances, le régénérer et le revoir avec le workflow manuel avant de fusionner.

Les captures du README (`docs/flowio-card.png` et `docs/flowio-card-dark.png`) montrent la carte unique de la démo (`demo/cards.html?c=2`, thèmes clair et sombre). Elles ne sont plus vérifiées automatiquement : les régénérer à la main après un changement visuel.

La carte unique `flowio-card` accepte `title`, `controller`, `design`, `columns` et `sections` (voir `examples/pool.yaml`). Les suffixes firmware et rôles métier sont centralisés dans src/entities.ts. Les historiques conservent leur format controller (optionnel) + measurements.

Le traitement annoncé n'est qu'une information facultative. Ne pas réintroduire de masquage ou de verrou de commande par reconnaissance de son libellé. Les actions exigent un équipement sélectionné, une entité on/off disponible et la confirmation de démarrage sensible ; l'autorisation opérationnelle reste dans Flow.io. Aucune commande n'est exécutée par les tests ou la démo sur du matériel réel.

Lancer npm run demo puis ouvrir http://127.0.0.1:4173/demo/. Les états fictifs et le journal de commandes permettent de contrôler que modifier l'état de traitement ne change pas les sélections affichées. Les composants graphiques et sélecteurs HA réels ne sont pas reproduits par les tests.

Après réussite de check et publish-dist, installer le bundle main actualisé et remplacer les anciennes configurations, sans attendre de migration. Les releases existantes restent inchangées ; une nouvelle beta doit être publiée pour distribuer le nouveau format par release. Les clics de commande dans une vraie instance peuvent actionner la piscine : commencer par vérifier préfixe, entités et slots sans commander d'équipement. Le firmware n'est pas modifié.
