# ARCHIVE — ANCIEN PROCESSUS NEXTION (REMPLACÉ)

**Ce document est conservé uniquement pour l'historique du projet.** À partir du **5 décembre 2026**, il est intégralement remplacé par la [procédure officielle de fabrication HMI/TFT](PROCEDURE_FABRICATION_HMI_TFT.md). Ses anciens intitulés « obligatoire », workflows, directives de génération et méthodes de publication **ne sont plus des instructions à suivre**. Les scripts non encore migrés doivent être adaptés à la nouvelle procédure avant toute fabrication ou publication finale.

---

# Processus obligatoire de conception des écrans Nextion

**Portée : toute modification Nextion**, même cosmétique : page, icône, composant, texte, police, couleur, animation, bouton, commande série, HMI ou TFT. Pour le petit écran : `NX4832K035_011`, 480 × 320, HMI 7.0.0.

**Règle bloquante : ne rien committer ni pousser sur `dev`, et ne pas annoncer « terminé », tant que le build des modifications et la comparaison des vrais PNG à la référence approuvée ne sont pas effectués avec succès.** Les tests pré-commit se font sur la copie de travail ou une branche de test, avant le commit, et non au moyen de commits successifs sur `dev`.


## Verrou contre les anciennes références visuelles (incident du 4 décembre 2026)

**Cause documentée :** le générateur Anime utilisait encore
`nextion/skins/anim-artwork-800x480.avif`, une ancienne composition, alors que
le dernier dessin approuvé avait changé. Des corrections locales, un build
nxwright valide et des tests de pixels relatifs à **cette ancienne image** ont
produit un HMI techniquement sain mais visuellement non conforme. Le workflow
a ensuite committé les HMI/TFT candidats **avant** que la comparaison avec le
véritable dessin approuvé soit déclarée conforme. Ne jamais reproduire cela.

**Deux autorités différentes et complémentaires :**
- Le **HMI officiel/dernier HMI Editor réconcilié** reste la référence technique
  des pages, composants, identifiants, événements et échanges UART/UDP.
- Le **dernier dessin explicitement approuvé par le propriétaire** reste la
  référence graphique de l'aspect souhaité. Un ancien HMI, un ancien artwork,
  un PNG d'une compilation précédente, un dessin généré par hypothèse ou un
  simple nom de fichier contenant « approved » ne remplace jamais cette
  approbation. Préserver Origin, même si la référence visuelle Anime change.

**Verrou 1 — identifier la source AVANT de coder :**
1. Relever le modèle, la page, la résolution, la date/l'identifiant de la
   validation utilisateur et le **fichier exact** correspondant au dernier
   dessin approuvé ; conserver une copie versionnée et non ambiguë (avec son
   SHA-256) dans le dépôt ou un emplacement de travail traçable.
2. Lire le chemin **réellement ouvert par le générateur** (`ARTWORK`,
   `Image.open`, fonds HMI et images des sprites) ; relever son SHA-256.
   Vérifier par inspection de l'image complète qu'il correspond au dessin
   approuvé, pas simplement à ses dimensions, à son nom ou à une portion
   ressemblante. Si l'image du dépôt est périmée, **la remplacer/réconcilier
   AVANT** d'ajouter des retouches ou des tests dérivés.
3. En cas d'image approuvée introuvable, d'ambiguïté entre deux versions ou de
   modification simultanée via Nextion Editor : bloquer la publication,
   préserver toutes les versions et signaler le conflit. On peut expérimenter
   sur une branche de test identifiée, **jamais** conclure à une conformité.
4. Consigner dans un reçu de validation : chemin + SHA-256 de l'image approuvée,
   chemin + SHA-256 de l'artwork réellement chargé, SHA du HMI d'entrée,
   SHA du HMI compilé, modèle(s), état ON/OFF et identifiant du run. Les SHA
   de l'image d'entrée et du PNG final n'ont **pas** à être identiques :
   les objets Nextion dynamiques doivent précisément rester séparés.

**Verrou 2 — comparaison VISUELLE après compilation et AVANT tout commit
de HMI/TFT candidat :**
1. Extraire/reconstruire avec nxwright épinglé, simuler le HMI **réextrait**
   en 800 × 480 pour 5″/7″ (480 × 320 pour 3,5″), enregistrer les PNG natifs
   de toutes les pages modifiées et les états ON/OFF et animations pertinents.
2. Produire une vue **côte à côte de la vraie référence approuvée et du vrai
   PNG natif du HMI en cours**, à échelle identique, sans utiliser comme
   « référence » une image simplement tirée du vieux fond source.
3. Vérifier l'écran entier **zone par zone** : bandeau, date/polices, cadrans,
   pompe, PAC et ses dimensions, doseuses/tuyaux, bidons, compteur et unités,
   vanne, boutons, contours et états ON/OFF. Tout changement géométrique ou
   graphique non demandé est bloquant. Les variations de télémétrie
   (heure, mesures, état réel) sont autorisées **uniquement** si elles sont
   explicitement répertoriées et si la géométrie des champs ne change pas.
4. Inspecter réellement la comparaison. Des assertions de structure, de
   pixels calculés à partir de la **mauvaise** image, un `nxwright check`
   réussi, une CI verte et un SHA-256 TFT valide **ne prouvent pas**
   l'acceptation graphique. Si le résultat ne ressemble pas à l'image
   approuvée : corriger la bonne source, reconstruire, re-simuler et
   recommencer la comparaison **avant commit**.
5. Conserver le PNG comparatif, les captures natives et le reçu dans les
   artefacts du workflow et afficher la comparaison à l'utilisateur. Ne pas
   attribuer la mention « conforme » sans preuve examinée ; distinguer
   validation logicielle, validation visuelle et essai TFT physique.

**Verrou 3 — publication et workflows :**
- **Aucun commit/push automatique de HMI/TFT, même dans
  `nextion/releases/<version>/` sur la branche de travail, avant le feu vert
  visuel ci-dessus.** Un workflow avec `git commit`/`git push` doit
  disposer d'un contrôle explicite de la référence approuvée et du reçu de
  comparaison ; **si le contrôle n'existe pas, désactiver son étape de
  publication automatique**. Générer des artefacts éphémères de test reste
  permis. La permission `contents: write` et un build vert ne constituent
  jamais une autorisation de publier.
- Une demande de type « go », « commit tout » ou « continue jusqu'au bout »
  **n'annule aucun verrou de conformité**. Si l'utilisateur demande
  explicitement une sauvegarde intermédiaire malgré des écarts, l'étiqueter
  clairement *expérimental / non validé*, sans remplacer le candidat
  approuvé ni publier via OTA.
- Les dates ou les valeurs fictives d'un dessin ne sont pas un ordre de les
  graver dans le fond. Garder les vrais champs HMI et leurs mises à jour.
  Pour les régressions, utiliser les mêmes données simulées des deux côtés
  lorsque possible, et protéger les zones dynamiques documentées.

## Fabrication HMI sans redessiner le fond — règle obligatoire (Anime 5″/7″)

**Principe : le dessin approuvé EST le décor ; le HMI pilote ce qui change.**
Le HMI officiel réconcilié reste la référence **technique** (pages, IDs, ordre des
composants, événements, polices, commandes UART/UDP). Le **PNG explicitement
approuvé** est la référence **visuelle** (proportions, couleurs, composition).
Il ne faut pas confondre ces deux rôles.

**INTERDIT :** reconstruire ou réinterpréter le fond en redessinant les objets
avec Pillow, un générateur d'images, des rectangles de substitution ou d'anciens
artworks. Cela inclut la piscine, le canard, les cadrans et leurs couronnes,
la PAC, la pompe, les mini-doseuses, bidons, tuyaux, compteur, vanne, bandeau
et boutons. Le code ne doit pas remanier ces objets pour faire de la place aux
animations : les composants s'adaptent au dessin, **jamais l'inverse**.

### Étapes de fabrication (ordre impératif)

1. **Figer l'image** : partir du PNG original **sans perte** 800 × 480,
   `nextion/skins/anim-approved-20261204.png`, identifié et verrouillé par
   chemin/SHA-256 dans `nextion/skins/ANIM_APPROVED_REFERENCE.json`.
   Inspecter le fichier réellement chargé par `build_anim_candidate.py` ;
   refuser toute version AVIF/JPEG/PNG d'une autre génération.
2. **Copier sans modifier** : créer le fond candidat par copie pixel-exacte.
   Toute retouche statique locale explicitement approuvée (par exemple une
   transition de couleur du cadran pH) doit être isolée dans une routine
   à zone bornée, à partir des **pigments existants**, avec contrôle strict des
   pixels hors zone. Ne jamais fabriquer une nouvelle version complète du fond.
3. **Préparer uniquement les parties dynamiques** : retirer les **exemples
   incrustés** (heure/date, températures, nombres, pourcentages, aiguilles
   non mobiles) dans leurs petites régions exactes ; restituer localement la
   texture sous-jacente. Conserver intégralement le décor voisin, le canard,
   le chrome, les graduations, les bordures, les unités statiques et les
   tuyauteries. Les seules exceptions graphiques sont celles expressément
   validées par l'utilisateur (ex. déplacement local du thermomètre et retrait
   de la vague). **Ne pas agrandir arbitrairement les masques** pour cacher
   un bug.
4. **Superposer les vrais composants Nextion** : valeurs/units/ombrages,
   aiguilles, textes et dates au **même emplacement, à la même taille et avec
   le même style que le dessin approuvé**, en préservant leur association aux
   vraies données Flow.io. Ne pas inscrire d'exemples numériques dans le
   wallpaper. Maintenir les identifiants, les composants tactiles, les événements
   et le protocole de transport existants.
5. **Animer UNIQUEMENT ce qui bouge ou change d'état** : découper les éléments
   originaux (pales de filtration, PAC, rotors des doseuses, robot, spot,
   interrupteurs, levier de vanne) en sprites transparents ou en tuiles
   d'état. Leur emprise doit rester limitée aux pièces mobiles ; jamais aux
   carters, contours ou décors fixes. Les états ON/OFF et les commandes
   ne changent visuellement qu'après confirmation de Flow.io (pas de
   basculement optimiste).
6. **Contrôler le fond avant le gros build** : exécuter
   `python nextion/scripts/visual_reference_gate.py check-source` (commande historique, hors procédure active). Le test graphique spécifique a été supprimé ; utiliser la procédure officielle pour toute nouvelle fabrication.
   L'unique liste des régions modifiables est
   `DYNAMIC_WALLPAPER_REGIONS` dans
   `nextion/scripts/anim_reference_patches.py` (**17 régions au
   4 décembre 2026**, dont le minuscule secteur de couleur pH).
   Les tests comparent tous les autres pixels au PNG approuvé et vérifient
   qu'une altération simulée du carter PAC échoue. Une retouche statique
   bornée doit avoir son propre test de non-débordement.
7. **Construire le véritable HMI** : vérifier d'abord les changements
   éventuels effectués dans Nextion Editor, extraire le HMI officiel
   **exactement** avec le nxwright épinglé, préserver les pages Origin et
   ajouter `pageHomeAnim` (page 10, page 9 réservée). Valider la
   reconstruction et la réextraction, les polices et ressources, les
   événements et les tests Pillow. Simuler les vrais états, animations,
   données absentes et acquittements ; compiler **séparément** les TFT
   `NX8048P050_011` et `NX8048P070_011`.
8. **Comparer AVANT toute publication** : afficher les captures **natives**
   du HMI réextrait à 800 × 480 à côté du **dernier dessin approuvé**.
   Examiner l'écran complet, y compris les détails de l'arc pH à 7,0,
   les jonctions de couleurs, le canard, l'eau, les aiguilles, l'ombre des
   températures, les boutons et leurs états ON/OFF. Une CI verte ne garantit
   pas l'esthétique : refuser les pixels parasites, bandes, raccords
   artificiels, différences de police et pièces redessinées.
9. **Séparer sauvegarde et livraison** : un commit de **sources** demandé
   par l'utilisateur peut sauvegarder le travail (indiquer WIP s'il reste
   des défauts). Un HMI/TFT candidat destiné aux essais n'est enregistré
   dans le dépôt qu'après preuve de validation visuelle ; la publication
   OTA/release reste une décision distincte. Les workflows de candidat
   restent en **lecture seule** et publient uniquement des artefacts
   téléchargeables tant que ce verrou n'est pas explicitement levé.

**Boucle courte pour gagner du temps :**
`PNG approuvé → copie du fond → effacement local des valeurs fictives →
widgets/sprites/événements Nextion → test de non-retouche du fond →
nxwright HMI + simulations → TFT 5″/7″ → comparaison native → validation`.
Le contrôle de provenance et des pixels statiques s'effectue **avant** de
relancer les compilations longues ; seules les versions qui passent ce
contrôle méritent un build complet.

## Référence unique : le HMI officiel

**Règle normative à partir de cette refonte : le HMI versionné dans
`nextion/releases/7.0.0/` est la seule référence de conception.** Les
sources nxwright et les fichiers TFT sont ses dérivés vérifiables.
La procédure détaillée est dans [`HMI_REFERENCE.md`](HMI_REFERENCE.md).

**Modifications via Nextion Editor :** enregistrer le HMI officiel puis
exécuter `pio run -e nextion`. Le pipeline l'extrait avec la version épinglée
de nxwright, en vérifie la reconstruction, simule toutes les pages et compile
les TFT. Après validation, il synchronise les sources nxwright à partir du
HMI, puis publie les TFT et le manifeste. Il ne régénère aucune image native
au moyen des renderers Python durant une compilation normale.

**Modifications ChatGPT ou scripts :** commencer par
`python nextion/scripts/hmi_reference.py prepare --model <MODELE>` pour
extraire le HMI de référence. Ne modifier **que**
`.pio/nextion-hmi-edit/<MODELE>/source/` et appeler ensuite
`python nextion/scripts/hmi_reference.py apply --model <MODELE>`.
Cette procédure vérifie l'absence de changement concurrent du HMI,
reconstruit le **nouveau HMI**, vérifie l'aller-retour et compile les
TFT depuis la décomposition du nouveau HMI. Les scripts renderers peuvent
être appliqués explicitement à cette copie mais ne disposent d'aucune
autorité supérieure au HMI officiel.

**Aucun serveur ni démon local.** La commande standard reste
`pio run -e nextion`, avec conservation du cache lorsqu'aucun contenu
n'a changé. Un vrai conflit sur des sources modifiées indépendamment est
bloquant : on repart d'un nouveau `prepare` afin de préserver les éditions
existantes au lieu de choisir silencieusement un côté.

**Une seule famille HMI 800×480** est conservée pour les 5″ et 7″,
mais leurs TFT sont compilés et validés indépendamment, avec leurs
identifiants matériels natifs. Le 3,5″ conserve son HMI spécifique.

Après réussite de la validation locale (extraction des HMI officiels, contrôle
sans perte avec nxwright, simulations, compilation des trois TFT et vérification
du manifeste), la commande `pio run -e nextion` effectue automatiquement
le commit/push des seuls artefacts Nextion autorisés vers la branche courante.
En cas d'erreur de validation, aucune publication n'est effectuée. Une erreur
de réseau GitHub laisse le commit validé localement pour une prochaine tentative.
Les jobs GitHub Actions en lecture seule n'exécutent pas cette publication.

## Wi-Fi monochrome commun 5″/7″ (30/11/2026)

- `pageHome` conserve son emplacement `(430,6,38,40)` et ses cinq niveaux RSSI :
  déconnecté, point actif, puis un, deux ou trois arcs actifs.
- `picture-0014.png` est un atlas RGBA transparent de 190 × 40 pixels. Les segments
  actifs sont blancs ; les segments inactifs sont gris à environ 44 % d'opacité.
  La source commune et le générateur servent aux deux modèles P-series.
- Avant de dessiner le nouveau niveau, restaurer la découpe du fond à cet
  emplacement pour effacer les anciens arcs et éviter l'accumulation d'alpha.
- Exécuter `test_nextion_800x480_wifi.py` sur la source et sur le HMI reconstruit
  puis réextrait : transparence, nombre d'arcs, niveaux montants/descendants,
  rafraîchissements répétés et retour sur Home. Les bits RSSI 16..18, les
  identifiants des composants et les messages UART/UDP restent inchangés.

## Outil de référence obligatoire : `nxwright`

- **Utiliser exclusivement `nxwright`** pour extraire, vérifier, reconstruire, compiler et inspecter les projets **HMI/TFT des trois tailles** (3,5″, 5″ et 7″). Il s'agit de l'outil de compilation Nextion du projet ; ne pas le remplacer par une génération illustrative, un renommage de TFT, `Nextion2Text` ou un patchage binaire du HMI/TFT.
- Installer et utiliser dans GitHub Actions **la révision épinglée** dans `nextion/scripts/run_nextion.py` (actuellement `e9443a409cc9deb866db7486854fa962d382accc`) ; conserver un environnement Python isolé, et tracer la version utilisée dans les logs.
- Respecter la chaîne `nxwright extract` → `nxwright check` → `nxwright build` → réextraction et contrôle du HMI → `nxwright compile` → `nxwright tft-read`. Les fichiers construits doivent être validés **pour chaque identifiant exact de modèle** avant tout usage sur écran.
- Pour les PNG, privilégier **la simulation headless native de `nxwright`** à la résolution de l'écran, en sauvegardant une capture par page et une comparaison avec la référence approuvée. Identifier clairement ces captures comme **simulations**, non comme photos du TFT physique ; la simulation ne remplace pas les essais tactiles et matériels.
- Toute erreur, limitation de `nxwright` ou différence visuelle bloque la promotion vers `dev` et OTA ; joindre les logs et les artefacts du workflow de validation pour diagnostic.

## Règle impérative de synchronisation 5″ ↔ 7″ (HMI commun 800 × 480)

- **Chaque modification demandée, testée ou corrigée sur le 7″ doit être appliquée immédiatement et intégralement au 5″, et inversement, dans le MÊME changement et AVANT le commit.** Cette règle inclut le dessin, les pages, les boutons et leurs zones tactiles, les événements Nextion, les icônes, animations, couleurs, polices, composants, variables, versions internes (dont `globals.vaVersion.txt`), messages, traductions, échanges série et compatibilité UDP RemoteDisplay. Pas de report « à faire plus tard sur le 5″ ».
- **Source unique obligatoire :** modifier uniquement `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/` pour le projet 800 × 480 commun. Le nom `NX8048P050_011` désigne la **source canonique pour les DEUX tailles**, et non un développement réservé au 5″. Ne pas créer de HMI 7″ indépendant ni dupliquer les images ou la logique par taille.
- **Toujours produire les DEUX TFT lors de la MÊME compilation `nxwright`** : `FlowIO_Nextion_NX8048P050_011-7.0.0.tft` pour le 5″, `FlowIO_Nextion_NX8048P070_011-7.0.0.tft` pour le 7″. Seul l'identifiant matériel interne est spécifique au modèle. Ne jamais copier/renommer un TFT pour changer de taille.
- **Un changement n'est prêt pour `dev` que si les deux compilations réussissent ensemble :** vérifier `nxwright check/build/compile/tft-read`, modèle intégré, 800 × 480, SHA-256, tailles, contenu des pages et des événements, PNG simulés de **toutes les pages**, ainsi que l'absence de régression du protocole UART/UDP. Tester systématiquement les deux artefacts dans GitHub Actions, même si les essais sur écran réel ne sont effectués que sur le 7″ dans l'immédiat.
- **Versions et correctifs :** toute correction du 7″ (par exemple `6.0.0` → `7.0.0` dans le HMI, ou `pco2`) doit être présente dans la source commune et donc dans **les deux TFT recompilés au même niveau de version**. Ne jamais laisser un TFT 5″ de la version précédente à côté d'un nouveau 7″ dans les fichiers candidats.
- **Tests matériels et publication OTA distincts :** le 7″ est testé par le propriétaire du dépôt ; le 5″ sera testé ensuite par Christophe. Cette différence de calendrier ne justifie **aucune différence de code ou de compilation**. Le 5″ reste candidat non validé physiquement jusqu'à son essai ; une publication OTA définitive exige sa validation séparée et ne doit pas être présentée comme déjà acquise.
- **Références :** les directives officielles sont dans le présent document ; la source commune et ses candidats sont sous `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/`. Le dossier historique `nextion/800x480/` n'est ni une source ni une entrée de build et doit rester absent pour éviter une seconde documentation périmée.

## Rôle de `dev` et publication des trois TFT de test

- **La branche `stephdust/dev` est une branche de développement et de TEST**, et non la release définitive de Christophe. Après validation logicielle `nxwright` des deux TFT 800 × 480, enregistrer **sur `dev`** le HMI commun `FlowIO_Nextion_NX8048P050_011-7.0.0.HMI` et **les deux TFT 5″/7″** dans `nextion/releases/7.0.0/`, exactement comme le HMI/TFT du 3,5″ ; sauvegarder aussi les vrais PNG simulés par page.
- **Dans `binary/`, publier les trois TFT ensemble** via l'export local et `binary/manifest.json` : `NX4832K035_011`, `NX8048P050_011`, `NX8048P070_011`, chacun en 7.0.0 avec modèle, taille et SHA-256 vérifiés. Ne pas exclure le 5″ du manifeste au seul motif qu'il n'a pas encore pu être essayé sur matériel : c'est justement le rôle de `dev` de permettre ces tests.
- `pio run -e nextion` compile **le 3,5″** et exporte aussi les deux TFT 800 × 480 déjà validés et versionnés sous `releases/7.0.0/`. Le pipeline distinct `nxwright` 5″/7″ les compile **systématiquement ensemble** et met à jour leur release de test après contrôle du HMI et des PNG. `pio run -e nextion -t manifest` réalise la copie et le manifeste sans recompilation.
- **Ne pas confondre présence dans `releases/7.0.0/` sur `dev` avec validation sur les écrans réels ni avec publication sur la branche amont de Christophe.** Le propriétaire teste le 7″ ; Christophe testera ensuite le 5″. Conserver ces deux statuts indépendants avant toute promotion amont/diffusion définitive. Conserver les protections d'identité matérielle, d'intégrité et de PSRAM lors des mises à jour OTA.

## Nettoyage des composants Nextion 800 × 480 — avertissements d'overlap

- Sur le HMI commun 5″/7″, ne jamais conserver de boutons factices (`bDummy*`) servant de doublons graphiques ou tactiles à `bPrev`, `bNext`, `bBack`. Les composants réels sont visibles et leur toucher activé/désactivé par le firmware (`vis` / `tsw`) : un doublon ne doit pas recouvrir leur surface et générer un avertissement Nextion Editor.
- Sur `pageCfgMenu` et `pageAlarms`, les six composants superflus historiques (`bDummy1/2/3` pour chaque page) ont été retirés. Supprimer également leurs six commandes `tsw` / `vis` devenues invalides, tout en préservant **les types, noms, événements `.up`, trames `printh` et identifiants** des vrais boutons `bPrev`, `bNext` et `bBack`. Les coordonnées ne peuvent être changées qu'avec un test explicite de la nouvelle grille partagée et des zones tactiles.
- À chaque modification, exécuter `python nextion/scripts/test_nextion_800x480_no_dummy_overlap.py`, compiler les deux cibles dans le même workflow, puis contrôler les véritables PNG de `pageCfgMenu` et `pageAlarms`. Le comparateur vérifie les métadonnées de tous les composants, préserve les attributs autres que la géométrie et n'autorise des différences de pixels **que dans les rectangles avant/après des composants explicitement déplacés**, et des anciens dummies — jamais des changements arbitraires du décor.
- **Ne pas supprimer les autres superpositions intentionnelles sans preuve d'inutilité** : fonds, jauges et aiguilles, champs éditables et leurs boutons de ligne, états des claviers et composants exploités via des noms dynamiques par Flow.io peuvent légalement occuper une même surface. Une absence de référence littérale dans un fichier `.nx` ne prouve pas qu'un composant est inutile ; inspecter également `NextionDriver`, les autres pages, les variables dynamiques et les événements tactiles.
- Ces contrôles statiques et simulations ne remplacent pas une recompilation dans le Nextion Editor ni un essai du 7″ physique ; conserver les deux cibles (5″ et 7″) synchronisées même si seul le 7″ est disponible pour l'essai immédiat.

## Grille commune `pageCfgMenu` / `pageAlarms` — disposition 800 × 480

- **Même HMI pour 5″ et 7″, deux TFT compilés ensemble**. Les deux pages affichent six rangées de **54 px de hauteur** à `y = 50 + 56 × i` pour `i = 0..5` : une table de 764 px de largeur (`x=18..781`), sous l'en-tête `tPath x=18,y=2,w=764,h=40`.
- **Configuration :** étiquettes `tL0..5` de `x=20` à `443`, valeurs `tV0..5` de `x=444` à `703` (largeur de valeur 260 px préservée), boutons d'action `bR0..5` de `x=704` à `779`. Les composants ne doivent pas se recouvrir.
- **Alarmes :** étiquettes `tL0..5` de `x=20` à `583`, états `tV0..5` de `x=584` à `703`, action `bR0..5` de `x=704` à `779`.
- **Tous les boutons au bas de l'écran :** `y=395,h=64`. Accueil `bHome x=18`, Retour `bBack x=102`, Précédent `bPrev x=266`, Suivant `bNext x=464`, Valider `bValid x=712` ; **le bouton `bHelp` est supprimé de la page Alarmes** (retour Accueil déjà assuré par `bHome`). Le firmware conserve la maîtrise de `vis` / `tsw` et les événements `printh` restent identiques. Ne pas supprimer un bouton seulement parce qu'un autre workflow l'utilise rarement.
- **Pagination strictement centrée** entre les deux flèches : `nPage x=344,w=38`, séparateur `t0 x=382,w=34`, `nPages x=416,w=38`, donc centre à `x=399`. Aucun chevauchement avec les vrais boutons ni avec la table ; aucun changement à la barre de redémarrage `jReboot` en bas.
- Le test de structure `test_nextion_800x480_no_dummy_overlap.py` verrouille cette disposition, et la simulation nxwright vérifie les neuf pages ainsi que les changements de pixels restreints aux rectangles autorisés. Faire contrôler ensuite le toucher réel du 7″ ; Christophe vérifiera le 5″ plus tard.

## Bouton Reboot dédié — pageCfgMenu du HMI commun 5″/7″

- **Accueil (`bHome`) n'arme jamais le redémarrage** : un appui normal renvoie directement à `pageHome`. L'ancien appui long de 5 secondes sur `bHome` est supprimé.
- **Bouton dédié `bReboot`** : en bas de `pageCfgMenu`, `x=550,y=395,w=140,h=64`, texte `REBOOT`, fond opaque (`sta=1`) et bordure rouge contrastée : ce doit être un vrai bouton encadré, **pas** un texte flottant sur le fond. Il ne recouvre ni `bNext`, ni la pagination centrée, ni `bValid`. Sa présence ne requiert aucune modification de l'autre page `pageAlarms`.
- **Protection contre les appuis involontaires** : maintenir le bouton pendant environ **2 secondes** (`tmReboot.tim=100` ms, 20 incréments de `jReboot.val+=5`). La barre `jReboot` est située **juste sous le bouton** (`x=550,y=461,w=140,h=5`) et représente la progression de l'appui. Relâcher avant le seuil annule et remet la barre à zéro. Un appui long validé ouvre la page `pageReboot` déjà existante.
- **Confirmation conservée** : `pageReboot` affiche le compte à rebours de dix secondes et le bouton `Annuler`. Le protocole `printh 23 03 60 10 01` et les mécanismes de reboot existants sont inchangés.
- **Source unique** : intégrer la même modification au HMI commun des deux tailles **dans la même PR** et compiler séparément les TFT du 5″ (`NX8048P050_011`) et du 7″ (`NX8048P070_011`). Ne pas toucher au 3,5″ déjà validé.
- **Contrôles pré-commit** : tester l'absence de `on bHome.down`, les deux événements de `bReboot`, les positions du footer, la durée de maintien, la remise à zéro après relâchement, les vrais PNG `nxwright` et la compatibilité des deux TFT. Aucune commande UART/UDP nouvelle : pas de correctif nécessaire dans Flow.io-RemoteDisplay pour ce seul changement purement local au HMI.

## Correctif suite aux essais réels du Nextion 7″ — affichage permanent et footer complet

- **Pourquoi le premier correctif ne suffisait pas** : le 7″ réel a montré des icônes de température disparues et des rangées incomplètes malgré une simulation `nxwright` réussie. Les anciennes commandes `xpic` dessinées ponctuellement dans le HMI ou envoyées par Flow.io pouvaient être masquées au redessin, ignorées selon le modèle ou remplacées par un composant rafraîchi plus tard. Il faut remplacer ces dépendances par **des composants `picture` permanents**, dessinés par le HMI, visibles au chargement comme après `wake`.
- **`pageHome`** : `tIconWT` et `t1` sont désormais de vrais composants `picture` (respectivement `picture-0018.png` goutte cyan et `picture-0019.png` nuage/soleil coloré), aux positions exactes `(506,6,40,40)` et `(647,7,40,40)`. Ne jamais exécuter `vis tIconWT,0` ou `vis t1,0` ni un dessin `xpic` pour ces deux valeurs. Préserver les valeurs de température et le RSSI Wi-Fi validé.
- **`pageCfgMenu` et `pageAlarms`** : six lignes `y=50+56×i`, `h=54`, dernière ligne terminée à `y=384`. Le premier objet `tBckGround` devient un **composant image** `(18,47,764,337)`, intégrant les six prolongements de lignes jusqu'à `x=780` : `picture-0020.png` pour Config, `picture-0021.png` pour Alarmes. Les composants de ligne existants restent présents avec leurs noms, leurs valeurs, leur pagination et leurs événements tactiles.
- **Protocole Flow.io** : supprimer les commandes `xpic` de prolongement envoyées par `NextionDriver.cpp`, ainsi que les branches conditionnelles liées aux modèles, devenues inutiles. Le firmware continue d'afficher les vrais champs de valeur et d'activer/désactiver les touches. **Plus aucune commande de dessin dynamique n'est nécessaire** pour obtenir six lignes complètes sur 5″ ou 7″, y compris via l'afficheur UDP distant.
- **Pourquoi les contours des boutons étaient encore tronqués** : les boutons historiques sont des boutons à fond image (`sta=2`) qui utilisaient `picture-0002/0003`, avec des contours dessinés pour une géométrie historique. Leur déplacement laissait leurs bordures inférieures tronquées malgré la marge. **Ne pas remplacer par deux images 800×480** : un bouton Nextion `sta=2` consomme une image de sa propre taille, en la lisant à partir de `(0,0)` ; des fonds plein écran produisent alors des carrés noirs. Le correctif utilise **12 images de 70×54 pixels, une paire normal/appuyé par position de bouton**, `picture-0022` à `picture-0033`, précomposées avec le fond piscine exact et une bordure arrondie complète. `picture-0022/23` = Accueil, `24/25` = Retour, `26/27` = Précédent, `28/29` = Suivant, `30/31` = anciennes images Aide **non affichées mais conservées pour stabilité des identifiants**, `32/33` = Valider.
- **Footer commun** : Home, Back, Prev, Next, Valid, Reboot sur Config (aucun bouton Help sur Alarmes), pagination et nombres sont tous à `y=393,h=54` ; bord inférieur à `y=447`, marge de **33 px sur un écran de 480 px**. Les boutons icônes référencent `picture-0022/0023`. Reboot garde son bouton coloré indépendant, le maintien de 2 s et la page de confirmation 10 s ; la barre `jReboot` passe à `y=449,h=5`. Les positions tactiles et les événements Nextion restent cohérents. Vérifier visuellement les coins et le trait **inférieur** de chaque bouton.
- **Génération/validation** : générer les images via `nextion/scripts/render_nextion_800x480_ui_assets.py`, sauvegarder toutes les images `picture-0018..0033` dans la source, recompiler séparément les deux TFT depuis **le même HMI**, simuler les neuf pages avec `nxwright` et vérifier les captures. Réaliser aussi la compilation ESP32-S3 car `NextionDriver.cpp` change. Les simulations seules ne certifient pas le fonctionnement sur le 7″ réel ; le 5″ est testé par Christophe ultérieurement.

## Suppression du bouton Help sur Alarmes (30/11/2026)

- Sur la source commune 800 × 480 (`pageAlarms`), supprimer le composant `bHelp` et son événement `on bHelp.up` : il ne faisait que revenir sur `pageHome`, déjà disponible via `bHome`.
- Préserver tous les autres objets (dont `bHome`, `bBack`, `bValid`, `bPrev`, `bNext`, pagination et six lignes), leurs coordonnées, commandes `printh`, identifiants et zones tactiles ; ne rien modifier sur `pageCfgMenu`.
- Dans les aperçus, ne pas dessiner le Help supprimé. Conserver les anciennes images `picture-0030/0031` dans la banque d’assets pour ne pas modifier la numérotation des autres images.
- Vérifier le retrait du composant **et** de son événement dans les tests de géométrie et dans la comparaison de la source HMI historique avec le HMI reconstruit. Compiler les deux TFT matériels à partir de la seule source commune et comparer les vrais PNG avant intégration à `dev`.

## Validation matérielle différée : Nextion 5″ et 7″ (29/11/2026)

- **Deux modèles conservés à chaque évolution du HMI commun 800 × 480** : un seul HMI éditable, mais deux TFT compilés distinctement (`NX8048P050_011` et `NX8048P070_011`). Aucun changement destiné au 7″ ne doit écarter, renommer ou omettre le 5″ du pipeline, et inversement.
- **7″ — validation matérielle par le propriétaire du dépôt** : il dispose du Nextion 7″ et effectue les essais physiques au fil des versions. Statut actuel : **en cours de test**, ne pas annoncer « validé sur matériel » avant son retour.
- **5″ — validation matérielle ultérieure par Christophe** : le propriétaire du dépôt ne possède pas ce modèle. Christophe fera ses essais 5″ après finalisation des modifications communes. Statut actuel : **en attente de validation matérielle**.
- **À chaque modification** : exécuter `nxwright` et les tests GitHub Actions pour **les deux TFT**, vérifier leurs modèles internes, intégrité, taille, contrôles et les PNG simulés 800 × 480. Conserver les deux artefacts sur le dépôt même si seul le 7″ peut être testé physiquement immédiatement.
- **Suivi distinct par écran** : consigner « compilation 5″ OK / test matériel 5″ en attente » et « compilation 7″ OK / test matériel 7″ [en cours/OK/échec] » sans transférer automatiquement une validation physique d'un modèle à l'autre.
- **Publication et tests** : l'absence temporaire d'un 5″ ne bloque pas le développement ni les essais du 7″, mais **ne jamais prétendre que le 5″ a été validé physiquement**. Ne pas publier de TFT 5″ comme version matérielle définitivement validée avant le retour de Christophe. Préserver la distinction entre artefacts candidats, tests logiciels et releases OTA.
- Pour chaque modèle, contrôler au minimum démarrage, affichage de toutes les pages, navigation/tactile, rafraîchissement après veille, valeurs et couleurs dynamiques pH/ORP, et compatibilité **UART local / UDP RemoteDisplay** selon le raccordement applicable.

## Compilation distante obligatoire lorsque l'environnement local est indisponible (GitHub Actions)

- **Ne pas transférer la compilation sur le PC de l'utilisateur** : si l'assistant dispose d'un accès au dépôt GitHub mais ne peut pas récupérer le gros HMI binaire, installer le compilateur ou exécuter PlatformIO dans son propre environnement, utiliser **GitHub Actions dans le dépôt** comme environnement de compilation. L'accès GitHub seul ne constitue pas une preuve de compilation.
- Préparer si nécessaire un workflow `workflow_dispatch` dédié, avec sources et outils versionnés, sur **une branche de test** ou une PR ; utiliser l'environnement GitHub Actions pour lire le HMI binaire déjà présent dans le dépôt et installer la version **épinglée** de nxwright. Ne pas modifier automatiquement les releases ni `binary/manifest.json`.
- Pour le HMI commun historique **5″/7″ 800 × 480**, repartir du HMI original 6.0.0, l'extraire et conserver intégralement pages, images, polices, composants, événements et commandes. Construire la version 7.0.0 **sans retouche graphique**, depuis **une seule source éditable**, mais compiler **deux TFT indépendants** : `NX8048P050_011` et `NX8048P070_011`. Vérifier les identifiants matériels intégrés : renommer un TFT ne le convertit pas en autre modèle.
- Dans le job : vérifier les dépendances, lancer les tests, `nxwright extract/check/build/compile/tft-read`, valider HMI réextrait, résolution, identifiants matériels, taille, SHA-256 et codes de sortie. **Produire les véritables PNG de prévisualisation de toutes les pages en 800 × 480** depuis les ressources HMI construites ; si l'outil ne fournit pas de rendu fidèle, signaler explicitement cette limite et ne pas fabriquer de dessin de substitution.
- Publier dans les **artifacts du run GitHub Actions** les deux TFT, le HMI commun, tous les PNG par nom de page, les logs de compilation et un rapport de vérification ; les artifacts doivent être consultables **avant** toute promotion sur `dev`.
- **Afficher à l'utilisateur les PNG réellement générés**, comparer à la référence 6.0.0 et demander sa validation visuelle avant les essais sur les écrans physiques. Une capture PIL est identifiée comme prévisualisation et ne garantit ni les polices réelles ni les zones tactiles.
- **Ne pousser sur `dev` les modifications HMI / TFT / scripts de production qu'après** succès de la compilation distante, contrôles et validation des PNG. Une branche de test / PR et ses artifacts sont autorisés pour préparer cette validation. Ne jamais annoncer une compilation « simulée » comme réussie lorsque le workflow n'a pas été exécuté.
- Vérifier aussi les chemins **UART local et UDP RemoteDisplay** et documenter si `stephdust/Flow.io-RemoteDisplay` nécessite une adaptation. Les essais sur matériel restent distincts et nécessaires avant publication OTA définitive.
- `pio run -e nextion` reste la compilation du **3,5″** ; ne pas l'utiliser comme preuve que les TFT 5″/7″ ont été construits. Utiliser leur pipeline 800 × 480 distinct.

## 1. Figer les exigences
- Identifier le modèle, la version, la résolution, les pages, les fonctions à préserver et les changements demandés.
- Conserver le **dernier PNG / capture explicitement approuvé par l'utilisateur** comme référence. Avant toute retouche, identifier le fichier exact, enregistrer son SHA-256 et vérifier que le générateur charge bien cette version (verrous 1 à 3 ci-dessus). Une ancienne illustration ou un PNG de CI précédent ne peuvent pas servir de référence de substitution.
- Lister les critères précis : fond, couleurs, taille des textes, retours à la ligne, centrage, marges, icônes, états ON/OFF, positions et fonctions tactiles.

## 2. Modifier uniquement les sources réellement utilisées
- Éditer les sources `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/` et les générateurs `nextion/scripts/` pour le petit écran. Ne pas corriger le HMI/TFT par patch binaire.
- Préserver les IDs/ordres des composants, les événements `.down/.up`, variables, timers et échanges ESP32, sauf changement intentionnel et testé.
- **Un hotspot n'affiche pas d'icône.** Contrôler qu'une image visible est bien affectée à un vrai composant Nextion, et non uniquement insérée dans le PNG de simulation. Une étiquette ou image superposée peut intercepter le tactile : vérifier aussi ses événements.
- Vérifier les deux images réellement associées au HMI pour ON/OFF, avec une différence perceptible en 480 × 320.
- Dimensionner les rectangles de texte selon la police **réellement intégrée au HMI**. Vérifier les accents, lignes longues, centrage de chaque ligne et absence de rognage.

## 3. Simuler et compiler complètement AVANT commit

Depuis la racine du dépôt, sur les changements **non committés** :

```bash
set -o pipefail
pio run -e nextion 2>&1 | tee /tmp/flowio-nextion.log
```

Le test doit aller jusqu'à : tests Python → génération des sprites et aperçus → `nxwright check` → `nxwright build` → extraction/validation du HMI → `nxwright compile` → lecture du TFT → contrôle du manifeste, **sans aucune erreur**.

Vérifier concrètement les sorties du petit Nextion :

```text
.pio/nextion-output/FlowIO_Nextion_NX4832K035_011-7.0.0.HMI
.pio/nextion-output/FlowIO_Nextion_NX4832K035_011-7.0.0.tft
.pio/nextion-output/NX4832K035_011/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHome.png
.pio/nextion-output/NX4832K035_011/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0-pageHomeSwtch.png
```

**Attention :** `pio run -e nextion -t manifest` ne compile pas. `pio run` standard compile aussi le firmware ESP32 : une réussite Nextion ne prouve pas une réussite ESP32, et inversement. Compiler aussi l'ESP32 quand la modification l'exige.

## 4. Comparer les vrais PNG compilés à la référence approuvée — étape bloquante

1. **Ouvrir chaque PNG généré par cette compilation à la taille native** et le placer **côte à côte** avec la dernière capture réelle approuvée par l'utilisateur. Un PNG précédent généré avec des erreurs **n'est pas une référence à répliquer**.
2. Contrôler les positions, le centrage, les marges, les tailles d'icônes, la couleur du fond, les contrastes, la disposition des commandes, les libellés complets, les retours à la ligne et toute superposition. **En particulier, pour pageCfgMenu, chaque rangée doit être un seul bouton visuel de 470 pixels : aucune capsule de valeur de 185 pixels.** Les données fictives de prévisualisation sont acceptées si elles sont clairement identifiées comme telles.
3. Vérifier séparément les rendus **ON et OFF**, lisibles à la résolution finale. Tester l'absence de disparition de l'icône après changement d'état et retour de veille.
4. Vérifier que les composants compilés dans le HMI **affichent vraiment** les icônes et polices correspondantes. Un PNG PIL correct ne garantit pas la visibilité d'un composant sur Nextion.
5. Contrôler dans Nextion Editor / un simulateur adapté les aspects que le PNG PIL ne reproduit pas fidèlement, notamment la police exacte et les événements. Si un tel contrôle n'est pas disponible, le déclarer **non vérifié**.
6. **Si un écart existe : corriger → recompiler → regénérer le PNG → recommencer la comparaison**, avant tout commit.

Les tests automatiques de pixels et de structure sont nécessaires, mais **ne remplacent jamais** cette inspection côte à côte avec le design validé. Le test `test_nextion_cfg_preview.py` compare maintenant le bitmap OFF du champ de valeur à la **découpe exacte du bouton pleine largeur** dans le fond. Une ancienne capsule de 185 pixels doit faire échouer le test, même si la compilation TFT réussit. La géométrie des hotspots de 470 pixels et les gestionnaires de toucher du texte sont testés séparément : un résultat d'image ne prouve pas l'ergonomie tactile.

## 5. Vérifier les comportements et les régressions
- Tester le fonctionnement des boutons, les couches d'objets, les handlers tactiles, Home, les commandes série, les états, les timers, les animations, les changements de page et la veille/réveil.
- Exécuter les tests `nextion/scripts/test_nextion_*.py` concernés et inspecter les échecs. Ne jamais affaiblir une assertion seulement pour obtenir un `PASS` ; vérifier le comportement attendu.
- **Compatibilité Python/Pillow (2027 et versions ultérieures) — contrôle obligatoire à chaque modification :** exécuter `python nextion/scripts/test_nextion_pillow_compat.py` (également appelé automatiquement par `pio run -e nextion` et dans la CI). Vérifier que les scripts n'emploient pas d'API Pillow obsolète ou dépréciée : notamment `Image.getdata()` (remplacer par `getpixel()` pour des coordonnées connues ou `get_flattened_data()` si disponible et adapté), `Image.ANTIALIAS` (remplacer par `Image.Resampling.LANCZOS`), `ImageFont.getsize()` et `ImageDraw.textsize()` (utiliser les méthodes `*bbox` / `*length` adaptées).
- **Hiérarchie ConfigStore partagée :** pour toute modification de navigation ou de module, modifier exclusivement les métadonnées `cfg_tree_aliases` et `cfg_tree_virtual_branches` dans les fichiers `src/Modules/**/text/cfgmods.fr.json`. Le firmware Nextion et l'interface Web sont générés depuis la même liste résolue. Exécuter `python scripts/tests/test_hmi_config_hierarchy.py`, contrôler les dossiers virtuels et le rendu sur l'écran réel ; ne jamais maintenir une seconde table de chemins C++ (voir `docs/core/nextion-configstore-hierarchy.md`).
- **Double transport Nextion UART / UDP :** dès qu'une page, un bouton, un événement ou le menu ConfigStore change, vérifier **les deux chemins**. Flow.io reste l'unique propriétaire de `ConfigMenuModel` : le dépôt `Flow.io-RemoteDisplay` ne doit contenir aucune copie de la liste des modules/alias. Vérifier `HmiUdpProtocol.h/.cpp` entre les deux dépôts, les six lignes du `ConfigViewSnapshot`, les `HmiEvent` de navigation et de saisie avec `contextRef`, le retour du clavier sur la même page, ainsi que l'affichage des boutons actifs/inactifs sur les TFT 6.0.0 et 7.0.0. Exécuter `python scripts/tests/test_hmi_udp_remote_compat.py --remote-root /chemin/Flow.io-RemoteDisplay --patched` après application du patch FCD, puis compiler **les deux firmwares**. Le test et la compilation CI ne remplacent pas un essai sur matériel réel. Voir `docs/core/nextion-configstore-hierarchy.md`.
- **Suivi obligatoire du projet Nextion Remote UDP (`stephdust/Flow.io-RemoteDisplay`) :** à **chaque modification Nextion ou HMI côté Flow.io** (pages, composants, commandes UART, événements tactiles, menu ConfigStore, protocole UDP, versions TFT), examiner systématiquement les conséquences sur ce dépôt distant, comparer ses implémentations et sa documentation à celles de Flow.io et décider explicitement **« mise à jour nécessaire » ou « aucun changement nécessaire »**. Si nécessaire, **adapter, tester, compiler, committer et mettre à jour la documentation du dépôt RemoteDisplay** en parallèle du correctif Flow.io, puis vérifier l'interopérabilité UART local / UDP distant et les versions 3,5″/5″/7″. Si le dépôt distant n'est pas accessible en écriture, signaler le blocage, préparer le patch/PR et **ne jamais annoncer les deux projets synchronisés** tant que le correctif distant n'a pas été intégré. Éviter toute seconde liste d'alias ConfigStore dans RemoteDisplay.
- **Lire les avertissements** `DeprecationWarning`/`FutureWarning` des scripts de rendu, tests et compilation : les traiter comme un point à résoudre avant publication, **ne jamais masquer** un avertissement avec un filtre, une suppression de logs ou un test affaibli. Le contrôle statique couvre les appels connus dans nos scripts ; il ne remplace pas l'inspection des avertissements provenant de nouvelles API ou dépendances. Vérifier les versions Python/Pillow effectivement utilisées sur le PC et en CI.
- Contrôler `git diff` et les artefacts : aucune modification non demandée d'autres modèles, aucun PNG dans `binary/`, pas de source HMI dirty par la compilation.

## 6. Autorisation de commit (les sept conditions sont requises)
- [ ] Sources/identifiants/commandes préservés ou changements explicitement documentés.
- [ ] **Compilation réellement exécutée sur les modifications non committées, et réussie.**
- [ ] **Dernière référence graphique approuvée identifiée (chemin + SHA-256), source effectivement chargée vérifiée, et PNG natif compilé de chaque page/état modifié ouvert et comparé côte à côte au dessin approuvé ; reçu et écarts documentés.**
- [ ] Rendu jugé conforme : vrais objets graphiques, boutons visuellement pleine largeur (pas seulement zones tactiles), bonnes polices, textes centrés et lisibles, deux états contrastés, aucun chevauchement.
- [ ] Tests de comportement et de non-régression effectués dans la mesure possible ; limitations signalées.
- [ ] **Impact sur Nextion Remote UDP vérifié :** décision « modification nécessaire / non nécessaire » documentée. Si nécessaire, correctif intégré et compilé dans `stephdust/Flow.io-RemoteDisplay`, ou dépendance non résolue clairement signalée sans revendiquer une compatibilité complète.
- [ ] **Compatibilité Python/Pillow vérifiée :** test `test_nextion_pillow_compat.py` réussi, aucun avertissement de dépréciation non traité dans les logs, et aucune API vouée à disparaître dans les versions futures (notamment Pillow 14).

**Si une condition n'est pas remplie ou vérifiable : aucun commit.** Corriger avant publication ou expliquer le blocage ; ne pas prétendre avoir simulé un environnement inaccessible. Après les sept feux verts : commit → CI GitHub → contrôle des logs → promotion des sorties prévues. La validation sur le **Nextion physique** reste distincte et ne doit pas être revendiquée sans test matériel.

## 7. Si la compilation de l'utilisateur échoue malgré un CI vert

Demander/relever immédiatement : commande exacte (`pio run` ou `pio run -e nextion`), **première erreur** complète, branche et SHA local (`git rev-parse --short HEAD`), version Python et PlatformIO. Reproduire le chemin local si possible ou signaler ce qui n'a pas pu être reproduit. **Ne pas confondre succès CI Linux et succès sur le PC de l'utilisateur.** Ne pas changer le code par hypothèse ni annoncer « tout compile » sans son erreur locale.

## PageHome 3,5″ — design approuvé et tests bloquants (28/11/2026)

- Fond bleu nuit uni `#041225`, avec **deux fines lignes horizontales** en haut de page, sans gradient ou panneau additionnel. Contrôler le véritable PNG généré à 480 × 320 face à l'image de référence approuvée ; un simple comparatif au dernier PNG de travail est insuffisant.
- Logo Flow.io : utiliser les vraies trois vagues du dépôt ; date, heure et Wi-Fi pilotés par l'ESP32. Le RSSI conserve ses niveaux couleur déjà validés : gris hors ligne, rouge/faible, jaune/moyen, cyan/bon, vert/fort.
- Deux grandes jauges circulaires 3D pH et ORP. **Code couleur conservé** : rouge – jaune – **vert** – jaune – rouge, le vert centré sur la consigne. Les aiguilles sont dynamiques, jamais figées dans le PNG. Conserver le calcul d'origine de l'ESP32 `gaugePercentFromSetpoint_` (0..280, consigne ±30 %) pour le pH et l'ORP ; un décor « vert » ne constitue pas un résultat de mesure valide.
- Pompe centrale : l'unique zone tactile `m1` couvre le rotor réel (70 × 70 pixels). L'appui conserve `printh 23 03 60 09 01` et les sécurités Flow.io. `tmAnim` reste à **50 ms** et suit exclusivement le bit d'état `globals.vaStates` correspondant à la filtration réellement en route : 10 images de rotation lorsque la pompe fonctionne, frame 0 à l'arrêt, même après un redémarrage ou un refus de démarrer. Les pales sont centrées sur le corps du moteur 3D.
- Température de l'eau au-dessus du moteur et température extérieure, avec thermomètre et **nuage** (sans texte « Air Temperature ») sous le moteur. Garder les valeurs natives, ni constantes ni fixées dans le HMI, pour préserver la publication et les règles de validité de Flow.io.
- Trois boutons visuellement **carrés 3D**, plus petits que les jauges : `Paramètres` à gauche → configuration (b0), `Alarm` au centre (b1) → alarmes (vert normal/rouge si alerte), `Fonctions` à droite (m0) → fonctions. Les trois textes doivent apparaître DANS les boutons, pas à l'extérieur ; aucune zone tactile ne doit recouvrir une jauge.
- Vérifier les tests statiques et les pixels du véritable atlas et du PNG : `test_nextion_gauges.py`, `test_nextion_animation.py`, `test_nextion_footer_touch.py`, `test_nextion_outdoor_temp.py`, `test_nextion_preview_layout.py`, `test_nextion_turbine_3d.py`, `test_nextion_wifi_rssi.py` et `test_nextion_wake.py`. Vérifier ensuite `pio run -e nextion`, extraction nxwright HMI/TFT et comparaison des fichiers générés, puis essais tactiles physiques en UART et UDP.
- **Aucun commit sur dev** si le PNG ne montre pas le design demandé ou si une compilation/test échoue. Le PNG Pillow reste une prévisualisation, **pas** un simulateur de touches ni une mesure réelle du matériel. Conserver le Nextion 5″/7″ et les protocoles UART/UDP inchangés.

## PageHome — contrôle des icônes et échelles physiques (28/11/2026)

- **Température eau** : petit thermomètre à mercure rouge **immergé**, les deux crêtes des vagues cyan/bleu passent devant le bas de la tige ; la valeur est un composant Nextion vivant et non un texte dans l'illustration. **Température extérieure** : thermomètre rouge séparé et nuage blanc. Montrer les deux icônes agrandies à partir du PNG réellement compilé, pas depuis une illustration indépendante.
- **Jauges** : les secteurs pH ont les bornes 6,5 / 7,0 / 7,7 / 8,0 (rouge, orange, vert, orange, rouge ; orange supérieur jusqu'à 8,0 inclus). Les secteurs ORP ont les bornes 600 / 650 / 750 / 800 mV (seuils d'ergonomie, non seuils réglementaires universels). Les zones doivent être épaisses, proportionnelles à leurs véritables intervalles et contrôlées directement dans l'atlas compilé. Les chiffres d'échelle sont dessinés **à l'intérieur et sous les anneaux** à un rayon de 46px, jamais superposés aux couleurs.
- **Couplage valeur/position de l'aiguille** : écran 3,5″ V7 utilise l'échelle linéaire pH 6,0 à 8,5 et ORP 550 à 850 mV du firmware Flow.io ; 0..280 correspond à la même plage que l'image. Le vieux calcul relatif à la consigne est conservé pour écrans 5″/7″ V6 et V2. Vérifier UART local, UDP distant, et les transitions sur les bornes avant validation réelle.
- Valeurs pH et ORP élargies et recentrées dans leur cartouche, sans fond noir indépendant ; grands caractères `SegoeUI_28_B` via les objets natifs. Date agrandie ; pictogrammes calendrier et horloge supprimés sans modifier les mises à jour RTC ; bouton `Alarmes` dans les deux sprites vert et rouge. Le dégradé 3D des boutons est découpé par le masque arrondi, sans bordure carrée parasite.
- Contrôler le nouveau PNG de `pageHome` et les deux zooms, puis tester `pio run -e nextion`, `pio run -e Flowio-waveshare-esp32-s3`, non-régression HMI UART/UDP/RemoteDisplay. **Ne pas remplacer le PNG de référence par un PNG ancien erroné.**

## PageHome — réorganisation bandeau/températures et témoins injection (28/11/2026)

- **Température eau** maintenue **au-dessus du moteur** (pas d'inversion). L'icône originale fournie par l'utilisateur (échelle blanche et deux vaguelettes cyan) est versionnée sous `nextion/assets/flowio-water-temperature-asset.png` ; le générateur ajoute un **petit thermomètre rouge dans l'eau, juste à droite de l'échelle**, sans déformer l'icône source. Valeur vivante `tWaterTemp` en gras `SegoeUI_28_B` avec suppression de toute valeur statique dans la vraie image HMI.
- **Température extérieure** dans le **bandeau supérieur** et non plus sous le moteur, sans pictogramme : texte fixe **`T° ext:`**, puis `tAirTemp` natif vivant. Le logo officiel et le mot `flow.io` sont rapprochés vers la gauche, tout en préservant la date, l'heure, la couleur du Wi-Fi et les deux séparateurs horizontaux. Les éléments du bandeau doivent rester sans chevauchement ni découpe à la taille réelle 480×320.
- **Injection pH / ORP** : les composants historiques `tpHInject` / `tChlInject` sont conservés sans renuméroter leurs IDs, mais masqués au profit de deux mini-pompes 3D de 60×58 avec tuyaux jaunes (pH, x9) et rouge-orangé (ORP, x411). Le rotor prend une position fixe au repos et quatre positions tournantes par période de 300 ms, avec une impulsion lumineuse mobile dans le tuyau. **Seuls les bits réels d’injection 1 (pH) et 2 (ORP) de `globals.vaStates` autorisent la rotation**. Une simple activation du mode auto ne doit jamais provoquer une fausse injection. L’électrolyseur (`tSWGRunning`) conserve son clignotement préexistant.
- Source et tests : `render_nx_home.py`, `pageHome.page.toml`, `test_nextion_outdoor_temp.py`, `test_nextion_footer_touch.py`, `test_nextion_preview_layout.py`. Ne toucher ni à la commande du moteur, ni aux aiguilles/calibrations de jauge, ni au mode UART/UDP, ni aux écrans 5″/7″. Vérifier la prévisualisation **réellement générée**, la compilation HMI/TFT et la compatibilité firmware.

- Contrôle complémentaire obligatoire : `test_nextion_doser_animation.py`, `test_nextion_turbine_3d.py` et `test_nextion_footer_touch.py` vérifient les 5 phases par doseur, les bits réels 1/2, le repos, le réveil et l’absence de chevauchement avec les boutons. Examiner les deux états dans le HMI/TFT réellement compilé ; les captures de simulation ne remplacent pas un test UART/UDP physique.


## pageHome — carter cylindrique et bandeau équilibré (28 novembre 2026)

- Le précédent carter rectangulaire est remplacé par le **carter métallique
  cylindrique** réellement approuvé dans le PNG de référence en RGB565,
  avec capot bleu turquoise, raccords métalliques et cerclage bronze.
- Asset figé : `nextion/assets/flowio-approved-cylindrical-pump-carter.png`
  (114×108 pixels, image source recadrée et détourée sans nouveau dessin).
  Le rendu reste sous le rotor `x=205,y=122,70×70` et les pales `42×42`.
- Bandeau haut : logo rapproché de la température, `tAirTemp` à
  `(145,6,77,27)` en `SegoeUI_16`, date `(230,6,95,27)`, heure
  `(336,6,72,27)`, icône RSSI inchangée. À éprouver avec valeurs réelles,
  notamment date `28/11/26` et température `-12.5°C`.
- Tous les IDs natifs, le runtime RS485/MQTT, les mini-pompes doseuses,
  l'animation et la zone tactile de la filtration restent inchangés.
- Le test `test_nextion_approved_home_layout.py` verrouille l'actif graphique
  par SHA256 et le placement de l'ensemble des widgets de bandeau.


### Mini-doseuses : serpentin complet et sens du flux (28 novembre 2026)

Le tuyau doit ressembler à un serpentin arrondi, sans angles pointus, et
l'impulsion doit circuler **de la mini-pompe vers la jauge**, jamais en sens
inverse. Seules **quatre phases / 300 ms** sont utilisées pour la totalité du
trajet, en allant de y256 → y246 → y231 → y217 (ORP en miroir horizontal).
Deux phases sont dans les sprites de pompe existants ; les deux autres sont
dessinées dynamiquement sur le haut des jauges par Nextion après restauration
locale du fond. Les bits réels d'injection décident indépendamment du flux,
avec arrêt immédiat et suppression des points lorsque l'injection cesse.
Préserver l'atlas 812×676, les trois boutons et toutes leurs zones tactiles,
le carter et les pales de filtration, la résolution 480×320 RGB565, ainsi
que les commandes Nextion UART et UDP.
