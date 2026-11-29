# Laboratoire nxwright Nextion NX4832K035_011 / 7.0.0

Ce dossier conserve le **projet nxwright éditable** (`source/`) et la
prévisualisation (`preview.png`). Le projet vise uniquement le Nextion
`NX4832K035_011` 480 × 320.

La référence amont est `christophebelmont/Flow.io-Waveshare:dev` ;
nous développons et testons sur `stephdust/dev` avant tout PR.

## Méthode maintenue

Éditer `source/pages/pageHome.nx`, `source/pages/pageHome.page.toml` et,
si besoin, les ressources graphiques. Puis, depuis la racine :

```bash
pio run -e nextion             # HMI + TFT + manifeste
pio run -e nextion -t manifest # copie TFT existant + manifeste
```

La compilation nxwright est orchestrée par `nextion/scripts/run_nextion.py`.
Le rendu graphique Home est maintenu par
`nextion/scripts/render_nx_home.py` et les tests par
`test_nextion_wake.py` et `test_nextion_animation.py`.
**Le build local ne modifie aucun fichier suivi par Git.** Il copie
`source/` dans un dossier temporaire sous `.pio/`, puis construit les
images et le TFT sur cette copie. Ses résultats sont dans
`.pio/nextion-output/` (HMI, TFT, `preview.png`, `picture-0003.png`)
et dans `binary/` (TFT, manifeste, `nextion-preview.png`).
Seul le workflow CI, une fois tous les tests réussis, publie ces
artefacts dans `nextion/releases/7.0.0/` et actualise la prévisualisation
versionnée. Les sources HMI 3,5″ restent éditables sous `source/`.

## Température extérieure sur l'écran 480×320

L'ESP32 envoie déjà `globals.vaWaterTemp.txt` et `globals.vaAirTemp.txt`.
La Home utilise désormais les deux champs natifs `tWaterTemp` (eau, haut)
et `tAirTemp` (air extérieur, bas) dans le bandeau x=154..300.
Deux petites icônes goutte et soleil/nuage sont dessinées une seule fois
dans l'atlas (sans animation supplémentaire). Le champ `tAirTemp` est
ajouté **après tous les anciens composants** pour ne pas déplacer leurs IDs.

Les valeurs sont mises à jour dans `bUpdateGauge.down` et redessinées
à chaque `pageHome.loadend` après réveil. Vérifier la lisibilité et
l'absence de recouvrement par la date et l'heure sur le vrai Nextion.
Le test `nextion/scripts/test_nextion_outdoor_temp.py` est lancé par
`pio run` / `pio run -e nextion` avant la compilation nxwright.

## Atlas compact

Le fond est devenu uni, et l'atlas passe de 1035×1160 à **1035×728**
pixels. Les 55 images de turbine complètes ont été remplacées par cinq
couronnes PSI 70×70 et onze cœurs animés 42×42. Les coordonnées
`xpic` sont mises à jour ensemble avec `render_nx_home.py`. Le
test `nextion/scripts/test_nextion_animation.py` contrôle ce contrat.

## Touches Home alignées sur les dessins (sans bouton lecture)

Le bouton « lecture » a été retiré : il doublonnait inutilement la commande
de la pompe de filtration au centre de l'écran. Son dessin, sa zone `m2`
et son événement ont été supprimés. La grille de configuration est
recentrée dans la zone libérée ; les autres icônes restent inchangées.

Le bandeau inférieur est désormais **minimaliste** : fond bleu nuit
uniforme, un contour cyan, **aucun séparateur interne**, aucune case vide
ou bouton fantôme. Seules trois icônes restent dans le bandeau
(grille/configuration, engrenage/équipements, alarme), la turbine restant
une commande distincte au centre. Les zones tactiles gardent leurs
coordonnées vérifiées et ne se chevauchent pas.

| Icône | Composant | Zone (x, y, largeur, hauteur) | Action |
|---|---|---|---|
| Grille (en bas à gauche) | `b0` | `64,268,72,45` | Configuration |
| Turbine centrale | `m1` | `207,210,70,70` | Basculer la filtration |
| Engrenage (en bas à droite) | `m0` | `309,268,78,45` | Commandes des équipements |
| Alarme (à droite) | `b1` | `412,268,62,45` | Alarmes |

Ce sont des zones tactiles transparentes, sans fond opaque : les icônes
restent visibles. Les rectangles ne se chevauchent pas et les composants
d'état sont positionnés au-dessus du bandeau, pour éviter de cacher les
dessins ou de voler les appuis. Les identifiants des composants historiques
sont préservés (le composant `m2` était ajouté en dernier et a été retiré).

Le test `nextion/scripts/test_nextion_footer_touch.py` est intégré au
build et vérifie géométrie, actions et absence de bouton redondant.
La vérification tactile définitive reste à effectuer sur l'écran réel.

## Points à valider physiquement

Le réveil Nextion recharge `pageHome` (page 1) pour redessiner les jauges
`xpic`, puis `wup=255` est restauré en quittant la page. La pompe
tourne grâce à **11 petits centres de turbine centrés** (dont un fixe)
dessinés par `xpic`, indépendamment des **5 couronnes de pression**, au
timer de 50 ms et au bit 0 de filtration. À l'arrêt, l'image 0 reste immobile.
L'ancien composant `tProp` (police native `Propeller_50`) est conservé
pour compatibilité, mais masqué pour éviter son décalage graphique.

La compilation et les tests statiques ne remplacent pas la validation réelle :
vérifier les jauges, les transitions veille/réveil, les valeurs dynamiques,
l'animation de la pompe, le tactile et les messages série.

La branche sauvegardée `backup/nextion-v7-validated-20261127` reste disponible.
**Aucune modification des Nextion 5″/7″ ou de `christophebelmont/dev`.**

## Design 7.0.0 — corrections du bandeau et RSSI (27 novembre 2026)

- **Wi-Fi réel** : le firmware ESP32 encode le niveau RSSI de la station
  dans les bits `16..18` de `globals.vaStates`. Le HMI utilise cinq images
  colorées dans l'atlas (0 gris, 1 rouge, 2 ambre, 3 cyan, 4 vert).
  La connexion réseau et MQTT conservent leurs anciens bits 7 et 8.
- **Réveil** : le fond et les jauges `xpic`, la valeur de Wi-Fi et la turbine
  sont redessinés après le rechargement de `pageHome`.
- **Graphisme** : les capsules cyan superposées aux chiffres pH/ORP sont
  retirées ; la ligne parasite provoquée par le message d'alarme vide est
  supprimée ; les boutons du bas restent tactiles sans redessiner les
  rectangles opaques au-dessus des icônes ; les pales de pompe sont réduites
  de 28 % et restent animées.
- **Température/date** : textes plus compacts pour ne pas recouvrir le
  thermomètre et éviter le débordement sous le bandeau.
- **Compatibilité** : nouvelle variable `vaPrvWifiLevel` ajoutée **en fin**
  de liste des composants, sans décaler leurs identifiants.
- **Diffusion** : installer **le firmware ESP32 et le TFT 7.0.0 ensemble**
  pour activer le RSSI réel. Les autres Nextion restent inchangés.

Voir `scripts/tests/test_nextion_wifi_rssi.py` et
[`docs/integration/nextion-esp-protocol.md`](../../../../docs/integration/nextion-esp-protocol.md)
pour les seuils Wi-Fi.

## Nettoyage sûr des images et audit des pages

Le source nxwright original comporte neuf pages et 33 images. Un inventaire
des composants `pic/picc/pic2`, des commandes `xpic` et des constantes
numériques du programme a permis de retirer **neuf images orphelines**.
Il reste **24 PNG**, tous déclarés dans `app.toml`, sans référence nommée
absente. Les images initiales `picture-0000` à `picture-0020` gardent
strictement leurs numéros : `HomeGaugepic=3`, `LEDpic=1` et
`PSIGaugepic=20` ne changent pas.

Les trois images encore utilisées au-delà de 20 ont été déplacées avec
leurs références :

| Ancien numéro | Nouveau numéro | Utilisation |
|---|---|---|
| `picture-0025` | `picture-0021` | clavier texte |
| `picture-0031` | `picture-0022` | boutons équipements |
| `picture-0032` | `picture-0023` | boutons équipements |

**Nettoyage 29/11/2026 :** l'écran inutilisé `pageSetTime` (définition
TOML et événements NX) est supprimé du HMI 7.0.0, et son pictogramme
exclusif « goutte/vagues » est retiré. Son ancien emplacement
`picture-0005.png` est devenu un carré bleu nuit neutre de 16×16 px :
cet emplacement technique conserve les indices des images déjà utilisées
par les autres pages (y compris les constantes numériques de `program.nx`).
Les fonds et boutons `picture-0000`, `0004`, `0006`, `0007`,
partagés avec le pavé numérique ou le clavier, restent inchangés.
Il subsiste **huit pages**, dont `globals`; toutes les pages
utilisateur restantes sont atteignables depuis Home.

Les autres pages accessibles par navigation native depuis Home sont :
configuration, alarmes, équipements, clavier texte, pavé numérique
et redémarrage (ce dernier via la séquence de l'interface).
La page `globals` stocke les variables et n'est pas une page utilisateur.

Les tests suivants sont exécutés avant la compilation Nextion :
`test_nextion_picture_refs.py` (table PNG, dépendances, identifiants)
et `test_nextion_page_navigation.py` (graphe de navigation). Ils
ne remplacent pas un test tactile sur le NX4832K035_011.

## pageHome — dernier ajustement ergonomique (28 novembre 2026)

- Pompe, turbine et zone tactile `m1` descendues de 12 pixels : couronne
  `(205,122,70,70)`, pales `(219,136,42,42)` ; corps et pied de moteur
  abaissés de la même valeur. Animation à 50 ms et commande série inchangées.
- Unité `mV` repositionnée à droite dans le cadran ORP, au niveau de l'aiguille
  (sprite local `(151,106)`), hors du cadre de la mesure. `tORP` conserve
  `x=344`, devient large de 82 px et centre le texte sur `x=385`.
- Bandeau haut : suppression du texte statique `T° ext:` ; température
  extérieure native déplacée à `(115,6)` sur 105 px. Date, heure, Wi-Fi
  et logo officiels inchangés.
- Aucun ID Nextion, événement, payload UART ou protocole UDP n'est modifié.
  Le dépôt RemoteDisplay n'a pas besoin de changement pour cet ajustement
  graphique ; l'essai sur matériel réel reste nécessaire.

La référence de rendu est la pageHome validée le 28 novembre. Exécuter
`pio run -e nextion`, vérifier les PNG natifs `480×320` et le HMI/TFT
réextrait avant promotion vers `dev`.

## Mini-pompes doseuses en 3D (28 novembre 2026)

- pH : mini-pompe jaune avec tuyau jaune à gauche de Paramètres.
- ORP/chlore : mini-pompe rouge-orangé avec tuyau rouge à droite de Fonctions.
- Chaque doseur possède une phase **statique** et **4 phases animées** :
  rotor peristaltique + point lumineux dans le tuyau. `tmBlink` pilote les
  images toutes les **300 ms**.
- Le pH tourne **uniquement** pendant une injection confirmée par le bit 1
  de `globals.vaStates`, l'ORP uniquement lorsque le bit 2 est actif.
  Être en mode automatique ne suffit pas à lancer l'animation.
- La variable `vaDoseFrame` est ajoutée à la fin de `pageHome.page.toml` :
  aucun ancien identifiant n'est déplacé. Les composants texte historiques
  `tpHInject` et `tChlInject` restent déclarés mais masqués.
- Sprites RGB565-ready de 60×58 pixels au bas de l'atlas (y 618..676).
  L'animation de la filtration, les trois boutons et le transport Nextion
  UART/UDP demeurent inchangés. Valider ON/OFF et réveil sur le vrai écran.


## Correctif du design validé : carter et bandeau (28 novembre 2026)

- Carrosserie cylindre inox/bronze issue du **PNG de référence approuvé**,
  asset transparent RGB565-friendly `flowio-approved-cylindrical-pump-carter.png`.
- Aucun déplacement des pales (toujours à `219,136,42,42`) ni de la zone
  tactile de filtration `m1=(205,122,70,70)`.
- Bandeau uniformisé : température extérieure `(145,6,77,27)`, date
  `(230,6,95,27)`, heure `(336,6,72,27)`; positions des widgets live,
  pas uniquement des textes d'aperçu.
- Contrôler le nouveau PNG de `pageHome` réellement compilé à 480×320,
  les états doseurs au repos/en injection et les valeurs RTC en réel.


## Écartement des deux mini-doseuses (28 novembre 2026)

- Seules les mini-pompes animées sont écartées horizontalement de 9 px vers
  les bords, sans toucher à leurs dimensions 60×58 : pH `x=0`, ORP `x=420`,
  toutes deux `y=238`. L'espace avec les boutons est désormais de 10 px.
- Raccords de tuyaux maintenus aux mêmes points sur les jauges
  (pH x=18, ORP x=462). Les parcours lumineux suivent les raccords.
- Aucun redimensionnement ni déplacement des jauges, du carter central,
  des pales, de la zone tactile, des boutons, du bandeau ou du Wi-Fi.
- États d'injection et rafraîchissement existants inchangés.


## Tuyaux et température de l'eau — ajustement (28 novembre 2026)

- Les tuyaux pH et ORP sont désormais fins, arrondis et continus. Les couches
  métalliques parasites et les coudes anguleux ont été supprimés. Un pont
  statique à y=237 relie les sprites des jauges (y=47..236) aux sprites
  animés des doseuses (y=238..295), même après un rafraîchissement xpic.
- Seuls les tuyaux ont été retracés ; doseuses et boutons gardent leurs
  dimensions/positions, ainsi que l'animation et les états d'injection.
- `tWaterTemp` utilise désormais la police `SegoeUI_28_B` dans le champ
  centré `(190,73,100,31)`, compatible avec la valeur maximale `99.9°C`.
  Le pictogramme reste au-dessus et les deux cadrans inchangés.


## PageHome — zigzag doseurs et pictogramme eau (28 novembre 2026)

- L'icône d'eau d'origine (ladder + vagues et thermomètre) est légèrement
  agrandie de **27×22 à 32×26 px**, sans changer le champ de valeur
  `tWaterTemp`, les jauges ou le bandeau.
- Les tuyaux pH jaune et ORP rouge sont en **zigzag miroir**, avec jonction
  préservée x=18 / x=462 à la frontière jauge/doseur (y=236..238).
- Une impulsion **claire et contrastée de 5 px** parcourt les quatre
  segments du tuyau bas à chaque intervalle de 300 ms ; rotor et éclairage
  exclusivement quand les bits réels d'injection pH/ORP sont actifs.
- Les deux mini-pompes restent à `x=0` et `x=420`, leurs sprites restent
  à 60×58, et toutes les zones tactiles/boutons restent inchangés.
- Validation par l'image générée, HMI/TFT et test sur écran réel requis.


## Bandeau uniforme et espacement du pied de page (28 novembre 2026)

- `tAirTemp`, `tDate` et `tTime` partagent désormais la police bitmap
  native de l'heure : `Segoe24_MenuItems` en 24 px, rendue en gras.
  La température extérieure utilise un champ agrandi et centré à
  `(118,6,105,27)` afin de conserver les valeurs signées et l'unité °C.
  Les trois textes restent des composants **dynamiques** ; seule leur
  géométrie/police change, sans modifier la source des mesures ni les IDs.
- Les boutons Paramètres et Fonctions **conservent leurs tailles 96×53** et
  se déplacent uniquement de 12 pixels vers Alarmes, qui reste à sa place :
  Paramètres `(82,249)`, Alarmes `(192,249)`, Fonctions `(302,249)`.
  Les hotspots natifs suivent exactement les visuels.
- Espacement symétrique : 14px entre boutons et **22px entre chacun des
  doseurs et le bouton voisin** ; images de doseuses, tuyaux, carter
  cylindrique, valeurs pH/ORP et animations inchangés.


## Serpentins doseurs arrondis, 4 phases sur toute la longueur (28 novembre 2026)

- Les tuyaux pH jaune et ORP rouge-orangé forment des serpentins à
  **zigzags arrondis** (courbes Catmull-Rom), strictement symétriques.
  Les deux éléments graphiques de chaque tuyau utilisent les **mêmes
  points échantillonnés** ; la jonction jauge/doseur à y=237/238 reste
  raccordée y compris après un rafraîchissement de jauge et un réveil.
- Sens **mini-pompe → jauge**, identique pour les deux produits.
  Quatre impulsions, toutes les 300 ms : deux près de la mini-doseuse
  (y256, y246 dans les cinq sprites existants), puis deux près de la jauge
  (y231, y217, par commandes Nextion `cirs`). Les impulsions parcourent
  **tout le tuyau**, avec de plus grands bonds entre les phases.
- Les parties supérieures sont restaurées depuis les atlas existants avant
  chaque impulsion, évitant les points fantômes. Les deux bits d'injection
  réels (pH bit 1, ORP bit 2) conditionnent les animations indépendamment.
- **Aucune image supplémentaire** dans l'atlas (toujours 812×676), aucune
  modification de composants, IDs, coordonnées des boutons/mini-pompes,
  géométrie des cadrans, UART local ni transport Nextion UDP distant.
- Validation : tests statiques du sens des quatre phases, des commandes
  natives pH/ORP et du clignotement OFF, puis test des pixels des deux
  impulsions basses sur le véritable atlas compilé. Sur matériel, confirmer
  les quatre bonds et l'absence de scintillement après mise en veille.


## Sorties de tuyaux verticales sous les mini-doseuses (28 novembre 2026)

- Sous chaque mini-doseuse, un tuyau **vertical fixe** continue jusqu'au bord
  inférieur de l'écran (dernier pixel `y=319`). pH : jaune en `x=39` ;
  ORP : rouge orangé en `x=441`, avec la même épaisseur/couleur que leurs
  serpentins respectifs. Le tube démarre sous le pied de la pompe vers
  `y=296` et n'entre jamais dans les boutons.
- Aucun nouvel élément Nextion, aucune modification des images des pompes,
  des zones tactiles, des valeurs, du carter ni des animations en quatre
  phases (mini-doseuse → jauge) au-dessus. Les nouvelles sorties sont
  statiques : aucun ajout d'image ni de trame au protocole UART/UDP.
- Vérification pixel par pixel jusqu'à la dernière ligne des PNG/atlas.


### Deux raccordements sous chaque pompe — dessin corrigé

Après revue de la maquette, le tuyau d'injection ne doit **jamais** démarrer
au-dessus ou sur le côté de la pompe : il part de la **première prise sous
le corps** (pH x30, ORP x450), descend verticalement de 9 pixels jusqu'à y304,
fait un U doux vers l'extérieur, puis rejoint le serpentin existant en remontant
vers la jauge. Le **deuxième** tuyau part aussi sous le corps (pH x48,
ORP x432), reste droit et se termine au bord de l'écran y319. Deux raccords
par doseuse, pas trois. Les deux couleurs et les zones tactiles sont inchangées.
Les quatre positions d'impulsion restent orientées doseuse → jauge.


### Tuyaux arrondis validés — version sans serpentins (28 novembre 2026)

- Le trajet d'injection pH et ORP est maintenant **un seul tuyau arrondi**,
  sans succession de zigzags. Sous chaque pompe, la sortie intérieure
  (pH x30, ORP x450) descend de y295 à y304, fait un U unique autour de
  y309, puis remonte doucement à l'extérieur du corps vers la jauge.
- L'autre tuyau, sous la seconde prise (pH x48, ORP x432), reste
  parfaitement vertical jusqu'au bord inférieur y319. Aucun troisième
  raccord, aucun départ par le dessus.
- L'animation reste en **quatre phases / 300 ms**, en allant de la pompe
  vers sa jauge, y286 → y250 → y231 → y217, y compris au niveau du
  changement entre les sprites de pompe et de cadran.
- Les positions, dimensions, valeurs, boutons, zones tactiles et
  contenus du firmware/UDP ne sont pas modifiés.


### Référence visuelle et sens du rotor pH — 29 novembre 2026

- Retouche du tracé d'injection **uniquement** pour reproduire les deux
  tuyaux arrondis du visuel approuvé : sous la mini-pompe (pH x30 / ORP
  x450), petite descente verticale, U souple vers le bord extérieur
  (minimum environ y307), puis montée quasi droite et une courbe finale
  vers la jauge. Les tuyaux verticaux de sortie (pH x48 / ORP x432)
  et les éléments graphiques voisins sont inchangés.
- **Seule la mini-pompe pH inverse sa rotation** : angles du rotor
  `0°, -30°, -60°, -90°` au lieu de `0°, +30°, +60°, +90°`.
  La mini-pompe ORP conserve rigoureusement le sens d'origine.
- Les quatre positions du flux vont toujours de la mini-doseuse vers
  la jauge, les bits réels d'injection et le timer 300 ms restent identiques,
  sans nouveaux sprites ni changement UART/UDP/ESP32.
- Validation par simulation des phases pH/ORP, tracé des impulsions,
  vrais PNG/atlas 480×320 et compilation HMI/TFT.
