# Procédure officielle de fabrication HMI/TFT Nextion

Procédure unique approuvée le 5 décembre 2026. Le HMI final est l'unique source de vérité technique. La conformité des scripts doit être démontrée par les tests, pas présumée à partir de cette documentation.

## Règles de gouvernance validées par le propriétaire

Un seul processus de fabrication : le HMI désigné par son nom en phase 1 est la référence unique jusqu'à la publication. S'il existe, le modifier ; sinon, proposer sa création. Ne pas introduire de catégorie « HMI personnalisé » ou de circuit parallèle. Conserver le nom et la version retenus en phase 1. Les conventions OTA sont contrôlées à la publication, sans renommer silencieusement le HMI.

L'assistant ne doit introduire aucune nouvelle règle fonctionnelle, catégorie, phase, variante de processus ou décision de conception non explicitement validée par le propriétaire. Présenter toute proposition de changement avant de l'appliquer et attendre son accord explicite. Les corrections techniques qui rétablissent une règle déjà validée ne constituent pas une nouvelle règle. Cette consigne s'applique également aux scripts, aux tests et aux futures interventions de l'assistant.

## Référence des positions des objets

Les positions et dimensions des objets ont pour seules références le HMI natif
et ses sources NXWright vérifiées. Les tests de régression ne doivent pas imposer
une seconde maquette par des coordonnées attendues, des règles de placement ou
des masques de position figés. Les interactions simulées utilisent les rectangles
lus dans les sources natives. Cette règle conserve les contrôles fonctionnels,
les contrats UART/UDP, la compatibilité des modèles, la calibration des cadrans
et la revue visuelle native avant publication.

## Mutualisation obligatoire du firmware

Avant toute modification C++ liée au Nextion, comparer les implémentations Flow.io et RemoteDisplay. Placer dans shared/hmi une seule implémentation des règles, états, constantes, conversions, commandes et traitements communs ; ne garder dans chaque cible que ses adaptations UART, UDP, matériel et cycle de vie réellement spécifiques. Réutiliser les modules communs avant d'en créer un nouveau. Justifier les différences restantes et vérifier qu'aucune logique commune n'a été dupliquée. Tester le module partagé sur hôte et compiler les deux cibles ESP32. Une refactorisation C++ sans modification du HMI ne nécessite pas de reconstruire les TFT.

## Reprise graphique verrouillée d’une référence Git

Pour une reprise de plusieurs pages expressément autorisée, conserver le commit
Git exact et verrouiller les empreintes des deux fichiers natifs de chaque page
reprise dans le champ reference_import du plan de demande. La page Anim et ses
ressources existantes restent hors périmètre. Les autres règles de contrôle,
contrats, revue exacte du changement, captures natives et scénarios de chaque
page restent obligatoires. Toute empreinte différente bloque la fabrication.
Le fond natif déjà extrait et conservé peut être plus petit que la page :
vérifier son empreinte et ses dimensions réelles sans redimensionner le PNG ;
un nouveau fond doit toujours correspondre à la résolution de la page.

## Règle commune aux six phases

Chaque phase consomme les informations, décisions et résultats déjà enregistrés par les phases précédentes. Ne jamais redemander une information connue, ni solliciter une seconde approbation du même objet inchangé, ni répéter un contrôle déjà réalisé sur les mêmes données. Les décisions de création de HMI et de page sont prises une seule fois en phase 1 ; la phase 2 prépare le fond et la phase 3 réalise la création. Les contrôles nouveaux portent uniquement sur les nouveaux résultats, ou sur les données effectivement modifiées. La vérification d'intégrité à une frontière de fabrication ou de publication ne constitue pas une nouvelle approbation utilisateur. En cas de changement, invalider seulement les résultats dépendants.

## Conformité à la demande : arrêt obligatoire en cas d'incertitude

La fidélité à la demande, la validité technique et la préservation des éléments hors périmètre priment sur les économies de tokens et de temps. Avant chaque poursuite, vérifier les exigences explicites et les résultats réellement obtenus. Si la conformité intégrale ne peut être démontrée, arrêter les opérations dépendantes, présenter le résultat exact (PNG natif et états dynamiques si pertinents), expliquer les écarts ou incertitudes et attendre une décision explicite du propriétaire. Ne jamais inventer une approbation ni déduire un accord d'une CI verte. L'accord porte sur les éléments exacts présentés ; toute modification pertinente invalide cet accord. Une autorisation permanente de publication ne vaut pas acceptation d'un écart incertain. Aucun accord ne dispense des contrôles techniques obligatoires. Les approbations déjà obligatoires restent obligatoires.

## Accompagnement obligatoire de l'utilisateur

L'assistant pilote les six phases sans supposer que le propriétaire a lu la documentation. À chaque intervention nécessaire, annoncer la phase, expliquer brièvement pourquoi elle est requise, présenter les éléments exacts à examiner et indiquer explicitement l'action ou la décision attendue. Si une commande locale est nécessaire, fournir la commande complète, le répertoire d'exécution, le résultat attendu et les informations à transmettre en cas d'erreur. Pour une validation graphique, présenter le véritable PNG natif concerné et préciser ce que le propriétaire doit approuver. Pour un choix, proposer les options pertinentes et leurs conséquences. En cas de blocage, expliquer la cause constatée et la prochaine action possible, sans inventer de résultat.

Ne jamais demander de consulter la documentation à la place de ces indications, ni redemander une information connue. Attendre uniquement les décisions et approbations obligatoires ; reprendre ensuite les opérations autorisées sans confirmation supplémentaire. Après publication, guider la synchronisation locale et l'essai OTA avec les commandes exactes de phase 6, puis préciser les contrôles matériels attendus. Cette règle ne crée aucune phase supplémentaire ; l'arrêt en cas d'incertitude reste obligatoire.

## 1. Préparation et extraction

Lorsqu'un utilisateur démarre sans contexte, le guider dans cet ordre, sans supposer qu'il connaît le processus. Sauter toute question dont la réponse est déjà connue.

Pour les HMI Flow.io existants, présenter deux choix de maîtres : 3,5 pouces (480 × 320, NX4832K035_011) ou 5/7 pouces (800 × 480, maître commun NX8048P050_011). Les modèles NX8048P050_011 et NX8048P070_011 ont deux TFT spécifiques, mais ne constituent pas deux choix de HMI. Une modification du maître commun concerne les deux TFT.

1. **Choix du HMI : « Quel HMI souhaitez-vous modifier ? »** Demander son nom si inconnu. Vérifier son existence. Si absent, proposer correction, création explicite ou annulation. Pour une création, enregistrer modèle et version, sans fabriquer le HMI avant la phase 3.

   Pour un HMI existant, sélectionner le fichier maître correspondant au nom demandé dans `nextion/releases/x.x.x/`. Vérifier l’identité et les empreintes des TFT associés ; un HMI modifié dans Nextion Editor reste la source de vérité. Extraire le HMI avec NXWright ou réutiliser son cache vérifié. Préserver le maître et son SHA-256 ; identifier automatiquement modèle, version et résolution.

2. **Choix de la page : « Quelle page souhaitez-vous modifier ou ajouter ? »** Si le choix n'est pas déjà connu, présenter les noms des pages existantes à partir du HMI extrait et demander le nom de la page à modifier ou le nom de la nouvelle page à ajouter. Vérifier l'existence de la page à modifier. Si absente, proposer correction, création explicite ou annulation. Pour une nouvelle page, vérifier que le nom est disponible et réserver le prochain ID sans modifier les pages existantes ; création effective en phase 3.

Si une correction fonctionnelle nécessite plusieurs pages existantes, déclarer leur liste exacte dans le plan verrouillé avant la conception. La page principale conserve les contrôles graphiques habituels ; les pages secondaires peuvent modifier leurs événements, renommer des composants ou ajuster leurs rapports tactiles et ajouter des variables non visuelles, sans toucher aux attributs graphiques ni aux IDs existants.

Une migration Latin-9 vers UTF-8 explicitement approuvée doit être déclarée avant conception dans le plan verrouillé (`encoding_migration: {"from":"iso-8859-15","to":"utf-8"}`). Les seules modifications d’encodage autorisées sont celles qui conservent les IDs, noms, dimensions, rotation, métriques et couvertures de tous les glyphes ; les textes secondaires ne peuvent changer que par décodage UTF-8 exact de leurs anciens octets Latin-9. Les autres attributs restent protégés. Toutes les polices doivent être vérifiées UTF-8, les événements et pages concernés restent soumis aux contrats exacts et aux simulations visuelles et fonctionnelles. Cette migration ne dispense d’aucune approbation ni contrôle de publication. Chaque page secondaire exige un aperçu natif et un scénario fonctionnel explicite ; toute autre page reste protégée. Les modifications graphiques secondaires restent soumises au parcours graphique complet.

Analyser ensuite en détail uniquement la page demandée et ses dépendances utiles : composants, géométrie, événements, zones tactiles, timers, variables, scripts, polices et images.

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

**Préparation effective (3.1).** Dans l'environnement Python NXWright épinglé, exécuter `hmi_reference.py design --model <modèle>` (et `--hmi <nom>` pour une création). Cette commande consomme les décisions et le verrou existants : copie isolée `design/`, création native par NXWright si prévue, import strictement identique du PNG, réemploi d'une image identique ou remplacement au même ID du fond exclusivement utilisé par la page. Ajouter en fin de registre seulement si nécessaire (fond nouveau ou partagé avec une autre page). Les sources d'extraction restent intactes. Un ancien espace de travail dépourvu du reçu SHA des fichiers doit être réextrait avant conception ; ne pas contourner cette vérification.

**Conception effective (3.2).** Le concepteur édite directement la page native (TOML et événements Nextion) dans `design/`, en conservant les identités existantes et en ajoutant uniquement les composants demandés. Les ressources dynamiques nécessaires sont importées dans le registre existant. Les choix graphiques et les mesures dépendent du fond approuvé : ne pas les automatiser par des coordonnées génériques.

**Finalisation (3.3 à 3.4).** Utiliser la même revue JSON de raccordement avec une rubrique `geometry` : SHA du fond et objet `components` indexé par les composants concernés. Chaque entrée indique kind (visual, nonvisual, touch, animation, gauge). Les rectangles viennent du TOML natif ; touch désigne le nom de la zone par zone ; animation décrit frames (picture, rect de découpe dans l'image, pivot local mesuré) ; gauge fournit anchors (couples valeur/angle mesurés, angles continus en degrés), center, radius, thresholds et samples (valeur/tip observé, null pour état indisponible). nonvisual exige une raison. Le concepteur mesure réellement les graduations et positions ; le contrôle ne les invente pas.

Exécuter `hmi_reference.py finish-design --model <modèle> --review revue.json` : raccordements, géométrie, ressources et check NXWright. Les images strictement identiques sont réutilisées. **Aucune sauvegarde de fond ou d'atlas dans le HMI :** remplacer les PNG de la page cible à leur ID existant (`nxwright replace <source> picture <nom> <PNG>`), sauf si partagés avec une autre page. Vérifier toutes les références natives, numériques, calculées et les commandes Flow.io / RemoteDisplay avant de remplacer ou retirer une ressource. La revue refuse une ancienne image de la page devenue inutilisée mais restée volumineuse. Si un ancien ID doit être conservé, remplacer le PNG inutilisé par une image neutre de 2 × 1 pixels après contrôle des références ; ne jamais décaler les IDs actifs. Les anciennes versions du HMI restent dans GitHub, pas dans son registre d'images. Pour les ressources historiques déjà orphelines, faire un nettoyage ciblé sur une copie : vérifier les usages avec `nxwright remove <source> picture <nom> --report` et les usages indirects, puis remplacer au même ID par une image neutre, puis reprendre les contrôles natifs et la compilation avant publication ; en cas de doute conserver la ressource et signaler le blocage. Les pages hors périmètre restent intactes. Aucun nouveau test automatique ajouté ; réutiliser les validations existantes, contrôler seulement les nouveaux résultats. Le rapport est une validation de sources, pas une approbation graphique, une simulation d'interactions ou une compilation TFT.

### 3.3 — Contrat Flow.io / RemoteDisplay

Pour chaque composant nouveau ou modifié, identifier les accès nécessaires : READ (valeur/état), WRITE (commande), ou READ + WRITE (commande et retour d'état réel). Réutiliser les contrats déjà établis ; ne pas réauditer les composants inchangés.

Vérifier dans les sources réelles la disponibilité de chaque accès dans Flow.io, le transport Nextion local et RemoteDisplay (UDP), ainsi que les types, unités, conversions, droits, sécurités et confirmations d'état. Enregistrer les références du code et les accès manquants. Ne pas inventer de donnée ou de commande.

Si un accès manque, proposer précisément les ajouts nécessaires dans Flow.io et/ou RemoteDisplay, en privilégiant le code partagé et la compatibilité des anciens HMI. Attendre l'accord uniquement sur ces nouveaux ajouts. Après accord, implémenter et tester les accès concernés sur les deux transports. Ne pas déclarer un composant raccordé tant que son contrat nécessaire n'est pas satisfait. Le fond validé reste inchangé.

**Réemploi des contrats validés :** conserver les contrats par modèle, page et nom de composant dans `nextion/component-contracts/<modèle>/<page>.json`. Omettre les contrats dont les signatures et preuves SHA restent valides ; ne revoir que les composants concernés. Un contrat peut déclarer `dependencies` (liste exhaustive des chemins firmware, preuves des transports, dépendances transitives, configurations, protocoles et sécurités) et `dependency_review` (justification explicite de cette exhaustivité). Sans liste complète validée, conserver l'invalidation prudente sur les sources firmware de la page. Les propriétés natives hors rectangle, événements/programme, variables globales et ordre des pages restent vérifiés ; un nom identique ne suffit jamais.

**Réemploi des géométries et animations :** le même registre conserve les mesures déjà validées, liées par SHA au fond approuvé, aux événements natifs, à la définition du composant, à sa zone tactile éventuelle et aux PNG des frames déclarées. Seules les mesures invalidées ou nouvelles sont à fournir. Les zones tactiles conservées restent prises en compte pour les chevauchements. Pour un timer non visuel, la revue peut déclarer `animations` (liste de pistes avec `period_ms`, `activation`, `destination` et `frames`, chacune avec image, rectangle et pivot selon le format existant). Réutiliser les ressources natives et ne pas recréer les atlas inchangés. La cohérence des mesures ne remplace pas la validation dynamique phase 4. Ne pas attribuer rétroactivement une validation de frames non documentée.

**Contrats et mesures inutilisés :** conserver par défaut les entrées de composants absents ; les signaler sans les effacer. Uniquement sur demande explicite du propriétaire, utiliser `finish-design --clean-unused-contracts` pour supprimer les contrats et mesures des composants absents de la page native courante. Ne pas nettoyer les autres pages ni les entrées actives.

**Préparer uniquement les écarts :** après édition, lancer `hmi_reference.py plan-review --model <modèle>`. Le script crée `review-template.json` (empreintes, identité, squelette et catalogue des preuves communes) et `review-plan.json` (composants nouveaux/modifiés/supprimés, réemploi et mesures à revoir). Ne pas charger l'inventaire ou le registre complet dans ChatGPT. Compléter uniquement les champs manquants. Dans une nouvelle revue, une preuve peut être référencée par sa clé dans `evidence_catalog` au lieu d'être recopiée ; la validation résout cette référence et vérifie le fichier, SHA et lignes comme auparavant. Le registre enregistré conserve son format développé compatible.

Les signatures d'accès distinguent les coordonnées et, pour un texte natif, la police, le centrage et les couleurs de ses autres propriétés. Les signatures d'événements ignorent uniquement les lignes vides, sans réécrire les événements natifs. Une ancienne signature n'est migrée que si elle est vérifiable sur l'extraction initiale intacte. Les changements réels de code restent conservateurs. Lorsque le concepteur a analysé **tous** les changements d'événements et dépendances, il peut déclarer `event_impact_complete: true` et la liste exhaustive `event_components` ; pour les composants exclus de cette liste, le réemploi d'un contrat vérifié n'est possible que si ses autres propriétés fonctionnelles et ses dépendances sont identiques. Ne jamais déclarer cette exhaustivité par défaut. Sans preuve complète, conserver l'invalidation globale. Les mesures anciennes ne sont jamais transformées en nouvelles observations ; les entrées des essais de cadrans sont calculées automatiquement depuis les graduations et seuils déjà mesurés.

**Traçabilité :** sortie console limitée aux compteurs et anomalies ; détails dans le dossier de travail (`link-review.json`, `design-review.json`). Le registre est lié au reçu phase 3, archivé en phase 4 et publié avec les preuves en phase 6 ; une modification concurrente bloque l'écrasement. Aucun nouveau script ni test supplémentaire ; conserver les contrôles existants.

**Revue différentielle :** le plan indique les contrats périmés (même si le composant n'a pas été déplacé ou modifié), les ressources natives ajoutées/modifiées/supprimées et les positions de pointe attendues pour les cadrans à recalibrer. Les dépendances explicites vérifiées et les signatures intactes restent réutilisables. Les positions attendues ne sont pas des observations. Les contrats révisés peuvent déclarer `runtime_cases` : chaque cas contient un nom unique, des étapes réelles (`send`, `touch`, `wait_ms`) et une assertion explicite (`values`, `serial`, `pixels`). Sans scénario fourni, la phase 4 rassemble ces cas des composants encore présents ; aucun protocole ni résultat n'est déduit du texte libre. Les cas dépendants d'un état précédent restent dans leur ordre déclaré ; si un scénario change, rejouer l'ensemble plutôt que d'ignorer un prérequis d'état.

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

**Simulation déclarative :** sur le dossier de fabrication, exécuter `hmi_reference.py runtime --stage <dossier phase4> --scenario <scénario.json>`. Le scénario contient `model`, `page` et `cases` ; chaque cas a un `name`, des `steps` (`send`, `touch` par nom de composant ou rectangle mesuré, `wait_ms`), éventuellement `values` attendues, `serial` lignes exactes attendues et `pixels` comparaisons avec un cas précédent (`against`, `region`, `changed`, ou `outside` délimitant les zones autorisées). Réutiliser les scénarios valides pour les composants inchangés et compléter les nouveaux besoins. Le simulateur lit les rectangles natifs, produit les captures, vérifie valeurs, commandes, différences de pixels et lie son reçu au HMI exact. Ce contrôle ne détermine pas seul les attentes, les bornes dynamiques ni la justesse esthétique des aiguilles ; conserver l'examen visuel, les mesures de calibration et les essais spécifiques nécessaires.

La fabrication conserve un journal détaillé et ne remonte que les étapes et anomalies. Un avertissement de dépréciation est bloquant. Réutiliser le dossier phase 4 uniquement si les sources, reçu phase 3, scripts, environnement NXWright/Python et firmware du compilateur correspondent au cache et si les sorties exactes sont intactes. Sans empreintes complètes, recompiler. Le cache n'accorde pas d'approbation.

4.3 — Présenter le PNG natif et comparer au fond approuvé, examiner les états dynamiques et interactions concernés selon la revue de phase 3. Lorsque tous les contrôles requis de phase 4 sont réussis, y compris la comparaison visuelle au fond déjà approuvé et les scénarios fonctionnels requis, valider automatiquement le HMI exact par son SHA-256, sans solliciter une seconde approbation du propriétaire. Cette autorisation permanente ne couvre pas un nouveau fond non approuvé, un écart visuel, un contrôle absent ou en échec. Le statut GRAPHIC_APPROVAL_REQUIRED seul ne constitue pas une approbation ; consigner les preuves effectivement examinées avant de poursuivre. Ne pas refaire les contrôles inchangés ; corriger uniquement les écarts et reprendre les opérations dépendantes. Aucun commit de HMI/TFT avant approbation ; la publication reste en phase 6.

## 5. Contrôles TFT et compatibilité OTA

Deux HMI maîtres, trois modèles :
- NX4832K035_011 : 3,5 pouces, 480 × 320.
- NX8048P050_011 : HMI commun 5 et 7 pouces, 800 × 480.
- Compiler indépendamment les TFT NX8048P050_011 et NX8048P070_011 depuis ce même HMI commun. En phase 4, réutiliser hors ligne le firmware compilateur 1.68.2 des TFT canoniques vérifiés par SHA-256 (ou ceux de la release si aucune fabrication active) via `--firmware`. NXWright vérifie indépendamment version et empreintes internes ; aucune connexion de téléchargement n’est nécessaire. Un firmware local absent ou non compatible bloque la compilation, sans téléchargement silencieux.

Réutiliser les TFT de phase 4 liés au HMI approuvé et vérifier leur intégrité ; recompiler uniquement les modèles affectés si les entrées ont changé. Ne jamais renommer un TFT pour un autre modèle. Réutiliser les caches vérifiés par HMI, modèle, compilateur et configuration. Contrôler réussite, identifiant matériel interne, taille exacte, limites matérielles, SHA-256 et compatibilité OTA Flow.io (offre, stockage, transfert, UART, intégrité). Bloquer toute incompatibilité. Rapporter séparément validation logicielle et OTA matériel effectivement testé ; ne jamais prétendre avoir testé le matériel sans preuve.

**Enchaînement et reprise sans phase supplémentaire :** après `finish-design`, exécuter :

```bash
python nextion/scripts/hmi_reference.py complete --model NX8048P050_011 --scenario scenario.json --destination /tmp/mise-a-jour-ota --base <commit-firmware-compatible>
```

La fabrication reste séquentielle. Le cache de simulation vérifie environnement, reçu de fabrication, scénario et SHA de toutes les captures. Un changement ou un cache incomplet entraîne une nouvelle simulation ; les preuves précédentes restent isolées. Le rapport `process-report.json` contient les empreintes à examiner dans `visual_review_inputs`. Le concepteur/agent examine réellement les PNG natifs, le fond et les états pertinents, puis consigne ces mêmes empreintes avec `reviewer`, `notes`, `visual_comparison_passed: true` et `runtime_review_passed: true` dans un JSON de revue. Relancer la même commande avec `--stage <dossier phase4> --approval <revue-visuelle.json>`. Le script produit alors le reçu d'approbation exacte sous l'autorisation permanente 4.3, vérifie les TFT et prépare le colis OTA isolé. Une preuve absente, périmée ou négative bloque ce chemin ; aucun nouvel accord utilisateur sur un fond déjà approuvé n'est requis. Sans `--scenario`, seuls les cas explicitement documentés dans les contrats vérifiés sont utilisés.

**Mesures dynamiques des cadrans :** un scénario explicite peut définir `gauges` par nom avec les `anchors`, `thresholds`, `center`, `radius` mesurés, un `marker_rect` natif (x,y,w,h) et un `marker_rgb` propre à la pointe de l'aiguille. Dans chaque cas, déclarer `gauge_samples: [{"gauge":"nom","value":...}]` après avoir appliqué la télémétrie réelle. Le simulateur cherche le pixel de pointe dans toute la zone (pas autour de la position théorique), relève le résultat dans `runtime-report.json` et contrôle toutes les valeurs du plan, y compris hors plage et indisponible. Une couleur ambiguë bloque la mesure automatique ; dans ce cas conserver une mesure visuelle documentée. Ne pas ajouter un pixel artificiel au HMI pour obtenir un succès.

**Exécution phase 5 :** `hmi_reference.py verify-tft --stage <dossier phase4> --approved-sha <SHA du HMI approuvé>`. La commande vérifie l'intégrité du reçu et des artefacts exacts, les noms des modèles attendus et la limite commune de 6 Mio ; elle réutilise les contrôles natifs des TFT réalisés en phase 4, sans recompiler. Le reçu `ota-review.json` lie l'approbation HMI au reçu de fabrication et aux TFT vérifiés. Il ne publie rien et ne prétend pas établir un transfert OTA matériel.

Compatibilité des contrats existants : Flow.io local, FirmwareUpdateModule.cpp (96 segments de 64 Kio, SHA-256 obligatoire et vérifié) ; Flow.io vers RemoteDisplay, RemoteNextionOta.cpp (taille maximum 8 Mio, modèle, version, SHA et ACK) ; côté RemoteDisplay, WifiProvisioningModule.cpp (maximum 8 Mio, nom canonique et modèle compatibles, taille et SHA avant transfert UART). Conserver ces mécanismes et leurs tests existants. Le plafond commun de 6 Mio s'applique aux candidats des deux transports.

## 6. Publication

**Fin de publication OTA :** après confirmation du commit distant, afficher systématiquement au propriétaire les deux commandes suivantes, à exécuter à la racine du projet pour récupérer les changements et régénérer les TFT et le manifeste OTA locaux sans recompilation :

```bash
git pull --ff-only
pio run -e nextion -t manifest
```

**Bilan des compilations obligatoire :** dans chaque compte rendu de publication ou d'essai OTA, afficher un tableau avec une ligne par cible : TFT Nextion 3,5″, TFT 5″, TFT 7″, Flow.io ESP32-S3, SPIFFS Flow.io et RemoteDisplay ESP32. Indiquer pour chacune la compilation nécessaire (OUI / NON / À VÉRIFIER), la raison, si elle a déjà été effectuée et la commande à exécuter s'il reste une compilation. Préciser la base firmware installée et la référence publiée. Une modification purement HMI/TFT compatible ne nécessite **aucune** recompilation Flow.io, SPIFFS ou RemoteDisplay ; compiler seulement le ou les TFT affectés (5″ et 7″ issus du HMI commun). Ne pas confondre export du manifest et compilation TFT.

Vérifier les changements réels depuis le commit des firmwares effectivement installés, y compris les changements firmware publiés **dans des commits précédents du même chantier**, les dépendances partagées, contrats UART/UDP, configuration, assets SPIFFS et versions. La tête Git ou la base du colis de publication ne constitue pas une preuve de la version installée. Si la base installée est inconnue, afficher À VÉRIFIER et la condition de compatibilité ; ne jamais annoncer NON sans cette preuve. Distinguer compilation réussie en CI, binaires disponibles et firmware installé physiquement.

Pour chaque cible nécessitant une recompilation locale, afficher en plus la commande correspondante à la racine du dépôt :

- Flow.io + SPIFFS : `pio run -e Flowio-waveshare-esp32-s3` (le build standard produit le couple OTA, pas de commande SPIFFS supplémentaire).
- RemoteDisplay : `pio run -e NextionRemoteDisplay`.
- Nextion : ne pas demander de recompiler les TFT déjà fabriqués, validés et publiés ; les deux commandes de synchronisation suffisent.

Indiquer ensuite explicitement quels firmwares doivent être installés et dans quel ordre par rapport à l'OTA TFT. Une compilation seule ne met pas à jour le matériel. N'exécuter aucune recompilation non nécessaire.

**Préparation automatisée des mises à jour OTA ciblées :** après les contrôles phase 4/5 et l'approbation exacte, préparer un colis isolé avec `hmi_reference.py prepare-update --stage <dossier phase4> --approval <approbation.json> --destination <nouveau dossier>`. Le fichier d'approbation contient l'accord explicite du propriétaire ou l'autorisation permanente de validation automatique définie en phase 4.3, documentée avec les preuves réelles, `approved_hmi_sha256`, `wallpaper_sha256`, les confirmations explicites `visual_comparison_passed` et `runtime_review_passed` ainsi que `runtime_files` (chemins relatifs et SHA des captures, scénario et reçu). Ne jamais fabriquer ces confirmations. Le colis contient uniquement les artefacts concernés, les preuves, le registre et l'instantané de manifeste. Le plan de transfert énumère les fichiers, leurs empreintes et la tête et les références de départ. Contrôler la tête distante et les empreintes avant transfert ; en cas de changement, régénérer depuis la nouvelle base, jamais forcer. Le colis n'est pas une publication ni une autorisation de mise à jour matérielle. Après transfert, conserver la vérification Git et manifest existante.

**Impact firmware :** exécuter `hmi_reference.py firmware-impact --base <commit firmware compatible>`. La base est celle des firmwares installés, jamais automatiquement HEAD ni le commit parent du HMI. Ce rapport compare la base aux sources et configurations réellement présentes et indique les commandes correspondant aux cibles potentiellement affectées. Une base inconnue reste À VÉRIFIER. Le résultat est conditionnel à la version effectivement installée et doit être interprété avec les dépendances et contrats du projet.

Le plan Git distingue `upload_blobs` (un transfert par SHA nouveau), `reused_blobs` (objets déjà présents dans l'arbre de base), `tree_changes` (chemins à écrire) et `unchanged_paths` ; les volumes sont en octets. Le transport authentifié doit contrôler la tête avant de créer l'arbre, réutiliser les SHA existants et faire une mise à jour fast-forward. Le dossier et son plan sont réutilisables uniquement si leur contenu, leurs reçus et leur base sont intacts. Après publication par le connecteur, `hmi_reference.py confirm-publication --stage <dossier phase4> --destination <colis> --branch <branche> --commit <SHA>` vérifie la tête distante et l'arbre exact du commit puis complète le rapport. Aucun transfert matériel implicite. Le rapport conserve tailles octets/Mio, SHA, durées de l'exécution, réemploi de simulation, impact firmware et commit distant confirmé.

**OTA de test :** lorsque la fabrication est autorisée pour les essais OTA, après validation automatique ou explicite du HMI et réussite des contrôles TFT, sans nouvelle confirmation intermédiaire, rendre immédiatement les TFT sélectionnés disponibles pour l'OTA sur la branche de test. Remplacer directement le HMI maître natif et les TFT de la version courante dans `nextion/releases/x.x.x/` dans un seul commit, sans activation distincte ; générer localement les TFT concernés dans `binary/` (jamais suivis par Git), mettre à jour leurs seules entrées dans `nextion/ota-published-manifest.json` et vérifier la régénération de `binary/manifest.json` par `pio run -e nextion -t manifest` (ou son orchestrateur Python). Utiliser le connecteur GitHub authentifié et vérifier le commit distant. Aucun essai matériel préalable n'est exigé pour cette publication de test : c'est précisément l'OTA qui permet cet essai. Préserver les modèles non concernés et les releases historiques ; ne pas déclarer l'OTA physique validé avant le retour du propriétaire. Le reçu editor-sync et les preuves lient le SHA-256 du HMI natif aux sources ; le manifeste versionné lie les TFT à leur SHA.

Après tous les contrôles, remplacer les fichiers HMI/TFT de la version courante dans nextion/releases/x.x.x/. Synchroniser l’extraction native dérivée dans nextion/releases/<version>/FlowIO_Nextion_<modèle>-<version>/source et son reçu editor-sync.json ; conserver les preuves de validation par modèle/page sous releases/<version>/FlowIO_Nextion_<modèle>-<version>/validation/. Les PNG dérivés sont placés dans le même dossier HMI sous `previews/` ; les HMI/TFT restent à la racine pour l’OTA. Un unique dossier est utilisé pour le HMI commun 5″/7″. Git conserve seul les versions précédentes ; aucune publication intermédiaire ou copie de sauvegarde du HMI. Les autres versions restent intactes.

Copier les TFT validés dans binary/ et actualiser uniquement les entrées Nextion de binary/manifest.json selon son schéma existant. Préserver firmware/SPIFFS Flow.io et RemoteDisplay. Vérifier les trois entrées Nextion et la correspondance modèle/version/taille/SHA des fichiers effectivement publiés, y compris les fichiers inchangés.

**Règle anti-conflit : aucun fichier de `binary/` ne doit être suivi ou ajouté de force à Git.** Les TFT canoniques restent dans `nextion/releases/`, et la commande manifest reconstruit toutes les copies OTA depuis ces sources, y compris les versions historiques, après un clone/pull. Les deux chemins de publication excluent intégralement `binary/` du commit. Le manifeste HTTP `binary/manifest.json` est généré localement ; le dépôt utilise déjà `nextion/ota-published-manifest.json` comme instantané versionné disponible au clone. La phase 6 met à jour uniquement les entrées Nextion de cet instantané en partant de la dernière base distante. Aucun force-push, aucun contournement skip-worktree/assume-unchanged. En cas de concurrence, reprendre depuis la nouvelle base ; le dossier isolé reste disponible en cas d'échec.

**Exécution :** `hmi_reference.py publish-release --release-stages <dossier 3.5> <dossier 5/7>` (option `--no-publish` pour préparer un colis isolé). Consommer les deux reçus OTA de phase 5, y compris les fabrications inchangées précédemment vérifiées, et les SHA des archives extraites de phase 4. Archiver HMI, extraction intégrale portant le nom du HMI, TFT, aperçus, reçus et manifeste. Préparer puis committer les fichiers dans un worktree Git détaché de la tête distante ; pousser uniquement le commit cohérent. Une version historique existante différente bloque la publication : choisir une nouvelle version de fabrication avant de produire les candidats, jamais renommer un TFT déjà compilé. CI ne publie jamais ; la simulation utilise un dépôt Git isolé.

**Publication depuis ChatGPT :** privilégier le connecteur GitHub authentifié pour la création des blobs (binaires transmis en Base64), de l'arbre et du commit, puis la mise à jour fast-forward de la branche cible avec contrôle de son SHA attendu. Réutiliser les objets Git déjà présents et vérifier les SHA des blobs transférés, y compris HMI/TFT. Ne pas demander une nouvelle authentification Git locale si le connecteur est opérationnel ; ne jamais recompiler pour un problème de transfert. Vérifier le commit effectivement présent sur la branche distante avant d'annoncer la publication. Tous les HMI sont publiés au format natif .HMI, mises à jour comprises, sans ZIP ni mécanisme de lecture ZIP. Si le transfert est limité, utiliser un autre moyen Git autorisé ou signaler le blocage sans modifier le candidat actif. Ce chemin ne contourne aucune validation ni règle de protection des releases.

## Règles communes

- Un orchestrateur unique ; phases conditionnelles ; caches vérifiés par toutes leurs dépendances (outils, entrées, configuration, ressources). Invalider uniquement les résultats affectés ; reprendre au premier contrôle invalide. En cas de doute, recalculer.
- Contrôles économiques avant opérations coûteuses. Mutualiser les vérifications, ne pas redessiner le décor pour le tester. Les scripts exécutent les contrôles détaillés ; ChatGPT intervient pour la conception, les exceptions et la validation manuelle conditionnelle du PNG ; la validation du HMI est automatique si tous les contrôles requis sont au vert.
- Afficher uniquement les fichiers authentiques correspondant au travail en cours, à leur résolution native ; identifier provenance et version. Si inaccessible, signaler le blocage, sans image de substitution. Une proposition exploratoire explicitement demandée n'est pas un fond validé.
- Enchaîner les opérations autorisées jusqu'au résultat, sans confirmations intermédiaires inutiles. Arrêt sur erreur bloquante ou validation requise. Essayer les alternatives autorisées en cas d'échec. Pas de commits de test successifs ni de publication anticipée ; essai local/CI sans promotion.
- Rapports courts aux changements de phase significatifs, sans progression inventée. Rapport final : page, version, fond/SHA, fichiers, tailles octets/Mio, SHA, résultats, durées, caches, validation matérielle et publication. Garder logs, captures natives et tableaux de calibration détaillés comme artefacts, visibles sur anomalie.
- Pour une release complète, les deux HMI et trois TFT attendus sont disponibles et vérifiés, avec archives, preuves et manifeste cohérent. Pour une mise à jour OTA ciblée, seuls le HMI et les TFT concernés sont fabriqués ; les autres modèles et releases sont préservés.

## Exécution économique (mêmes six phases)

Utiliser le [guide court](GUIDE_EXECUTION_HMI.md) pour les commandes et les
points d'arrêt ; la présente procédure reste normative. Ne charger les rapports
JSON complets que sur anomalie. `status` vérifie le dossier de travail ou le
reçu de fabrication, `resume` réutilise les caches exacts ; une confirmation
historique ne constitue pas une vérification actuelle de la tête distante.

Le catalogue des composants provient de l'extraction native vérifiée : il
indexe les objets et PNG existants sans créer une seconde source de vérité.
`import-picture` réutilise automatiquement les fichiers strictement identiques.
La réparation des métadonnées dérivées est automatique et ne valide jamais
une observation à la place du concepteur. Ne pas supprimer automatiquement des
IDs historiques ni corriger une référence ambiguë. Le fichier
`dependency-candidates.json` localise les références littérales à examiner ;
il ne prouve ni l'exhaustivité des dépendances calculées ni leur sémantique.

Après simulation, le modèle de revue prérempli contient les empreintes
exactes et les deux validations à faux. `record-review` nécessite les
observations réelles et le SHA du modèle examiné. `visual-delta` compare les
captures natives de cas identiques (sans autoriser de saut de contrôle),
conserve les PNG complets et produit des zones différentielles à taille native.
Les changements de scénario, d'ordre ou d'état nécessitent toujours la
revue fonctionnelle complète appropriée. Aucun résultat n'est déduit des
seuls pixels identiques.

Phase 6 : `publish-update` utilise Git natif si l'identité locale est
autorisée ; sinon l'adaptateur authentifié
`scripts/publish_update_connector.js` exécute le plan Git vérifié en un
appel côté outil, mémorise les blobs reçus avec leur SHA pour reprendre les
transferts et ne renvoie qu'une synthèse. Aucun secret nouveau, ZIP, force-push
ou modification du HMI maître avant commit cohérent. Les deux transports
revalident la preuve visuelle, le colis, la branche et la base ; la confirmation
distante reste obligatoire avant d'annoncer le succès. Les logs détaillés
restent sur disque. Aucun flash matériel automatique.
