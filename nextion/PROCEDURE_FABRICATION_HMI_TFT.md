# Procédure officielle de fabrication HMI/TFT Nextion

Procédure unique approuvée le 5 décembre 2026. Remplace les versions précédentes, notamment PROCESSUS_CONCEPTION_VALIDATION.md, conservées uniquement pour historique. Le HMI final est l'unique source de vérité technique. La conformité des scripts doit être démontrée par les tests, pas présumée à partir de cette documentation.

## Règle commune aux six phases

Chaque phase consomme les informations, décisions et résultats déjà enregistrés par les phases précédentes. Ne jamais redemander une information connue, ni solliciter une seconde approbation du même objet inchangé, ni répéter un contrôle déjà réalisé sur les mêmes données. Les décisions de création de HMI et de page sont prises une seule fois en phase 1 ; la phase 2 prépare le fond et la phase 3 réalise la création. Les contrôles nouveaux portent uniquement sur les nouveaux résultats, ou sur les données effectivement modifiées. La vérification d'intégrité à une frontière de fabrication ou de publication ne constitue pas une nouvelle approbation utilisateur. En cas de changement, invalider seulement les résultats dépendants.

## 1. Préparation et extraction

1. Demander le nom du HMI à modifier uniquement si inconnu. Vérifier son existence. Si absent, proposer correction, création explicite ou annulation. Pour une création, enregistrer modèle, version et page, sans fabriquer le HMI avant la phase 3.
2. Extraire le HMI avec NXWright ou réutiliser son cache vérifié. Préserver le maître et son SHA-256 ; identifier automatiquement modèle, version et résolution.
3. Lire la liste des pages du HMI extrait et demander le nom de la page à modifier uniquement si inconnu. Vérifier son existence. Si absente, proposer correction, création explicite ou annulation. Réserver le prochain ID sans modifier les pages existantes ; création effective en phase 3.
4. Analyser en détail uniquement la page demandée et ses dépendances utiles : composants, géométrie, événements, zones tactiles, timers, variables, scripts, polices et images.

Aucune modification du maître ni confirmation intermédiaire. Toute modification dans Nextion Editor invalide le cache correspondant. Une extraction historique ne remplace jamais le maître. Les dépendances dynamiques non résolues restent à contrôler lors de la validation.

## 2. Choix et validation du fond graphique

Extraire et présenter le véritable fond natif du HMI, distinct du rendu avec widgets. Déterminer avec l'utilisateur le fond souhaité : conserver le fond existant, utiliser un autre fond fourni ou déjà validé, ou créer/modifier un fond. Ne pas redemander un choix déjà explicite ni une approbation encore valide. Ne modifier que les zones demandées, à la résolution native (480 × 320 ou 800 × 480), sans extrapolation ni redimensionnement. Intégrer définitivement les éléments statiques et réserver les zones dynamiques. Vérifier la provenance, les dimensions et l'absence de changements hors périmètre.

Présenter le PNG exact destiné au HMI et obtenir l'approbation si le fond change ou n'a pas encore été approuvé. Verrouiller un unique chemin, modèle/page, résolution et SHA-256 du dernier fond approuvé. Si absent ou divergent, revenir à la conception et obtenir une nouvelle approbation ; aucun substitut ou ancien aperçu ne peut être utilisé. Le build importe ce PNG sans aucune retouche, reconstruction ou composition statique.

**Règle définitive : on ne touche plus au fond validé.** Seule une demande explicite du propriétaire autorise un retour en phase 2 pour modifier ce fond. Une divergence bloque la fabrication ; elle ne permet pas de substituer ou de retoucher le PNG.

## 3. Conception HMI

Quatre sous-étapes : préparer le HMI de travail et importer le fond figé ; concevoir les composants dynamiques ; raccorder les interactions et vérifier les accès READ/WRITE ; optimiser et finaliser les sources. Aucune nouvelle collecte des informations connues ni compilation TFT.

Travailler sur une copie de l'extraction vérifiée. Pour Anim, cibler pageHomeAnim (ID 10), préserver pageHomeOrigin et les autres pages. Importer le fond verrouillé, modifier seulement les composants, textes, unités, zones tactiles, événements et références nécessaires. Préserver les ressources hors périmètre ; réutiliser les ressources identiques et générer seulement les états dynamiques utiles. Les valeurs et commandes restent des composants Nextion, non une page aplatie.

Calibrer les cadrans **avant** de générer leurs aiguilles : mesurer sur le fond réel les graduations, seuils, unités, centre, rayon et angles. Établir la correspondance valeur → angle → pixel (interpolation par segments si nécessaire), vérifier conversion Flow.io, quantification, orientation, clamp et valeurs indisponibles. Tester minimum, quartiles, maximum, toutes les graduations importantes, seuils de couleur, valeurs intermédiaires et hors plage. Ne pas partager aveuglément la calibration entre résolutions.

Pour Anim 800 × 480, références à confirmer sur le fond verrouillé : pH 6,5–8,5 (vert 7,0–7,6), ORP 600–800 mV, pression 0–2,5 bar (orange dès 1,2). Le dessin réel prévaut. Vérifier axes PAC/filtration/doseuses, fluidité, indépendance des équipements et états confirmés par Flow.io. Optimiser les ressources sans dégrader le rendu.

### 3.3 — Contrat Flow.io / RemoteDisplay

Pour chaque composant nouveau ou modifié, identifier les accès nécessaires : READ (valeur/état), WRITE (commande), ou READ + WRITE (commande et retour d'état réel). Réutiliser les contrats déjà établis ; ne pas réauditer les composants inchangés.

Vérifier dans les sources réelles la disponibilité de chaque accès dans Flow.io, le transport Nextion local et RemoteDisplay (UDP), ainsi que les types, unités, conversions, droits, sécurités et confirmations d'état. Enregistrer les références du code et les accès manquants. Ne pas inventer de donnée ou de commande.

Si un accès manque, proposer précisément les ajouts nécessaires dans Flow.io et/ou RemoteDisplay, en privilégiant le code partagé et la compatibilité des anciens HMI. Attendre l'accord uniquement sur ces nouveaux ajouts. Après accord, implémenter et tester les accès concernés sur les deux transports. Ne pas déclarer un composant raccordé tant que son contrat nécessaire n'est pas satisfait. Le fond validé reste inchangé.

## 4. Fabrication et validation HMI

Avant reconstruction, contrôler automatiquement le verrou du fond, la géométrie, les chevauchements, les références, commandes, variables, timers et le périmètre des modifications. Dériver les métadonnées des sources de travail, non d'un layout manuel concurrent.

Reconstruire uniquement les HMI affectés avec NXWright, puis réextraire indépendamment le véritable HMI obtenu. Comparer les pixels du fond à l'identique, la résolution, les ressources et les pages hors périmètre. Générer les rendus natifs des pages affectées et dépendances, vérifier les états dynamiques, rejouer les contrôles de calibration sur le HMI reconstruit (angle, pivot, graduation, absence de masquage), tester les événements et les tests Pillow/compatibilité applicables. Distinguer rendu, simulation d'interactions et essai matériel. Un test de calcul seul ne suffit pas.

Corriger les écarts et relancer les contrôles affectés. Obtenir l'approbation utilisateur si le rendu ou les interactions changent ; lier cette approbation au SHA-256 du HMI exact. Ne pas reconstruire silencieusement après approbation. Aucun candidat non conforme ne doit être publié.

## 5. Compilation et contrôles TFT

Deux HMI maîtres, trois modèles :
- NX4832K035_011 : 3,5 pouces, 480 × 320.
- NX8048P050_011 : HMI commun 5 et 7 pouces, 800 × 480.
- Compiler indépendamment les TFT NX8048P050_011 et NX8048P070_011 depuis ce même HMI commun.

Compiler uniquement les modèles affectés depuis les HMI validés ; jamais renommer un TFT pour un autre modèle. Réutiliser les caches vérifiés par HMI, modèle, compilateur et configuration. Contrôler réussite, identifiant matériel interne, taille exacte, limites matérielles, SHA-256 et compatibilité OTA Flow.io (offre, stockage, transfert, UART, intégrité). Bloquer toute incompatibilité. Rapporter séparément validation logicielle et OTA matériel effectivement testé ; ne jamais prétendre avoir testé le matériel sans preuve.

## 6. Publication

Après tous les contrôles et approbations requis, enregistrer les HMI et TFT dans nextion/releases/x.x.x/. Archiver l'intégralité de l'extraction NXWright finale dans un dossier portant exactement le nom du HMI sans extension, sans réorganisation. Cette archive est une sauvegarde, pas une seconde source de vérité. Ne jamais écraser une release historique publiée.

Copier les TFT validés dans binary/ et actualiser uniquement les entrées Nextion de binary/manifest.json selon son schéma existant. Préserver firmware/SPIFFS Flow.io et RemoteDisplay. Vérifier les trois entrées Nextion et la correspondance modèle/version/taille/SHA des fichiers effectivement publiés, y compris les fichiers inchangés.

Le build local ne modifie jamais le manifeste Git suivi ; utiliser une zone temporaire/ignorée. Le manifeste reste disponible au clone. Seul le mécanisme de publication écrit le manifeste versionné, depuis la dernière base distante, avec fichiers et archives dans un commit cohérent, sans force-push ni contournement durable skip-worktree/assume-unchanged. En cas de concurrence, réconcilier puis retenter sans perte de données.

## Règles communes

- Un orchestrateur unique ; phases conditionnelles ; caches vérifiés par toutes leurs dépendances (outils, entrées, configuration, ressources). Invalider uniquement les résultats affectés ; reprendre au premier contrôle invalide. En cas de doute, recalculer.
- Contrôles économiques avant opérations coûteuses. Mutualiser les vérifications, ne pas redessiner le décor pour le tester. Les scripts exécutent les contrôles détaillés ; ChatGPT intervient pour la conception, les exceptions et les deux validations manuelles conditionnelles (PNG et HMI).
- Afficher uniquement les fichiers authentiques correspondant au travail en cours, à leur résolution native ; identifier provenance et version. Si inaccessible, signaler le blocage, sans image de substitution. Une proposition exploratoire explicitement demandée n'est pas un fond validé.
- Enchaîner les opérations autorisées jusqu'au résultat, sans confirmations intermédiaires inutiles. Arrêt sur erreur bloquante ou validation requise. Essayer les alternatives autorisées en cas d'échec. Pas de commits de test successifs ni de publication anticipée ; essai local/CI sans promotion.
- Rapports courts aux changements de phase significatifs, sans progression inventée. Rapport final : page, version, fond/SHA, fichiers, tailles octets/Mio, SHA, résultats, durées, caches, validation matérielle et publication. Garder logs, captures natives et tableaux de calibration détaillés comme artefacts, visibles sur anomalie.
- La fabrication n'est terminée que lorsque les deux HMI et trois TFT attendus sont disponibles et vérifiés (réutilisation autorisée des artefacts inchangés), avec archives, preuves et manifeste cohérent.

## Conformité du pipeline existant

Avant fabrication finale, vérifier les chemins actifs PlatformIO, Python, tests et CI, notamment nextion/scripts/build_anim_candidate.py, nextion/skins/ANIM_APPROVED_REFERENCE.json et les workflows nextion-anim-candidate.yml et nextion-nxwright-redesign.yml. Neutraliser les anciennes retouches statiques et références pageHome incorrectes dans le chemin de fabrication, sans supprimer les utilitaires de conception ni les sprites utiles. Ne pas comparer le maître à une archive historique comme condition bloquante.

Tester les refus : fond absent/modifié/ancien, retouche statique pendant le build, extraction périmée, promotion sans validation du HMI exact. Tester également le cas nominal. Aucun échec ne doit modifier le manifeste suivi ni publier. La migration n'est déclarée terminée qu'après exécution des tests.

Pour Anim, branche feature/nextion-anim-skin-20261202, les anciens PNG et AVIF ne constituent pas une approbation active. Le fond historique anim-piping-revised-preview-20261204-800x480.png (613d494) et anim-owner-approved-final-20261204.png doivent être distingués du dernier fond réellement validé ; résoudre le verrou avant fabrication. L'approbation de cette procédure ne valide aucun nouveau fond, HMI ou TFT.

## Bilan de migration — chantier 1 : audit statique (2026-12-05)

Base auditée : c961bbba7b91ad8619a4dfaadfb44995d3904633. Inventaire des 30 derniers commits, inspection des 82 scripts Python de nextion/scripts et des 16 workflows Nextion, recoupement des imports et références statiques. Les 15 dernières exécutions CI examinées comptent 3 succès, 9 échecs et 3 annulations ; le run 47511999615 échoue à la préparation Anim. Aucun résultat CI du commit de base n'a été constaté lors de cet audit.

Constats bloquants :
- ANIM_APPROVED_REFERENCE.json ne contient pas le verrou final_native_wallpaper attendu par validate_hmi.py ; ne pas inventer une approbation.
- L'ancien workflow nextion-dual-home-candidate.yml reste actif ; le nouveau workflow nextion-anim-candidate.yml ne transmet pas les preuves géométriques obligatoires au validateur HMI.
- L'inventaire actuel est spécifique à Anim page 10 et la fabrication incrémentale active ne traite que le fond.
- Les générateurs graphiques historiques restent référencés par run_nextion.py, les workflows et des tests ; aucune suppression directe n'est sûre.
- La conformité de la publication et du manifeste reste à démontrer par les tests.

Architecture cible proposée, sans nouveau script : hmi_reference.py comme orchestrateur unique ; extract_hmi_cached.py pour l'extraction ; validate_hmi.py pour les contrôles ; build_anim_candidate.py et hmi_geometry.py pour les modifications et calibrations ; hmi_reference_preview.py pour la simulation et la comparaison ; compilation existante par modèle ; nextion_git_publish.py et refresh_nextion_manifest.py pour la publication. Adapter les dépendances avant suppression des chemins historiques. Préserver les outils de conception utiles, hors fabrication automatique.

Statut : chantier 1 (audit statique) clôturé. Ce statut ne valide pas la phase 1 de fabrication elle-même ni les phases suivantes. Les dépendances dynamiques, tests unitaires, simulation complète et validation matérielle restent à vérifier pendant les chantiers suivants. Aucun HMI, TFT, PNG ou manifeste modifié par cet audit.

### Bilan phases 1 et 2 (5 décembre 2026)

**Phase 1 — validée dans le périmètre testé.** L'orchestrateur hmi_reference.py demande uniquement les informations manquantes : nom du HMI et nom de page. Si absent, proposer correction, création ou annulation. Extraire le maître via NXWright ou son cache, identifier modèle/version/résolution, inventorier la page et ses dépendances utiles. Enregistrer les décisions dans origin.json et inventory.json. La création effective reste en phase 3. Aucun changement du maître.

**Phase 2 — validée en simulation.** Réutiliser les informations de phase 1 ; présenter le fond natif si disponible, demander uniquement le choix manquant, importer le PNG à la résolution native, présenter le fichier exact et approuver seulement si nécessaire. Conserver les octets approuvés dans approved-wallpaper.png et le verrou wallpaper.json (page, modèle, résolution, SHA-256). La phase 3 consomme ce verrou sans retouche ni nouvelle approbation. La conception graphique est réalisée selon les demandes du propriétaire ; les tests automatisés couvrent l'import et simulent la présentation et l'approbation, pas la qualité artistique.

**Preuves :** [run 47516623119](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47516623119) : transmission de la décision de création sans nouvelle question ; [run 47516770084](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47516770084) : suppression du verrou implicite ; [run 47517067484](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47517067484) : 32 tests réussis, deux familles HMI extraites, intégrité des maîtres et approbations simulées 480 × 320 et 800 × 480. Le workflow Dual Home redondant, les anciens chargeurs et le test graphique spécifique sont supprimés. Les 18 workflows et les principaux scripts de fabrication contrôlés ne référencent plus le test supprimé ; la commande résiduelle de la procédure archivée est retirée.

**Limites :** la présentation réelle, la fabrication native de nouvelles pages/HMI et le cycle complet jusqu'au TFT restent à éprouver. Aucun PNG de production n'est approuvé par les simulations. Les phases 3 à 6 restent à finaliser. Aucun HMI, TFT ni fond validé modifié par ce nettoyage.
