# Sauvegarde intermédiaire — Anime 5″ / 7″ — 4 décembre 2026

**Statut : TRAVAIL EN COURS — NON VALIDÉ GRAPHIQUEMENT — PAS DE PUBLICATION OTA.**

Cette sauvegarde est créée à la demande explicite du propriétaire du dépôt afin de préserver les corrections en cours, **sans lever les verrous de conformité graphique** documentés dans `nextion/PROCESSUS_CONCEPTION_VALIDATION.md`.

## État sauvegardé

- Branche : `feature/nextion-anim-skin-20261202`.
- Dernier commit de travail déjà enregistré avant cette sauvegarde : `a1255a9bb9e7e4a75815ac589ec5ec0cfe4ca0fb`.
- Référence graphique obligatoire : **dessin de gauche approuvé**, `approved_final_anim_800.png`, décrit par `nextion/skins/ANIM_APPROVED_REFERENCE.json`.
- Source chargée par le générateur : `nextion/skins/anim-approved-20261204.avif`, SHA-256 `6277ba973b11708e36b6eb62997be6727e24b1b4c124abf03f91bca720b5a277`.
- Générateur : `nextion/scripts/build_anim_candidate.py` et auxiliaires.
- Les modifications graphiques et logiques du skin Anime sont **conservées telles quelles** dans les commits précédents. **Ce checkpoint ne remplace aucun HMI/TFT candidat**.
- Le workflow `.github/workflows/nextion-dual-home-candidate.yml` reste en lecture seule : pas de commit/push automatique des HMI/TFT. Ne pas supprimer cette protection.

## Vérifications et anomalies ouvertes

Les deux workflows déclenchés sur `a1255a9b` sont **rouges** au moment de ce checkpoint. Leurs échecs sont une information de validation, **pas** une raison d'annuler la sauvegarde intermédiaire du code source :

1. [Dual Home, run 47305802489](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47305802489) : `test_nextion_anim_runtime.py`, assertion **`filtration state icon does not react to real telemetry`**. Vérifier la commande xpic, ses coordonnées et l'état confirmé avant publication.
2. [Anim, run 47305802526](https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47305802526) : `test_nextion_anim_candidate.py`, ligne 353, l'assertion `rendered.getpixel((724,309)) != original.getpixel((724,309))` échoue. Examiner si le pixel contrôlé est réellement une zone à modifier ; ne pas affaiblir le test sans analyser le rendu.

## Reprise obligatoire

1. Repartir du **dessin de gauche**, pas d'une ancienne simulation/illustration.
2. Réparer les tests et les comportements, sans changer involontairement les dimensions ou la position des éléments approuvés.
3. Vérifier la provenance du fond approuvé, extraire le HMI avec nxwright épinglé, reconstruire et tester les états ON/OFF sur les deux modèles.
4. Comparer les vrais PNG natifs **côte à côte** avec le dessin approuvé, y compris les détails des boutons et cadrans.
5. Conserver les nouveaux HMI/TFT en artefacts de test tant que la conformité graphique n'a pas été démontrée et approuvée.

> Une sauvegarde de sources n'est **ni une validation visuelle, ni une promotion HMI/TFT, ni une publication**.


## Liste consolidée de corrections demandées — 4 décembre 2026 (après validation du dessin PAC/Filtration)

**Priorité : ne rien perdre de la validation de la conversation.** Cette liste documente les corrections demandées et les aperçus approuvés ; elle ne prétend PAS que tous les changements figurent dans les binaires HMI/TFT. Le présent checkpoint est textuel uniquement. L'état de l'ancienne section « État sauvegardé » ci-dessus est historique et ne décrit plus la dernière tête de branche.

### Référence de travail la plus récente, encore non intégrée à la source native

- Aperçu 800×480 expressément accepté : `nextion_anime_sans_cadre_filtration_v2.png` (fichier de cette conversation, **pas encore une ressource Git suivie**).
- SHA-256 de cet aperçu : `7093ba3dd0f863bdf8d71430f12f3745959768c0a1472b54b707e296b72b7272` ; il dérive de `nextion_anime_pac_lcd_28_degres_fond_natif.png` (SHA-256 `348633675f2e0a183a97bb020b35a35aaccca3083626fecb3017260c37d6d1b0`).
- L'ancienne source verrouillée dans Git `nextion/skins/anim-approved-20261204.png` (SHA-256 `efefa180f6bb8f6cd9add1f4594995d2424a66ee5cb183fbba286ff8416f6c23`) **ne contient pas encore ces dernières modifications de la PAC et de la filtration**. Ne pas l'utiliser comme prétendue dernière image visuellement approuvée.
- Dernier lot HMI/TFT effectivement compilé et commité avant ces nouvelles demandes : `31767bd2` (vanne au coude, testé en logiciel sur 5/7 pouces). Il ne comporte PAS les nouveaux changements PAC, filtration, bandeau, cadrans et éclairage ; ne pas le présenter comme leur résultat.

### Corrections à intégrer ensemble dans pageHomeAnim, sans redessiner toute l'image

- **Bandeau supérieur :** retirer le contour/cadre de l'image de fond et les séparateurs verticaux ; garder une unique ligne bleue continue et élégante ; veiller à ce que l'icône Wi-Fi ne chevauche pas cette ligne ; homogénéiser les polices et conserver l'année dans la date.
- **Cadran pH :** restituer clairement le point décimal de `7.5` (le `7.5` ne doit pas devenir `75`) ; conserver les bonnes couleurs, valeurs/bornes et les dimensions de l'instrument.
- **Cadran ORP :** le premier `7` de `700` ne doit pas être coupé ni masqué par l'aiguille ; respecter les autres bornes, les couleurs et la position des aiguilles.
- **Température de l'eau :** restaurer la texture d'eau nette derrière la mesure, **sans flou ni pavage artificiel** ; garder le canard, le thermomètre et la piscine aux mêmes emplacements.
- **Éclairage :** bouton/spot 3D OFF sans pastille noire excentrée ou artefact ; apparence allumée nettement distincte, sans cadre parasite ; ne pas repeindre/faire basculer le spot lors des changements d'état de filtration, PAC ou robot.
- **PAC :** supprimer le cartouche sous la PAC (« Chauffage », « ON/OFF »), retirer le texte `PAC` et la flamme ; conserver le ventilateur et le bouton marche/arrêt. Dans le petit LCD au-dessus du bouton, afficher **uniquement la consigne entière suivie de °**, par exemple `28°`, sans `C`, sans `Consigne`, sans décimales ; ensemble centré, taille raisonnable, vrai effet LCD 3D (bord métallique biseauté et vitre sombre), sans bande bleue claire en haut. L'affichage réel doit venir de la consigne Flow.io, pas d'un nombre brûlé dans le fond.
- **Filtration :** retirer complètement le cartouche « Filtration » et le texte « OFF » **sous la pompe centrale**, en ne touchant ni à la pompe, ni aux pales, ni aux tuyaux, ni aux zones de commande. Préserver la rotation fluide validée et le pilotage par état confirmé.
- **Vanne rouge :** préserver la vanne validée sur le coude à 90° ; **tuyau, coude, raccords et corps rigoureusement identiques** entre ouvert et fermé ; seul le levier rouge change. Conserver la commande tactile et l'attente de confirmation de Flow.io.
- **Autres régressions à empêcher :** mini-doseuses centrées, interactions PAC/filtration/robot sans effet sur l'éclairage, pression/manomètre et compteur à eau conservés, pages Origin et protocole UART/UDP inchangés.

### Critères avant nouveau commit HMI/TFT

1. Charger la **vraie référence 800×480 ci-dessus**, inspecter son image et vérifier le SHA, ou disposer d'une ressource Git bit-à-bit identique approuvée. Les dessins générés dans une autre composition ne sont pas valides.
2. Modifier uniquement de petites zones approuvées et les composants natifs de données dynamiques, avec comparaison pixel-à-pixel hors zones modifiées. Ne jamais régénérer l'ensemble du décor avec Python/ImageGen.
3. Vérifier les valeurs dynamiques (en particulier consigne PAC entière `28°`, avec des tests `20°`/`30°`), la visibilité des points de `7.5` et `700`, les vrais états du spot et l'absence de cadre Filtration.
4. Extraction/reconstruction/réextraction NXWright, compatibilité Pillow, prévisualisations **réelles** des états, vérification des binaires TFT **5″ et 7″**, et revue visuelle 1:1 avant tout commit candidat.
5. Tester sur matériel avant la promotion vers `dev`, Origin ou l'OTA de production. Une validation graphique d'aperçu n'est pas une validation HMI native.

## Report du 5 décembre 2026

- Référence fournie par le propriétaire : `Interface de piscine flow.io restaurée (2).webp`. Convertir à 800×480 avant toute intervention graphique, sans recomposer le décor.
- Correction reportée explicitement : ajouter le bouton ON/OFF au-dessus de la pompe de filtration, en réutilisant exactement le dessin des autres boutons. Ne pas bloquer la fabrication candidate pour cette seule correction.
- La fabrication doit utiliser le pipeline optimisé, sans publication OTA avant validation. Ne pas déclarer un ancien fond comme référence définitive.
