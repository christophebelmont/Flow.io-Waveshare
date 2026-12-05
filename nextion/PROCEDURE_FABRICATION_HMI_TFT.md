# Procédure officielle de fabrication Nextion — HMI maître (en vigueur depuis le 5 décembre 2026)

> **Champ d'application :** création et modification des écrans Flow.io, notamment le skin Anim.
> **Remplacement intégral :** ce document est **LA procédure officielle unique** à appliquer dès le 5 décembre 2026. Il **remplace le processus du 4 décembre et l'ancien `nextion/PROCESSUS_CONCEPTION_VALIDATION.md`** ; il ne s'y ajoute pas. En cas de divergence, suivre uniquement les présentes règles. L'ancien document est conservé à titre d'archive historique et n'est plus normatif.
> **Statut d'implémentation :** la procédure est adoptée, mais les scripts et workflows hérités ne sont pas automatiquement conformes. Avant utilisation réelle, les adapter et vérifier leurs comportements (notamment le fond, les publications et le manifeste), sans présumer qu'ils sont déjà migrés.

## 1. Choisir création ou modification

- **Nouveau HMI :** créer un projet Nextion natif.
- **HMI existant :** partir du HMI officiel et ne modifier que les éléments demandés.
- Le **HMI final** est l'unique source de vérité technique, quel que soit l'outil qui l'a créé (Nextion Editor, ChatGPT ou autre). Les sources intermédiaires ne remplacent pas le HMI.

## 2. Décompiler d'abord le HMI existant

- Préserver l'original intact et relever son empreinte SHA-256.
- Extraire avec **NXWright**, outil du processus actuel, **toutes** les pages, composants, événements, scripts/codes, macros, images, polices, variables et ressources globales.
- Vérifier que l'extraction est complète ; réconcilier toute modification plus récente provenant de Nextion Editor.
- Arrêter si les sources sont incomplètes, divergentes ou ambiguës : ne jamais reconstruire silencieusement depuis une extraction périmée.

- Le cache d’extraction doit être lié au SHA-256 du HMI maître, à la version exacte de NXWright et à l’inventaire complet des fichiers extraits. Une archive historique divergente ne bloque pas une modification légitime du maître et ne le remplace jamais.
- Inventorier immédiatement les pages, composants, événements et ressources du HMI extrait avant toute modification. Si pageHomeAnim existe, la modifier directement sans recréer pageHome ni écraser pageHomeOrigin.

## 3. Identifier la page et faire valider le fond

- Identifier le nom et l'identifiant de la page travaillée.
- Si elle possède une image de fond, extraire et **afficher le vrai fond natif présent dans le HMI**, distinct du rendu de la page avec ses widgets superposés.
- Demander si le fond doit être corrigé **avant** de travailler sur les autres composants.
- Toutes les retouches se font **exclusivement à la résolution de l'image du HMI** : pas d'image de travail agrandie, d'extrapolation, d'upscaling, d'aller-retour haute résolution ou de redimensionnement de production.
- Conserver le PNG exact approuvé et sa taille/empreinte ; ne pas présumer qu'un ancien fichier appelé « approved » est le dernier approuvé.
- **Verrou de source avant fabrication :** identifier le dernier fond validé **dans sa résolution native**, relever son chemin et SHA-256 ; comparer avec le PNG effectivement chargé par NXWright et avec le fond réextrait du HMI candidat. Si le fond a changé après la dernière validation, **arrêter la fabrication** jusqu'à réconciliation. Aucun ancien PNG, aperçu recomposé ou image agrandie ne peut servir de substitut.
- Une fois validé, le fond est **figé**. Pas de reconstruction, régénération, redessin ou adaptation Python lors de la fabrication HMI. Toute nouvelle retouche de fond exige une nouvelle validation.

## 4. Concevoir séparément les éléments dynamiques

Une fois le fond validé, proposer le travail sur :
- composants et valeurs ;
- boutons et zones tactiles, dont les états ON/OFF ;
- textes, polices, unités et alignements ;
- animations et images d'état.

Préserver les composants/événements non concernés. Garder les informations vivantes et commandes dans des composants Nextion, **pas** incrustées en permanence dans le fond. Présenter les modifications visuelles pour validation ; ne changer l'état visuel d'une commande qu'après confirmation Flow.io lorsque cela s'applique.

- Générer les métadonnées géométriques depuis l’extraction de travail, jamais depuis un layout manuel concurrent. Les mesures graphiques complémentaires sont liées au SHA du fond et les mesures de rendu à l’artefact effectivement contrôlé. Valider avant reconstruction, puis vérifier indépendamment après réextraction.

## 5. Fabriquer et vérifier le HMI avec NXWright

- Repartir du HMI maître réconcilié ou d'un nouveau projet autorisé.
- Modifier l'extraction de travail, réintégrer **sans altération** le fond validé, les widgets, textes, codes, macros et animations approuvés.
- Reconstruire le **vrai HMI éditable** avec NXWright, puis réextraire le HMI produit.
- Comparer les ressources du HMI réextrait à celles attendues ; pour le fond immuable, comparer les pixels ou les données images à l'identique, et vérifier la résolution. Un SHA du conteneur HMI ne remplace pas un contrôle d'image.
- Examiner les **vrais rendus natifs** de la page modifiée, y compris les états ON/OFF et animations pertinents, côte à côte avec la référence graphique. Vérifier également les pages non concernées, identifiants, scripts, macros, polices et événements.
- **Pour tous les cadrans à aiguille :** contrôler leurs angles avec les graduations *réellement présentes sur le fond validé*, en tenant compte des plages physiques, des couleurs et des unités, selon la procédure détaillée à l'étape 15. Ne pas accepter une aiguille simplement mobile si elle vise une mauvaise graduation.
- Corriger et recommencer en cas d'écart. **Pas de commit/push d'un candidat HMI/TFT non conforme**, même si la CI est verte. Exécuter également les tests Pillow/compatibilité existants.
- Ne pas fabriquer le HMI par simple image aplatie de la page.

## 6. Sauver les HMI par numéro de version

Enregistrer les HMI finaux dans `nextion/releases/x.x.x/`, où `x.x.x` est la version Nextion. Ne jamais écraser une release historique déjà publiée.

Il y a **deux HMI maîtres pour trois écrans** :
- 3,5 pouces : `NX4832K035_011`, 480 × 320 ;
- 5 et 7 pouces : **un HMI commun** 800 × 480, nommé selon le modèle canonique `NX8048P050_011`.

## 7. Archiver la décompilation du HMI final

Dans le même répertoire de version, créer pour chaque HMI un dossier dont le nom est **exactement celui du HMI sans l'extension**. Y enregistrer **l'intégralité de la décompilation du HMI final par NXWright**, sans renommer ni réorganiser artificiellement ses fichiers : PNG, pages, scripts, macros, polices, métadonnées et tous les autres fichiers extraits.

**Cet export est une sauvegarde seulement**, pas une seconde source de vérité et pas une invitation à compiler depuis une source périmée.

## 8. Compiler les TFT propres aux matériels

À partir des HMI finaux :
- produire un TFT pour `NX4832K035_011` (3,5 pouces) ;
- produire **séparément** un TFT pour `NX8048P050_011` (5 pouces) ;
- produire **séparément** un TFT pour `NX8048P070_011` (7 pouces), depuis **le même HMI 800 × 480**.

Il est interdit de créer le TFT d'un modèle en renommant celui de l'autre. Vérifier l'identifiant matériel interne des TFT, la réussite de la compilation et les empreintes des fichiers. Copier les trois TFT sous `nextion/releases/x.x.x/` à côté des deux HMI et de leurs archives d'extraction.

## 9. Vérifier explicitement les tailles et l'OTA

Pour **chaque** TFT construit, afficher :
- modèle, fichier, version, taille exacte en octets et en Mio, SHA-256 ;
- identifiant de modèle vérifié, limites matérielles de taille et résultat des contrôles OTA Flow.io (taille offerte, stockage/transfert, programmation UART et intégrité).

Une taille ou un SHA correct **ne prouve pas** à lui seul l'OTA sur le matériel. Signaler séparément « validation logicielle » et « OTA matériel testé ». Bloquer la publication si une limite ou une incompatibilité est constatée.

## 10. Publier dans binary et gérer le manifeste sans conflits Git

- Après validation, copier les TFT de la release vers `binary/`, avec leur nom de modèle et de version.
- Mettre à jour `binary/manifest.json` selon son **schéma existant** en conservant toutes les entrées **Flow.io (firmware et SPIFFS)** et **RemoteDisplay** déjà présentes et valides ; ne remplacer que les entrées Nextion concernées.
- Les tailles, modèles et SHA-256 du manifeste doivent correspondre aux **fichiers effectivement publiés**. Vérifier le manifeste et les trois entrées Nextion avant promotion.
- **Génération locale :** produire le manifeste de travail dans une zone temporaire/ignorée ou autrement sans modifier le manifeste Git suivi ; la simple compilation ne doit ni salir l'index ni bloquer `git pull --ff-only`.
- **Publication :** seul le mécanisme de publication contrôle et écrit le manifeste versionné ; récupérer la dernière version distante, préserver les entrées tierces, puis publier fichiers et manifeste ensemble, sans force-push. En cas de changement concurrent, régénérer depuis la dernière base et recommencer prudemment.
- **Clone :** `binary/manifest.json` doit être présent sur GitHub pour un nouveau `git clone`. Ne pas s'appuyer durablement sur `skip-worktree` / `assume-unchanged` pour contourner les conflits.
- Une garantie absolue de succès d'un `git push` concurrent n'est pas possible ; les échecs Git doivent être détectés, explicites et ne jamais entraîner la perte de données.

## Première application — skin Anim

- **Branche :** `feature/nextion-anim-skin-20261202`.
- **HMI existant :** utiliser l'officiel de la release, extraire et réconcilier avec NXWright avant modification.
- **Page :** identifier précisément `pageHomeAnim` dans le HMI extrait (conserver `pageHomeOrigin` et les autres pages).
- **Fond à proposer à la validation :** `nextion/skins/anim-piping-revised-preview-20261204-800x480.png`, sauvegardé par le commit `613d494`. Cette image est un **aperçu approuvé**, non la preuve qu'elle a déjà été intégrée fidèlement dans un HMI.
- **Garde-fou :** vérifier l'image réellement utilisée par les scripts Anim ; ne jamais reprendre sans examen l'ancien `anim-artwork-800x480.avif`. Conserver le PNG natif 800 × 480 inchangé après validation.
- **Essai :** bâtir d'abord une version expérimentale sans publication OTA ni remplacement de la release. Lire le HMI produit avec NXWright, afficher ses vrais rendus de pages et ne poursuivre vers TFT/release/manifest qu'après conformité visuelle et technique.
- **État initial :** cette procédure consigne les décisions ; elle ne constitue pas un résultat de compilation et ne certifie pas encore un HMI Anim conforme.

## Critères de fin d'essai

Une fabrication n'est « terminée » que lorsque les deux HMI attendus (selon les modifications concernées), leurs archives NXWright, les trois TFT, le tableau des tailles/empreintes, la preuve visuelle et le manifeste préservant Flow.io et RemoteDisplay ont été contrôlés, et que les validations utilisateur requises sont acquises. Aucun test matériel non exécuté ne doit être présenté comme réussi.


## 11. Économie de temps et de tokens ChatGPT

**Objectif :** minimiser les appels ChatGPT, les recompilations et les transferts de logs, tout en conservant toutes les vérifications bloquantes de conformité et de sécurité.

1. **Orchestration par un seul point d'entrée :** une commande/script doit déclencher les phases requises, résumer leur statut, arrêter au premier échec bloquant et conserver des artefacts vérifiables. Ne pas demander à ChatGPT de piloter chaque sous-étape séparément.
2. **Extraction avec cache fiable :** ne décompiler que si le SHA-256 du HMI maître ou la version NXWright/configuration pertinente a changé ; conserver les résultats sous `.pio/` et vérifier la cohérence du cache. Pour un HMI modifié dans Nextion Editor, décompiler de nouveau.
3. **Reconstruction incrémentale :** ne reconstruire que les HMI affectés ; si le HMI commun 800 × 480 change, compiler les deux TFT matériels. Si le fond et les sources sont inchangés, éviter les compilations répétitives. Pour toute publication, revérifier tous les fichiers réellement publiés.
4. **Vérifications automatiques locales :** SHA, pixels immuables, résolution, inventaire de pages, codes, macros, événements, identifiants TFT, taille/limites, checks Pillow, JSON, préservation Flow.io/RemoteDisplay et cohérence OTA s'exécutent sans raisonnement manuel du modèle.
5. **Contrôles visuels pertinents :** générer les images natives nécessaires et une comparaison de la page affectée, avec ses états modifiés ; détecter automatiquement les régressions hors périmètre sur les autres pages. ChatGPT inspecte les différences et preuves pertinentes, et demande la validation utilisateur quand elle est requise. Ne jamais prétendre remplacer cette validation par un test automatisé.
6. **Rapport court et déterministe :** en sortie normale, afficher un récapitulatif structuré de quelques lignes : HMI/page/version, fond et SHA, fichiers HMI/TFT et tailles, résultat des tests, variations autorisées, erreurs bloquantes, destination et statut de publication. Les logs détaillés restent sur disque comme artefacts, montrés uniquement si une anomalie le justifie.
7. **Échec rapide, pas de tests redondants :** exécuter d'abord les préconditions économiques (présence/fond exact, schéma, empreintes), puis les opérations NXWright coûteuses, puis les contrôles OTA et la publication. Mutualiser les contrôles identiques plutôt que les répéter dans chaque script.
8. **Git sans bruit :** aucune succession de commits de test ni push pour déclencher un essai. Utiliser un dossier temporaire ou une exécution CI en lecture seule ; un seul commit de publication après validation complète.
9. **Maintien des garde-fous :** cache et automatisation ne doivent jamais contourner la comparaison avec le **dernier** fond validé, la lecture du HMI réellement reconstruit, la vérification des TFT indépendants, l'intégrité de la release ni la préservation des autres entrées du manifeste.
10. **Cache conservateur :** au moindre doute sur les entrées, la version de l'outil ou la traçabilité, recalculer la phase en question plutôt que de déclarer arbitrairement un résultat réussi.

**Interface ChatGPT cible :** présentation du fond, collecte des choix de conception, contrôle du rapport d'exception et comparaison visuelle finale. Le reste est exécuté par le pipeline reproductible.

## 12. Afficher uniquement des images conformes au travail en cours

**Règle bloquante :** ne jamais afficher à l'utilisateur une image qui ne correspond pas exactement à la page, au fond, à la version et à la modification en cours. Ne pas présenter une image approximative ou recréée comme le résultat d'une retouche du fichier de référence.

1. Avant tout affichage, identifier le **fichier d'entrée réellement utilisé**, son origine (HMI extrait ou image validée), son modèle, sa page et sa résolution native.
2. Si l'utilisateur demande une correction localisée, **modifier exclusivement l'image de référence concernée et les zones demandées**. Conserver les autres pixels, dimensions, mises en page et ressources ; vérifier les écarts hors périmètre avant présentation.
3. Ne pas remplacer le fond par une image imaginée, un rendu génératif recomposé, une ancienne version ou une illustration simplement similaire. Ne jamais présenter comme « fond modifié » une image obtenue à partir d'une autre composition.
4. **Pas d'extrapolation ni de redimensionnement** : travailler et présenter les sorties à la résolution native du fond présent dans le HMI, conformément à l'étape 3.
5. Lorsque le véritable fichier source n'est pas accessible ou qu'une modification fidèle est impossible, **le signaler clairement et ne pas afficher de substitut trompeur**. Reprendre uniquement à partir du fichier authentique et des modifications autorisées.
6. Avant l'affichage, vérifier automatiquement la résolution, la provenance, la correspondance avec le fichier validé et, pour une retouche locale, l'absence de changement hors des régions autorisées. En cas d'échec, ne pas afficher l'image comme un résultat conforme.
7. Étiqueter explicitement toute proposition exploratoire comme telle si elle est demandée ; elle ne constitue jamais une validation du fond HMI, ni une source de remplacement.

**Application immédiate au skin Anim :** la correction des raccords pH/ORP et des libellés doit être appliquée sur le **fond 800 × 480 approuvé du 4 décembre 2026**. L'illustration de tableau de bord recomposée présentée par erreur le 5 décembre ne doit être ni réutilisée ni publiée comme fond Anim.

## 13. Exécuter jusqu'au résultat, sans interruptions inutiles

**Principe :** une fois le travail autorisé, exécuter toutes les étapes techniquement réalisables jusqu'à un livrable conforme, sans redemander les informations déjà fournies ni s'arrêter pour des validations intermédiaires non essentielles.

1. Récupérer directement les sources authentiques déjà identifiées dans le dépôt GitHub ou dans les fichiers fournis, plutôt que demander inutilement de les renvoyer.
2. Enchaîner automatiquement extraction, retouches strictement limitées au périmètre, contrôles, construction et préparation de la validation, avec arrêt sur **vrai blocage technique ou sécurité** seulement.
3. En cas d'échec d'une méthode d'accès ou d'un script, rechercher les autres moyens autorisés avant de déclarer le travail impossible ; conserver toutes les preuves et ne jamais remplacer le fichier authentique par une invention.
4. Ne pas présenter de résultat partiel comme une fabrication terminée. Si une étape irréalisable bloque réellement, rapporter précisément l'étape, les vérifications faites et les artefacts disponibles, puis laisser le reste inchangé.
5. Respecter les validations utilisateur explicitement requises pour l'image de fond et les éléments visuels : elles n'autorisent pas une publication finale anticipée. L'essai peut aller jusqu'à un aperçu prêt à valider sans créer de commit HMI/TFT ou mettre à jour le manifeste OTA.
6. Minimiser les messages de progression et les tâches redondantes, sans omettre les contrôles bloquants définis par les étapes précédentes.

## 14. Informer pendant les opérations longues

**Principe :** lorsque l'exécution prend du temps et que l'utilisateur attend, ChatGPT doit expliquer clairement les étapes en cours sans interrompre le travail ni attendre une question de suivi.

1. Au début d'une opération comportant plusieurs phases, annoncer brièvement le plan concret et les éventuels verrous connus.
2. En cas d'attente notable, donner régulièrement des nouvelles utiles (environ toutes les 20 secondes si le travail continue) : phase en cours, opération réussie ou échec rencontré, étape suivante.
3. Privilégier les informations vérifiées et durables ; ne pas inventer une progression, un pourcentage ou une durée restante.
4. Ne pas répéter des messages génériques (« je travaille ») et ne pas noyer l'utilisateur sous les logs. Ne montrer les détails techniques qu'en cas d'erreur ou de décision pertinente.
5. Ces messages sont **informatifs, non bloquants** : poursuivre les commandes, les essais et les corrections réalisables sans demander de confirmation inutile.
6. À la fin, récapituler le résultat effectivement obtenu, les contrôles exécutés, les fichiers ou commits produits, ainsi que tout point restant à valider.
7. Si une phase ne peut pas être exécutée, expliquer précisément le blocage et les solutions déjà tentées ; ne jamais présenter une simple étape annoncée comme terminée.

**Objectif :** garder l'utilisateur informé pendant la fabrication HMI/TFT, sans accroître inutilement le nombre de messages ou la consommation de tokens.


## 15. Alignement obligatoire des aiguilles sur les graduations du fond validé

**Règle bloquante dès la conception :** le dessin de fond validé est la référence graphique des cadrans. **Les bornes, graduations et zones de couleur réellement visibles dans cette image déterminent le positionnement des aiguilles** ; les anciens calculs, la plage d'un autre modèle ou une échelle liée à la consigne ne doivent pas prévaloir.

1. **Lire le fond natif authentique** associé à la page et identifier pour chaque cadran : unité, minimum, maximum, graduations intermédiaires, seuils/zones de couleur, centre réel de rotation, rayon, angle de départ et angle de fin. Ne pas déduire ces paramètres d'un ancien programme sans comparaison avec l'image.
2. **Tracer une correspondance vérifiable valeur → angle → pixel** ; pour une échelle linéaire : `position = clamp((valeur - minimum) / (maximum - minimum), 0, 1)`, puis interpoler les angles **mesurés sur le fond**. Pour une échelle non linéaire, calibrer par segments entre graduations réelles, sans imposer une interpolation globale.
3. **Vérifier la chaîne complète Flow.io → variable du HMI → dessin** : unité reçue, conversion, clamp, quantification, formule, orientation, pivot et coordonnées. Contrôler aussi les valeurs indisponibles pour éviter une aiguille fictive.
4. **Tests systématiques pour chaque cadran :** minimum, milieu, maximum, **toutes les graduations importantes**, seuils de changement de couleur et deux valeurs intermédiaires. Générer les vrais rendus NXWright pour ces mesures (pas une simulation dessinée indépendamment).
5. **Comparer visuellement ces rendus à l'image de fond validée :** l'aiguille doit viser le repère correspondant, tourner autour de son centre sans désaxage, ne pas dépasser l'arc ou recouvrir les textes. Les composants et zones tactiles ne doivent pas masquer les graduations.
6. **Ne pas réutiliser aveuglément une calibration entre 3,5″ et 5″/7″.** Les 5″/7″ partagent leur fond 800 × 480 et leur HMI, mais la calibration doit être vérifiée pour cette page indépendamment de celle du 3,5″.
7. **Après compilation, réextraire le HMI réellement produit** et rejouer les contrôles d'aiguilles à partir du programme compilé ; le succès d'un test de calcul seul ne suffit pas.
8. **Arrêt si non conforme :** toute discordance entre les graduations visibles, les données Flow.io et l'angle réel empêche la validation, la fabrication finale et la publication des TFT. Corriger la cause et relancer les tests ciblés.

### Application à la page `pageHomeAnim` 800 × 480

| Cadran | Borne basse visible | Repère central | Borne haute visible | Tests additionnels |
| --- | --- | --- | --- | --- |
| pH | 6,5 | 7,5 | 8,5 | 7,0 et 7,6 (zone verte), autres repères réellement visibles |
| ORP | 600 mV | 700 mV | 800 mV | Repères intermédiaires et changements de couleur du fond |
| Pression | 0 bar | 1,25 bar | 2,5 bar | 1,2 bar (début orange), autres seuils visibles |

Ces valeurs sont les **bornes de référence identifiées sur le dessin de travail** ; si le dernier fond validé présente une graduation différente, ce dernier prévaut et les tests doivent être actualisés avant la fabrication.

**Livrable de contrôle compact :** un tableau par cadran avec valeur envoyée, repère visé, angle attendu, angle et centre obtenus, statut PASS/FAIL, et les captures natives seulement pour les points significatifs. Conserver les captures et mesures détaillées comme artefacts, sans les déverser dans le chat.

**Rappel de dépendance critique :** le candidat Anim précédent compilait encore à partir de `nextion/skins/anim-owner-approved-final-20261204.png` ; il ne devient pas un HMI final conforme en vertu de ses anciens tests. Avant toute nouvelle construction, mettre à jour le verrou sur le dernier **PNG 800 × 480 réellement validé**, puis confirmer identité pixel-à-pixel du fond inséré. Si ce dernier PNG n'existe pas dans les sources, le reconstruire fidèlement à partir du fond natif et des retouches validées, **sans recomposer l'interface ni extrapoler**, et présenter son contrôle visuel avant de poursuivre.


## 16. Neutraliser les comportements hérités — migration obligatoire du pipeline

La conformité documentaire ne suffit pas. Avant toute fabrication, auditer les points d'entrée PlatformIO, scripts Python, tests, workflows CI et mécanismes de publication réellement invoqués, y compris leurs appels indirects. La présente procédure prévaut sur leurs anciens comportements.

| Comportement hérité | Remplacement obligatoire |
| --- | --- |
| Fond reconstruit, retouché ou complété pendant le build | Charger exclusivement le PNG natif définitif validé ; aucune composition statique pendant le build |
| Ancien fichier approved, AVIF ou fond intermédiaire choisi par défaut | Résoudre un unique verrou page/modèle/résolution/chemin/SHA-256 ; échouer si absent ou divergent |
| Boutons, tuyaux, vanne ou autres éléments statiques repeints automatiquement | Intégrer les retouches statiques avant validation du fond ; produire séparément les seuls états dynamiques |
| Tests qui reconstruisent le décor ou acceptent des zones statiques modifiées | Comparer les pixels du fond chargé et réextrait ; tester séparément les composants dynamiques |
| Calibration héritée des cadrans | Appliquer les mesures et tests de l'étape 15 sur le fond effectivement verrouillé |
| Compilation depuis une extraction périmée | Utiliser le HMI maître réconcilié ou un cache identifié par ses entrées |
| Publication déclenchée par une simple compilation réussie | Séparer essai, validation et promotion ; publication explicitement conditionnée aux preuves et validations requises |
| Manifeste suivi modifié par le build local | Manifeste de travail ignoré ; seul le mécanisme de promotion modifie le manifeste suivi |
| Contrôles et compilations répétés sans changement des entrées | Mutualiser les contrôles et réutiliser les résultats traçables selon l'étape 11 |

**Migration Anim :** auditer en priorité `nextion/scripts/build_anim_candidate.py` (notamment `make_background` et ses appels), `nextion/skins/ANIM_APPROVED_REFERENCE.json`, les modules graphiques appelés, les tests Anim et les workflows `.github/workflows/nextion-anim-candidate.yml` et `.github/workflows/nextion-nxwright-redesign.yml`. Les anciens utilitaires de dessin peuvent être conservés pour une phase de conception explicite, mais ne doivent plus être accessibles depuis le chemin de fabrication du fond validé. Ne pas supprimer les fonctions nécessaires aux sprites dynamiques.

**Contrôle bloquant avant exécution :** inventorier les chemins actifs, corriger ou désactiver les chemins incompatibles et adapter les tests qui imposent l'ancien comportement. Ajouter des tests négatifs : fond absent ou modifié, ancien fond sélectionné, modification statique pendant la fabrication, extraction périmée et tentative de promotion sans validation. Chaque cas doit échouer sans publication ni modification du manifeste suivi. Vérifier également le cas nominal avec le fond exact. Ne pas déclarer la migration achevée avant exécution de ces contrôles ; une modification de la présente procédure seule ne vaut pas migration des scripts.

**Ordre de migration :** verrouiller le fond définitif, neutraliser les retouches héritées, adapter les tests, vérifier les points d'entrée et la publication, puis seulement fabriquer un candidat non publié. Conserver un rapport compact des chemins audités, corrections, tests et blocages restants.

## 17. Audit de migration — ordre d’exécution obligatoire

1. Identifier le HMI maître actuel et son SHA ; extraire ou vérifier son cache complet.
2. Inventorier l’existant et résoudre la page cible sans ambiguïté ; préserver les autres pages.
3. Vérifier le verrou graphique et appliquer uniquement les changements autorisés.
4. Générer les données de contrôle depuis les sources de travail ; vérifier géométrie, événements, ressources et calibration avant reconstruction.
5. Reconstruire puis réextraire ; comparer les ressources, le fond et les pages hors périmètre ; produire les rendus natifs et les mesures indépendantes.
6. Compiler les TFT candidats par modèle après validation visuelle liée au SHA du HMI candidat ; ne promouvoir qu’après contrôles matériels et OTA requis.

Audit du 5 décembre : le générateur historique cible encore pageHome et non pageHomeAnim ; le workflow compare l’extraction à une archive historique, utilise des tests graphiques hérités et ne lie pas son option de compilation à une approbation du HMI exact. Ces chemins ne sont pas conformes. Les nouveaux modules de validation et cache sont des briques non encore intégrées ni testées. Ne pas activer la fabrication finale tant que ces écarts ne sont pas résolus. Un layout fourni manuellement ne constitue pas une preuve de conformité du HMI. Les tests de cinq positions ne remplacent pas les seuils et graduations additionnels de l’étape 15.

## 18. Processus cible validé par le propriétaire — 5 décembre 2026

Les dix phases et les 68 opérations suivantes constituent la spécification approuvée. Leur implémentation et leur validation technique restent distinctes de cette approbation. En cas de contradiction avec une règle historique, appliquer cette séquence, sans affaiblir les contrôles de sécurité.

### Phase 1 — Préparation
1. Identifier le HMI maître, unique source de vérité.
2. Déterminer les modèles, pages et composants concernés.
3. Vérifier les versions des outils et dépendances; installer seulement si nécessaire.
4. Calculer les SHA-256 des entrées.
5. Consulter les caches.

### Phase 2 — Extraction et analyse
6. Extraire le HMI par NXWright ou réutiliser son extraction vérifiée.
7. Vérifier intégrité et correspondance au maître.
8. Inventorier noms et identifiants des pages.
9. Inventorier composants, géométrie, propriétés, variables, polices et images.
10. Inventorier événements, zones tactiles et timers.
11. Identifier les dépendances partagées.

### Phase 3 — Conception graphique (si nécessaire)
12. Partir du fond existant du HMI.
13. Travailler en résolution native : 480×320 ou 800×480.
14. Modifier uniquement le dessin demandé.
15. Intégrer définitivement les éléments statiques.
16. Préparer les zones dynamiques sans valeurs de démonstration indésirables.
17. Présenter le véritable PNG natif destiné au HMI.
18. Obtenir l'approbation utilisateur.
19. Verrouiller chemin, résolution et SHA-256 du PNG. Aucune retouche ultérieure pendant la fabrication.

### Phase 4 — Modification incrémentale
20. Créer une copie de travail.
21. Cibler la page concernée (Anim : pageHomeAnim, ID 10).
22. Importer directement le PNG approuvé.
23. Réutiliser les ressources identiques.
24. Modifier uniquement les composants concernés.
25. Adapter les zones tactiles.
26. Adapter les événements nécessaires.
27. Corriger les références graphiques, notamment celles vers l'ancien fond.
28. Préserver toutes les autres pages et ressources hors périmètre.

### Phase 5 — Animations et composants dynamiques
29. Identifier les animations affectées.
30. Mutualiser les ressources identiques, notamment ON/OFF.
31. Générer seulement les images dynamiques nécessaires.
32. Vérifier les axes de rotation PAC, filtration et doseuses.
33. Vérifier fluidité et stabilité des transitions.
34. Vérifier les états réels confirmés par Flow.io.
35. Vérifier l'indépendance des équipements.
36. Optimiser les ressources sans dégrader le rendu.

### Phase 6 — Calibration
37. Lire les bornes du véritable dessin approuvé.
38. Identifier centre, rayon et angles.
39. Calculer les positions des aiguilles.
40. Tester minimum, quartiles et maximum.
41. Tester les dépassements de plage.
42. Vérifier visuellement les aiguilles sur les graduations réelles.

### Phase 7 — Contrôles avant reconstruction
43. Vérifier résolution, SHA-256 et pixels du fond.
44. Vérifier dimensions, positions et chevauchements.
45. Vérifier les références de ressources.
46. Vérifier commandes, variables et timers.
47. Comparer les sources et contrôler le périmètre.
48. Produire un rapport différentiel compact; arrêter sur erreur bloquante.

### Phase 8 — Reconstruction et validation HMI
49. Consulter le cache HMI.
50. Reconstruire uniquement si nécessaire.
51. Réextraire indépendamment le véritable HMI obtenu.
52. Comparer les extractions.
53. Vérifier la préservation des autres pages.
54. Générer les aperçus natifs des pages affectées, dépendances comprises.
55. Vérifier le rendu et les états dynamiques.
56. Obtenir l'approbation utilisateur si le rendu ou les interactions changent.
57. Lier cette approbation au SHA-256 du HMI exact.

### Phase 9 — Compilation TFT
58. Identifier les modèles affectés.
59. Consulter les caches par HMI, modèle et compilateur.
60. Compiler indépendamment les TFT nécessaires (deux HMI maîtres, trois modèles).
61. Vérifier modèle, taille et intégrité des binaires.
62. Calculer les SHA-256 OTA.

### Phase 10 — Publication
63. Vérifier toutes les validations obligatoires.
64. Archiver l'extraction exacte du HMI final.
65. Préparer la publication des HMI et TFT validés.
66. Actualiser uniquement les entrées Nextion du manifeste OTA, préserver Flow.io et RemoteDisplay.
67. Publier par commit cohérent.
68. Produire le rapport final : fichiers, résultats, tailles, durées et caches.

### Règles transversales approuvées
Un orchestrateur unique; étapes conditionnelles; caches vérifiés des dépendances, extractions, HMI et TFT par modèle; modifications incrémentales; mutualisation des ressources; suppression du code historique inutile; rapports courts et détails sur erreur; mesure des durées; arrêt immédiat sur erreur bloquante. Les deux validations manuelles sont le PNG natif lorsque le dessin change et le rendu HMI lorsque l'apparence ou les interactions changent. Les autres opérations s'enchaînent automatiquement. Une approbation de procédure ne vaut ni approbation d'un nouveau fond ni réussite des tests ni autorisation de publier un artefact non validé.
