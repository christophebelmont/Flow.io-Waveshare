# Procédure officielle de fabrication HMI/TFT Nextion

Procédure unique approuvée le 5 décembre 2026. Remplace les versions précédentes, notamment PROCESSUS_CONCEPTION_VALIDATION.md, conservées uniquement pour historique. Le HMI final est l'unique source de vérité technique. La conformité des scripts doit être démontrée par les tests, pas présumée à partir de cette documentation.

## Règle commune aux six phases

Chaque phase consomme les informations, décisions et résultats déjà enregistrés par les phases précédentes. Ne jamais redemander une information connue, ni solliciter une seconde approbation du même objet inchangé, ni répéter un contrôle déjà réalisé sur les mêmes données. Les décisions de création de HMI et de page sont prises une seule fois en phase 1 ; la phase 2 prépare le fond et la phase 3 réalise la création. Les contrôles nouveaux portent uniquement sur les nouveaux résultats, ou sur les données effectivement modifiées. La vérification d'intégrité à une frontière de fabrication ou de publication ne constitue pas une nouvelle approbation utilisateur. En cas de changement, invalider seulement les résultats dépendants.

## Accompagnement obligatoire de l'utilisateur

L'assistant pilote les six phases sans supposer que le propriétaire a lu la documentation. À chaque intervention nécessaire, annoncer la phase, expliquer brièvement pourquoi elle est requise, présenter les éléments exacts à examiner et indiquer explicitement l'action ou la décision attendue. Si une commande locale est nécessaire, fournir la commande complète, le répertoire d'exécution, le résultat attendu et les informations à transmettre en cas d'erreur. Pour une validation graphique, présenter le véritable PNG natif concerné et préciser ce que le propriétaire doit approuver. Pour un choix, proposer les options pertinentes et leurs conséquences. En cas de blocage, expliquer la cause constatée et la prochaine action possible, sans inventer de résultat.

Ne jamais demander de consulter la documentation à la place de ces indications, ni redemander une information connue. Attendre uniquement les décisions et approbations obligatoires ; reprendre ensuite les opérations autorisées sans confirmation supplémentaire. Après publication, guider la synchronisation locale et l'essai OTA avec les commandes exactes de phase 6, puis préciser les contrôles matériels attendus. Cette règle ne crée aucune phase, aucun script ni aucune validation supplémentaire.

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

**Préparation effective (3.1).** Dans l'environnement Python NXWright épinglé, exécuter `hmi_reference.py design --model <modèle>` (et `--hmi <nom>` pour une création). Cette commande consomme les décisions et le verrou existants : copie isolée `design/`, création native par NXWright si prévue, import strictement identique du PNG, réemploi d'une image identique ou ajout en fin de registre. Les sources d'extraction restent intactes. Un ancien espace de travail dépourvu du reçu SHA des fichiers doit être réextrait avant conception ; ne pas contourner cette vérification.

**Conception effective (3.2).** Le concepteur édite directement la page native (TOML et événements Nextion) dans `design/`, en conservant les identités existantes et en ajoutant uniquement les composants demandés. Les ressources dynamiques nécessaires sont importées dans le registre existant. Les choix graphiques et les mesures dépendent du fond approuvé : ne pas les automatiser par des coordonnées génériques.

**Finalisation (3.3 à 3.4).** Utiliser la même revue JSON de raccordement avec une rubrique `geometry` : SHA du fond et objet `components` indexé par les composants concernés. Chaque entrée indique kind (visual, nonvisual, touch, animation, gauge). Les rectangles viennent du TOML natif ; touch désigne le nom de la zone par zone ; animation décrit frames (picture, rect de découpe dans l'image, pivot local mesuré) ; gauge fournit anchors (couples valeur/angle mesurés, angles continus en degrés), center, radius, thresholds et samples (valeur/tip observé, null pour état indisponible). nonvisual exige une raison. Le concepteur mesure réellement les graduations et positions ; le contrôle ne les invente pas.

Exécuter `hmi_reference.py finish-design --model <modèle> --review revue.json` : raccordements, géométrie, ressources et check NXWright. Les images strictement identiques sont réutilisées, les anciens IDs et ressources ne sont pas supprimés ni renumérotés. Les pages hors périmètre restent intactes. Aucun nouveau test automatique ajouté ; réutiliser les validations existantes, contrôler seulement les nouveaux résultats. Le rapport est une validation de sources, pas une approbation graphique, une simulation d'interactions ou une compilation TFT.

### 3.3 — Contrat Flow.io / RemoteDisplay

Pour chaque composant nouveau ou modifié, identifier les accès nécessaires : READ (valeur/état), WRITE (commande), ou READ + WRITE (commande et retour d'état réel). Réutiliser les contrats déjà établis ; ne pas réauditer les composants inchangés.

Vérifier dans les sources réelles la disponibilité de chaque accès dans Flow.io, le transport Nextion local et RemoteDisplay (UDP), ainsi que les types, unités, conversions, droits, sécurités et confirmations d'état. Enregistrer les références du code et les accès manquants. Ne pas inventer de donnée ou de commande.

Si un accès manque, proposer précisément les ajouts nécessaires dans Flow.io et/ou RemoteDisplay, en privilégiant le code partagé et la compatibilité des anciens HMI. Attendre l'accord uniquement sur ces nouveaux ajouts. Après accord, implémenter et tester les accès concernés sur les deux transports. Ne pas déclarer un composant raccordé tant que son contrat nécessaire n'est pas satisfait. Le fond validé reste inchangé.

**Réemploi des contrats validés :** conserver les contrats par modèle, page et nom de composant dans `nextion/component-contracts/<modèle>/<page>.json`. Omettre les contrats dont les signatures et preuves SHA restent valides ; ne revoir que les composants concernés. Un contrat peut déclarer `dependencies` (liste exhaustive des chemins firmware, preuves des transports, dépendances transitives, configurations, protocoles et sécurités) et `dependency_review` (justification explicite de cette exhaustivité). Sans liste complète validée, conserver l'invalidation prudente sur les sources firmware de la page. Les propriétés natives hors rectangle, événements/programme, variables globales et ordre des pages restent vérifiés ; un nom identique ne suffit jamais.

**Réemploi des géométries et animations :** le même registre conserve les mesures déjà validées, liées par SHA au fond approuvé, aux événements natifs, à la définition du composant, à sa zone tactile éventuelle et aux PNG des frames déclarées. Seules les mesures invalidées ou nouvelles sont à fournir. Les zones tactiles conservées restent prises en compte pour les chevauchements. Pour un timer non visuel, la revue peut déclarer `animations` (liste de pistes avec `period_ms`, `activation`, `destination` et `frames`, chacune avec image, rectangle et pivot selon le format existant). Réutiliser les ressources natives et ne pas recréer les atlas inchangés. La cohérence des mesures ne remplace pas la validation dynamique phase 4. Ne pas attribuer rétroactivement une validation de frames non documentée.

**Contrats et mesures inutilisés :** conserver par défaut les entrées de composants absents ; les signaler sans les effacer. Uniquement sur demande explicite du propriétaire, utiliser `finish-design --clean-unused-contracts` pour supprimer les contrats et mesures des composants absents de la page native courante. Ne pas nettoyer les autres pages ni les entrées actives.

**Traçabilité :** sortie console limitée aux compteurs et anomalies ; détails dans le dossier de travail (`link-review.json`, `design-review.json`). Le registre est lié au reçu phase 3, archivé en phase 4 et publié avec les preuves en phase 6 ; une modification concurrente bloque l'écrasement. Aucun nouveau script ni test supplémentaire ; conserver les contrôles existants.

**Contrôle automatisé de la revue 3.3** : après édition du dossier de travail, exécuter
`python nextion/scripts/hmi_reference.py links --model NX8048P050_011 --review revue.json`.
Pour un nouveau HMI, préciser son nom avec `--hmi` ; `--design-source` permet de désigner une copie de travail différente du dossier `design` préparé. Aucun de ces paramètres ne publie, ne compile ou ne modifie une source.
Le contrôle vérifie le maître (si existant), le verrou, la résolution, l'ID de page et l'import du PNG à l'octet. Il déduit les composants modifiés en comparant les définitions TOML à l'inventaire phase 1. Les modifications d'événements doivent aussi être examinées et leurs composants concernés déclarés. Les composants inchangés ne sont pas réaudités.

Le fichier de revue, préparé par le concepteur après inspection des implémentations, contient (les contrats réutilisables peuvent être omis) :
- `page`, `model`, `page_sha256`, `events_sha256` (fichiers natifs de travail) ;
- si les événements changent : `event_review` (conclusions, y compris dépendances et événements globaux concernés) et `event_components` (liste des composants concernés) ;
- `components`, objet indexé par nom Nextion ; pour chaque composant modifié, `purpose`, `access` (LOCAL, READ, WRITE ou READ_WRITE) et `directions` (objet vide pour LOCAL, sinon clés read et/ou write) ;
- pour chaque direction : `type`, `unit`, `conversion`, `validity`, `permissions`, `safety`, `confirmation` (décrire explicitement les points non applicables), et `targets` contenant les trois clés flowio, uart, remotedisplay ;
- chaque cible comporte `status` (verified ou missing), `evidence` (liste de références avec path relatif au dépôt, sha256 du fichier et lines [première, dernière]), et `proposal` si missing. Une preuve missing documente le code inspecté et la raison de l'absence, non un accès fictif.

La commande échoue si un accès est manquant, imprécis ou si sa preuve est périmée. Le rapport JSON énumère les propositions (`PROPOSALS_REQUIRED`). `SOURCE_REVIEW_COMPLETE` signifie couverture et intégrité des preuves d'une revue du code ; il ne signifie ni analyse sémantique automatique de C++, ni validation d'exécution des commandes. La revue humaine/agent du code et les tests fonctionnels des deux transports restent indispensables. Les changements de dépendances globales et leur impact doivent être identifiés par le concepteur ; ce contrôle ne déduit pas automatiquement tous les effets des scripts Nextion. Il ne déclenche pas le chemin historique apply/compile.

**Premiers constats sur les sources à la base f4db247 :**
- Vanne de remplissage : état réel bit 12 (HMIModule.cpp, buildHomeStateBits_), commande HomeFillingToggle 19 (executeHmiCommand_, refus si lecture impossible), routée par PoolLogicCommands.cpp vers pooldevice.write. Les deux NextionDriver décodent l'action ; RemoteHmiUdpDriver et FlowConnectDisplayUdpClientModule transportent l'état et l'événement. L'absence d'état est néanmoins encodée avec le bit à zéro : pour une indication distincte OFF/inconnu, proposer une validité explicite compatible v7. L'essai matériel n'est pas réalisé.
- WeatherCode : les deux drivers exposent le champ et UDP HomeText le transporte, mais HMIModule.cpp laisse volontairement la valeur indisponible. Si le nouveau composant exige la météo, proposer une source fraîche, horodatée et explicite côté Flow.io, puis tester la propagation UART et UDP (le transport existe).
- PAC : PacSetpointC est une lecture de la consigne demandée (le code actuel utilise %.0f°) ; aucun accès Home dédié à l'écriture de cette consigne n'est déclaré dans HmiCommandIds.h. Si une commande sur Home est demandée, proposer un contrat validant bornes, droits et retour de consigne côté Flow.io et son routage sur les deux afficheurs ; ne pas confondre température mesurée, consigne et marche.
- Aucun ajout firmware n'est décidé par ces constats. Une nouvelle fonction de pilotage fera l'objet d'une proposition et d'une approbation explicite.

## 4. Fabrication HMI/TFT et validation graphique

4.1 — Exécuter `hmi_reference.py fabricate --model <modèle>` (avec `--hmi` ou `--design-source` si nécessaire). Consommer le reçu `design-review.json` de la phase 3 et vérifier uniquement son intégrité, le maître et le fond verrouillé. Reconstruire le HMI avec NXWright, réextraire le HMI véritable et comparer les sources et pixels via le contrôle de roundtrip existant.

4.2 — Générer le PNG natif de la page modifiée depuis le HMI réextrait et compiler les TFT concernés (5 et 7 pouces depuis le même HMI). Conserver les fichiers dans un dossier isolé `phase4-*` ; aucun écrasement des sources ou artefacts officiels. Le rapport `fabrication.json` identifie les fichiers exacts par taille et SHA-256.

4.3 — Présenter le PNG natif et comparer au fond approuvé, examiner les états dynamiques et interactions concernés selon la revue de phase 3. L'approbation graphique doit porter sur le SHA du HMI exact. Le statut GRAPHIC_APPROVAL_REQUIRED ne constitue pas une approbation. Ne pas refaire les contrôles inchangés ; corriger uniquement les écarts et reprendre les opérations dépendantes. Aucun commit de HMI/TFT avant approbation ; la publication reste en phase 6.

## 5. Contrôles TFT et compatibilité OTA

Deux HMI maîtres, trois modèles :
- NX4832K035_011 : 3,5 pouces, 480 × 320.
- NX8048P050_011 : HMI commun 5 et 7 pouces, 800 × 480.
- Compiler indépendamment les TFT NX8048P050_011 et NX8048P070_011 depuis ce même HMI commun.

Réutiliser les TFT de phase 4 liés au HMI approuvé et vérifier leur intégrité ; recompiler uniquement les modèles affectés si les entrées ont changé. Ne jamais renommer un TFT pour un autre modèle. Réutiliser les caches vérifiés par HMI, modèle, compilateur et configuration. Contrôler réussite, identifiant matériel interne, taille exacte, limites matérielles, SHA-256 et compatibilité OTA Flow.io (offre, stockage, transfert, UART, intégrité). Bloquer toute incompatibilité. Rapporter séparément validation logicielle et OTA matériel effectivement testé ; ne jamais prétendre avoir testé le matériel sans preuve.

**Exécution phase 5 :** `hmi_reference.py verify-tft --stage <dossier phase4> --approved-sha <SHA du HMI approuvé>`. La commande vérifie l'intégrité du reçu et des artefacts exacts, les noms des modèles attendus et la limite commune de 6 Mio ; elle réutilise les contrôles natifs des TFT réalisés en phase 4, sans recompiler. Le reçu `ota-review.json` lie l'approbation HMI au reçu de fabrication et aux TFT vérifiés. Il ne publie rien et ne prétend pas établir un transfert OTA matériel.

Compatibilité des contrats existants : Flow.io local, FirmwareUpdateModule.cpp (96 segments de 64 Kio, SHA-256 obligatoire et vérifié) ; Flow.io vers RemoteDisplay, RemoteNextionOta.cpp (taille maximum 8 Mio, modèle, version, SHA et ACK) ; côté RemoteDisplay, WifiProvisioningModule.cpp (maximum 8 Mio, nom canonique et modèle compatibles, taille et SHA avant transfert UART). Conserver ces mécanismes et leurs tests existants. Le plafond commun de 6 Mio s'applique aux candidats des deux transports.

## 6. Publication

**Fin de publication OTA :** après confirmation du commit distant, afficher systématiquement au propriétaire les deux commandes suivantes, à exécuter à la racine du projet pour récupérer les changements et régénérer les TFT et le manifeste OTA locaux sans recompilation :

```bash
git pull --ff-only
pio run -e nextion -t manifest
```

**OTA de test :** lorsque le propriétaire demande la publication après présentation du rendu et réussite des contrôles TFT, rendre immédiatement les TFT sélectionnés disponibles pour l'OTA sur la branche de test. Activer le candidat par le mécanisme existant `ACTIVE.json`, générer localement les TFT concernés dans `binary/` (jamais suivis par Git), mettre à jour leurs seules entrées dans `nextion/ota-published-manifest.json` et vérifier la régénération de `binary/manifest.json` par `pio run -e nextion -t manifest` (ou son orchestrateur Python). Utiliser le connecteur GitHub authentifié et vérifier le commit distant. Aucun essai matériel préalable n'est exigé pour cette publication de test : c'est précisément l'OTA qui permet cet essai. Préserver les modèles non concernés et les releases historiques ; ne pas déclarer l'OTA physique validé avant le retour du propriétaire. Le sélecteur vérifie également le SHA du HMI décompressé si un ZIP est nécessaire au transfert.

Après tous les contrôles et approbations requis, enregistrer les HMI et TFT dans nextion/releases/x.x.x/. Archiver l'intégralité de l'extraction NXWright finale dans un dossier portant exactement le nom du HMI sans extension, sans réorganisation. Cette archive est une sauvegarde, pas une seconde source de vérité. Ne jamais écraser une release historique publiée.

Copier les TFT validés dans binary/ et actualiser uniquement les entrées Nextion de binary/manifest.json selon son schéma existant. Préserver firmware/SPIFFS Flow.io et RemoteDisplay. Vérifier les trois entrées Nextion et la correspondance modèle/version/taille/SHA des fichiers effectivement publiés, y compris les fichiers inchangés.

**Règle anti-conflit : aucun fichier de `binary/` ne doit être suivi ou ajouté de force à Git.** Les TFT canoniques restent dans `nextion/releases/` ou `nextion/candidates/`, et la commande manifest reconstruit toutes les copies OTA depuis ces sources, y compris les versions historiques, après un clone/pull. Les deux chemins de publication excluent intégralement `binary/` du commit. Le manifeste HTTP `binary/manifest.json` est généré localement ; le dépôt utilise déjà `nextion/ota-published-manifest.json` comme instantané versionné disponible au clone. La phase 6 met à jour uniquement les entrées Nextion de cet instantané en partant de la dernière base distante. Aucun force-push, aucun contournement skip-worktree/assume-unchanged. En cas de concurrence, reprendre depuis la nouvelle base ; le dossier isolé reste disponible en cas d'échec.

**Exécution :** `hmi_reference.py publish-release --release-stages <dossier 3.5> <dossier 5/7>` (option `--no-publish` pour préparer un colis isolé). Consommer les deux reçus OTA de phase 5, y compris les candidats inchangés précédemment vérifiés, et les SHA des archives extraites de phase 4. Archiver HMI, extraction intégrale portant le nom du HMI, TFT, aperçus, reçus et manifeste. Préparer puis committer les fichiers dans un worktree Git détaché de la tête distante ; pousser uniquement le commit cohérent. Une version historique existante différente bloque la publication : choisir une nouvelle version de fabrication avant de produire les candidats, jamais renommer un TFT déjà compilé. CI ne publie jamais ; la simulation utilise un dépôt Git isolé.

**Publication depuis ChatGPT :** privilégier le connecteur GitHub authentifié pour la création des blobs (binaires transmis en Base64), de l'arbre et du commit, puis la mise à jour fast-forward de la branche cible avec contrôle de son SHA attendu. Réutiliser les objets Git déjà présents et vérifier les SHA des blobs transférés, y compris HMI/TFT. Ne pas demander une nouvelle authentification Git locale si le connecteur est opérationnel ; ne jamais recompiler pour un problème de transfert. Vérifier le commit effectivement présent sur la branche distante avant d'annoncer la publication. Si la limite de requête du connecteur interdit un gros blob, conserver les TFT directement accessibles et, pour une sauvegarde candidate uniquement, archiver le HMI sans perte en ZIP avec vérification du SHA après extraction. Une release officielle exige toujours le HMI natif. Ce chemin ne contourne aucune validation ni règle de protection des releases.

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


### Bilan phase 3 (5 décembre 2026)

- 3.1 : préparation de la copie native et import du fond verrouillé ; création de page/HMI selon les décisions de phase 1.
- 3.2 : édition des composants dynamiques dans cette copie, avec mesures propres au fond et à la résolution ; contrôle géométrique existant.
- 3.3 : revue des accès READ/WRITE dans Flow.io et RemoteDisplay ; proposition des accès manquants avant tout ajout.
- 3.4 : finalisation par `finish-design`, réemploi des ressources et reçu `design-review.json` des sources vérifiées.

Enchaînement : `design` → édition native des composants et préparation de la revue JSON → `finish-design`. La commande `links` est facultative si une revue anticipée des accès est nécessaire ; ne pas la lancer systématiquement en doublon. Le reçu est la sortie de phase 3 pour la phase 4. Réutiliser les résultats acquis, sans relancer les validations des phases 1 et 2 sur des données inchangées.

Preuves existantes : commits `42c1fc07858df7c99ce60e6bb40da5721158b2b4` et `f7c5351b37df04e2e87877f4608b027068a3dd44`, [run 47520609017](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47520609017) (40 tests réussis et simulation de création native aux deux résolutions). Le cadre de fabrication de phase 3 est documenté ; ceci ne vaut pas validation d'un écran de production particulier. Aucun nouveau test ajouté, aucun fond, HMI ou TFT modifié. La compilation et le rendu restent en phase 4.

### Bilan phase 4 (5 décembre 2026)

**Validée en simulation technique** : [run 47521403772](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47521403772), commit de fabrication `bcfefa40e78a7dbfa20b7a65e2efdbba0476407c`, continuation de la simulation existante `76472499f8364679dc211c4f10714e4ca06a9286`.

- Reconstruction et réextraction des deux HMI de simulation (480 × 320 et 800 × 480), équivalence native de 106 et 53 éléments respectivement.
- Deux PNG natifs de la page testNewPage générés ; compilation des trois TFT (3,5, 5 et 7 pouces) réussie. Les deux TFT 800 × 480 font chacun 1 884 984 octets et possèdent des identifiants matériels et SHA distincts.
- Reçus de fabrication au statut GRAPHIC_APPROVAL_REQUIRED ; aucun HMI/TFT de production publié et aucun fond approuvé modifié. Aucun test supplémentaire créé.
- Limite : simulation technique sur page native de test, sans validation graphique propriétaire ni validation matérielle/OTA. Les résultats acquis sont conservés ; la phase 5 consomme les artefacts de phase 4 sans recompilation si leurs entrées sont inchangées.

### Bilan phase 5 (5 décembre 2026)

Simulation technique réussie : [run 47521873544](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47521873544), commit `2c291563346817b3ff71bfb7dbc09e64cfea394c`. Deux reçus OTA_ARTIFACTS_VERIFIED sur approbations simulées du HMI exact ; trois TFT vérifiés (3,5 pouces : 4 488 896 octets ; 5 et 7 pouces : 1 884 984 octets chacun), sous le plafond commun de 6 Mio. Contrats Flow.io/RemoteDisplay et test d'identité partagé existants préservés. Les artefacts de phase 4 ne sont pas recompilés par verify-tft. Aucun OTA physique effectué, aucune publication ni modification de fond. Aucun nouveau test ajouté. L'ancien installateur ponctuel du PNG (migration AVIF) a été supprimé après recherche de ses références ; les scripts encore utilisés sont conservés.

### Nettoyage complémentaire phases 3–4 (5 décembre 2026)

Audit de 376 fichiers de code Python, workflows, configurations et documentation : les anciens modules de retouche graphique statique anim_header_live.py, anim_ph_thresholds.py et anim_visual_fixes.py n'ont plus de référence extérieure ni de consommateur. Ils sont supprimés ; le fond verrouillé n'est jamais retouché par la fabrication. Les outils de rendu natif, de compilation et les scripts encore référencés par d'autres workflows, tests ou chemins de fabrication sont conservés. Les validations acquises restent inchangées.

### Bilan phase 6 (5 décembre 2026)

Simulation technique réussie : [run 47522495869](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47522495869), implémentation `d68f23721dd4b374eb4cf3a97d9a83709626f1c3`. Colis contenant les deux HMI, les trois TFT, les deux extractions natives intégrales, les aperçus et reçus de fabrication/OTA, ainsi que le manifeste mis à jour. Commit Git isolé de simulation `eafb43977f4db57e3ac09c14e7de367c06c72170` (non poussé). Aucun nouveau test créé ; fond et releases de production inchangés. Le processus générique des six phases est exercé jusqu'au commit local isolé. Restent, pour une fabrication réelle, la conception dynamique spécifique, l'approbation graphique propriétaire, l'essai OTA physique et le push de publication autorisé. La simulation n'établit pas la réussite d'un push réel ni la validation d'un écran de production.
