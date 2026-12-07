# HMI Nextion — fiche d'exécution courte

Depuis la racine, utiliser le Python NXWright vérifié et
`nextion/scripts/hmi_reference.py` (ci-dessous **H**). La
[procédure officielle](PROCEDURE_FABRICATION_HMI_TFT.md) fait foi.

**Lectures IA** : utiliser cette fiche et les sorties compactes des commandes.
Ne pas lire intégralement les scripts en fabrication normale. En cas de besoin,
localiser la fonction concernée par recherche de symbole, puis lire uniquement
son corps et les dépendances nécessaires ; élargir si le diagnostic l'exige.
Ne pas relire les portions inchangées déjà connues. Cette règle limite les
lectures de l'IA, jamais l'exécution des scripts ni les contrôles obligatoires.

**Échanges et audits** : enchaîner les phases existantes sans récapitulatifs
redondants ; communiquer les décisions nécessaires, anomalies, blocages et le
résultat final. Conserver les validations utilisateur requises et les preuves.
Comparaison incrémentale par défaut : conserver les deux références Git et
les conclusions vérifiées ; actualiser les deux branches, examiner uniquement
les nouveaux commits, les fichiers modifiés et leurs dépendances, puis mettre
à jour le bilan existant. Aucune réanalyse complète sans justification technique
consignée (référence absente/invalide, historique réécrit, changement transversal).
Priorité à l’économie de tokens : diffs ciblés et sorties compactes, sans relire
ni répéter les analyses inchangées.
Cette économie de lecture ne dispense d'aucun contrôle de fabrication.

Avant toute modification C++ Nextion : comparer les deux ESP32, mutualiser la logique identique dans shared/hmi, conserver uniquement les adaptations propres aux cibles, tester le module partagé et compiler les deux firmwares.

1. **Préparer** : demander le HMI puis la page uniquement si inconnus.
   `H prepare --model M --page P` ; maître natif actif et extraction vérifiés.
2. **Fond** : `H wallpaper --model M` ; présenter le PNG exact, attendre son
   approbation si modifié/importé, verrouiller son SHA. Ne jamais redessiner
   le fond validé hors périmètre.
3. **Concevoir** : `H design --model M` ; `H catalog --model M` indexe
   les composants et images de référence. `H import-picture --model M --png F`
   réutilise les octets identiques. Modifier seulement les pages déclarées dans le plan verrouillé (champ pages). La page principale conserve le parcours graphique ; les pages secondaires sont réservées aux modifications fonctionnelles sans changement graphique, avec captures et scénarios pour chacune.
   `H plan-review --model M` ; lire seulement les contrats/géométries requis
   et les pistes de dépendances. Utiliser la liste produite par `plan-review`,
   sans charger le registre complet ni relire les contrats déjà valides.
   Élargir uniquement si une dépendance ou une preuve l'exige.
   Compléter les preuves sémantiques réelles.
   `H finish-design --model M --review R`.
4. **Fabriquer et simuler** : `H complete --model M --destination D --base B`
   (`B` = commit des firmwares installés, pas HEAD ; omettre si inconnu.
   Ajouter `--scenario S` si nécessaire). Compilation séquentielle.
   Comparer les PNG natifs au fond et les états dynamiques. Si une fabrication
   de référence est disponible : `H visual-delta --stage T --baseline-stage A`.
   Utiliser le rapport différentiel existant pour cibler l'analyse détaillée
   sur les zones et états modifiés. Examiner néanmoins toutes les captures
   natives actuelles, y compris les zones inchangées et les états dynamiques.
   En cas de référence absente, doute ou différence inexpliquée, approfondir
   la revue native. Les crops sont complémentaires, jamais une approbation ;
   ne pas utiliser un crop dont la correspondance avec l'aperçu est incertaine.
   Le modèle de revue est prérempli ; examiner réellement les preuves.
   `H record-review --stage T --review R --reviewer NOM --notes OBSERVATIONS
   --template-sha SHA --visual-passed --runtime-passed` uniquement après succès
   réel des deux revues.
5. **Vérifier et préparer** : `H resume --model M --stage T --approval R
   --destination D --base B` ; aucune nouvelle validation utilisateur si le
   fond est déjà approuvé et si toutes les preuves sont valides.
6. **Publier** : `H publish-update --stage T --destination D --branch BR`
   si Git natif authentifié, sinon adaptateur connecteur ci-dessous.
   Synchroniser et générer le manifeste ; afficher le tableau obligatoire des
   six cibles (TFT 3,5″/5″/7″, Flow.io, SPIFFS, RemoteDisplay), avec besoin de
   compilation, raison, état, commandes restantes et ordre OTA. Comparer au
   firmware installé, y compris les commits précédents du chantier. HMI seul
   compatible = aucun build ESP32/SPIFFS. Pas de flash implicite ; indiquer le
   test matériel restant.

**Reprise** : `H status --model M` ou `H status --stage T`.
`H resume --model M --destination D` recherche le cache de fabrication
vérifié et vérifie le cache de simulation. Si cache incomplet, reconstruire.
`--detail` sur status donne le rapport complet si nécessaire.
En fonctionnement normal, lire uniquement les sorties compactes. En cas
d'erreur, exploiter d'abord le diagnostic et la fin du journal déjà fournis ;
consulter seulement les passages utiles du journal détaillé si nécessaire.
Conserver les journaux complets sur disque et tous les contrôles existants.

**Connecteur GitHub** : utiliser la fonction
`publishUpdateConnector(tools, {root, python, stage, destination, branch, repository})`
de `nextion/scripts/publish_update_connector.js` dans l'hôte d'outils
authentifié. Charger uniquement cette fonction versionnée et vérifiée,
puis l'appeler ; elle lit et vérifie le plan via les scripts, traite les blobs
sans les afficher, conserve un journal par colis, confirme le commit distant.
Les chemins doivent être relatifs à la racine ou absolus. Si le transfert
échoue, conserver le colis et relancer ; si la base change, régénérer le colis.
Ne jamais contourner les vérifications ni demander un token si le connecteur
est disponible. Pas de ZIP.
