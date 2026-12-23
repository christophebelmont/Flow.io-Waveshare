# Changelog

## 2026.12.15 — portage dans le dépôt firmware

- Nouvelle carte `flowio-link-card` (logo + lien `http://<IP>` dans un nouvel onglet). Carte État système : versions Flow.io, Nextion et Remote Display (ces deux dernières seulement si présentes).
- Carte État du bassin : jauges en demi-cercle (défaut) ou en barres (`gauge_style`), barre colorée selon les seuils, couleurs personnalisables pour eau/air (`colors`), zones de pression du cadran Nextion (échelle 0–2,5 bar).
- **Carte unique `flowio-card`** : une seule carte remplace les 18 cartes. Sections au choix (jauges, Pool, modes, état système, lien, filtration, traitement, équipements, actionneurs, forçage, sondes, PAC Polytropic, AquaGem, alarmes, gestion des alarmes, historiques, graphique), ordre réglable, séparateurs, titre et icône par section, nombre de colonnes (0 = auto, 1 à 4). Les anciennes cartes ne sont plus proposées seules : leurs configurations YAML doivent être migrées vers `sections:`.
- Éléments individuels dans la carte unique : mesures, entrées analogiques et numériques, sorties, valeurs, choix, réglages, logo Flow.io ; ajout en une fois de toutes les sorties, entrées et alarmes. Nouvel élément **Compteur d’eau** (total et débit de l’entrée i01).
- Nouveau bloc **État du bassin** (`pool_status`) : état général ou nom de l’alarme active, et phrase du mode Auto / Manu / Hiver avec la plage de filtration, comme l’accueil de l’interface web (sans jauges).
- Nouveau bloc **Synoptique piscine** : dessin du bassin avec pH, ORP, température d’eau, pression, doseurs et cuves, pompe de filtration, PAC et compteur d’eau (accessoires activables un à un), boutons Éclairage, Alertes, Robot et Réglages.
- Jauges : nouvelles formes `three_quarter` (3/4 de cercle) et `value` (valeurs seules) ; pH et pression affichés par défaut.
- Carte Modes : trois boutons Auto / Manuel / Hiver via `select.<instance>_pl_operating_mode`. Éditeur Équipements limité aux sorties équipement.

- Détection automatique des instances Flow.io par le registre Home Assistant, entités retrouvées par `unique_id` (indépendamment de leur identifiant) (plusieurs instances possibles, jamais mélangées) ; le préfixe `entity_prefix` et toute valeur par défaut sont supprimés. Sélecteur d’instance `controller` dans les éditeurs.
- Plus aucun accès MQTT direct : l’évaluation des alarmes passe par l’interrupteur natif `switch.<instance>_alm_enabled` (firmware).
- Champ `design` (`flowio` par défaut, ou `standard`) sur toutes les cartes, avec sélecteur dans chaque éditeur.
- Carte « Sonde » supprimée : la carte Sondes avec une seule entité la remplace.
- Éditeurs : instance résolue, listes d’entités limitées à l’instance choisie ; alarmes sans doublon ; entête en arcs de 270° avec min/max par défaut affichés.
- Jauges : échelles du firmware (eau 0–40 °C, air −10–45 °C, pH 6,4–8,4, ORP 350–900 mV, pression 0–2,5 bar comme le cadran Nextion) ; pH et ORP affichent les zones vert/orange/rouge du firmware (pH 6,8/7,0/7,6/7,8 ; ORP 500/620/760/820 mV), y compris dans l’entête.
- L’éditeur n’enregistre plus l’instance interne ; une carte sans instance utilisable affiche un message (choisir l’instance, ou aucune détectée).
- Cartes Polytropic et AquaGem intégrées.
- Carte PAC : présentation compacte (icônes d’état, cadran température réelle et consigne, blocs de températures, détails repliables).
- Carte AquaGem : réglage de la vitesse par pas de 50 tr/min (option `speed_step`).
- Les cartes affichent leur version dans la console du navigateur au chargement (aide au diagnostic du cache).
- Carte PAC : choix du mode de fonctionnement par liste déroulante (Standby = arrêt).
- Élément en affichage « valeur » : tuile compacte (libellé à gauche, valeur à droite, une seule ligne).
- Cartes PAC et AquaGem : plus de confirmation avant une commande (marche/arrêt, consigne, mode, vitesse).
- Logo Flow.io : variantes claire et sombre (fond transparent, option « Selon le thème » par défaut) ; la carte Lien n'affiche plus que la vague.
- Cartes supprimées : Piscine, État du bassin (entête), Modes, Équipements et Sondes ; leurs tests, captures et pages de démonstration sont retirés. README, exemples YAML et guide réécrits pour la carte unique.
- Éditeur : la liste des entrées numériques ne reprend plus par erreur les métriques de la pompe de filtration (identifiants 176 et suivants) ; elle se limite aux entrées i00 à i15 et indique comment activer leur diffusion.
- Éditeur : entrées analogiques, numériques et sorties repérées par leurs identifiants firmware exacts (tolère un nom ajouté à l’identifiant unique).
- Entrées analogiques : l’affichage par défaut est la valeur seule (les mesures Eau, Air, pH, ORP et Pression gardent le demi-cercle). Une entrée enregistrée sans affichage précisé passe donc en valeur seule.
- Listes déroulantes : le texte des options est lisible en thème sombre (il restait noir sur fond sombre).
- Éditeur : les entrées, sorties, valeurs, choix et réglages se choisissent par le nom de leur entité dans le menu « Ajouter », et la liste des sections affiche ce nom.
- Version alignée sur celle du firmware ; construction et tests via `pio run -e homeassistant`.
- Anciennes cartes : utilisées seules dans un tableau de bord (et non comme sections de la carte unique), elles affichent un avis d'obsolescence à la place de leur contenu.
- Carte Filtration : nouveau réglage `show_pump` (case « Afficher la pompe animée » dans l'éditeur) pour masquer la pompe animée de l'en-tête ; elle reste affichée par défaut.
- Carte Graphique : seul un titre vide affiche le nom de l'entité quand une seule série est présente (aucun titre sinon) ; un titre saisi, y compris « Graphique », est affiché tel quel. Le champ n'est plus prérempli avec « Graphique » et n'est jamais complété automatiquement.
- Carte unique : le titre général peut être effacé. Un champ vide n'est plus remplacé par « Flow.io » (seule une carte neuve porte ce titre par défaut) ; le titre vide n'est pas enregistré dans le YAML.

## 0.3.5 — en préparation

- Nouvelle carte `custom:flowio-alarm-detail-card` : tableau des alarmes (nom, condition) — icône rouge quand l'alarme est active, condition rouge si active, orange si inactive alors que l'alarme est latchée, verte sinon — et acquittement par ligne (`button.<instance>_alm_<id>_reset`, icône ↻, activé si `resettable`) ou « Acquitter les disponibles » ; choix des alarmes et classement par glisser-déposer dans l'éditeur.
- Nouvelle carte `custom:flowio-actuator-card` : tableau des actionneurs (nom, icône colorée à l'activation, durées de fonctionnement jour/semaine/mois/total lues dans les attributs de l'entité de commutation) sans interrupteur, avec remise à zéro par ligne (`button.<instance>_pd_reset_upt_*`) et « Tout remettre à zéro ». L'éditeur permet de choisir titre, sous-titre, préfixe, texte à retirer devant les noms et la liste des actionneurs, avec classement par glisser-déposer.
- Nouvelle carte `custom:flowio-state-history-card` : frise des états booléens (interrupteurs et capteurs binaires) sur les 24 h du jour, piste grise hors activation, icônes et segments à la couleur d'activation, badge de l'heure courante placé en haut de la frise, choix des entités, classement par glisser-déposer et texte retiré devant les noms (titre par défaut « Historique »). L'éditeur permet un nom affiché et une couleur d'activation par entité (`items[<entité>]`).
- Popups (tooltips) des graphiques ApexCharts : fond et texte forcés sur les variables du thème Home Assistant, pour rester lisibles en thème sombre même quand la détection du mode sombre échoue.
- Carte Équipements : quand l'attribut booléen `forced` (`true`/`false`) de l'entité de l'actionneur est actif, le libellé multilingue « Forcé » s'affiche aligné à droite de la tuile, sur la même ligne et avec la même police et couleur que l'état, et le cadre de la tuile passe au rouge avec un double « serpent » (deux segments opposés) alternant une phase rapide (un tour en 0,5 s) et une phase lente (un tour en 1 s), avec transitions progressives.
- Le test e2e du forçage cible explicitement le champ « Durée (minutes) », évitant l’ambiguïté avec le nouveau switch d’évaluation des alarmes.

## 0.3.4 — en préparation

- Correction ciblée de l’ouverture du dialogue « Système » sur mobile : le bouton interactif reste dans le composant Flow.io, hors du shadow DOM de l’en-tête natif Home Assistant.
- Emplacement de 44 px réservé juste après le titre pour conserver la disposition « titre + Système à gauche, badges à droite » ; repositionnement au redimensionnement du composant ou du titre et lors des transitions mobile/desktop.
- Bouton de secours conservé si le titre natif est introuvable ; nettoyage des éléments et des observateurs lors de la déconnexion du composant.
- Tests tactiles ajoutés pour l’ouverture et la fermeture du dialogue et les transitions mobile/desktop ; les assertions existantes d’alignement des badges sont conservées. Validation du dernier correctif encore à confirmer.
- Préparation des métadonnées et des notes ; synchronisation du lockfile et génération des artefacts encore requises avant release.
- Détails : [notes de release 0.3.4](docs/releases/v0.3.4.md).

## 0.3.3 — en préparation

- Icône « Système » native HA placée juste après le titre ; badges « Traitement » et « Alertes » alignés à droite, avec style Flow.io accordé au thème et icônes firmware dans le dialogue.
- Tension (V) et courant (A) ajoutés au diagnostic système depuis `sensor.<instance>_io_voltage` et `sensor.<instance>_io_current` ; le signal Wi-Fi n’apparaît que s’il est disponible.
- Actions de remplissage pH/désinfectant placées en icônes à infobulle à côté des jauges de cuves correspondantes.
- Remises à zéro des durées de filtration, pH et désinfection placées sous leurs compteurs dans « Horaires & durées » ; leur durée est ajoutée à l’affichage si nécessaire.
- Toutes les options des paramètres de chaque carte sont sélectionnées par défaut ; l’utilisateur peut décocher les éléments inutiles.
- Pourcentage des cuves agrandi ; volume restant et action de remplissage alignés au pied des jauges.
- Forçage temporaire placé dans la section Filtration de « Horaires & durées », avec un bouton harmonisé.
- Les nouvelles cartes occupent toute la largeur d’une vue Sections par défaut.
- Valeurs calculées et télémétrie regroupées dans une section configurable, alignée à gauche sur « Qualité de l’eau » et étendue sur toute la largeur ; les horaires restent placés avant cette section.
- Titre par défaut raccourci à « Supervision » ; bouton Système redessiné plus discret et fiabilisé pour le toucher sur mobile.
- Type de traitement déduit de `select.<instance>_pl_modes_dis`, sans réglage manuel redondant ; les modes, les équipements, les injections et les actions suivent le mode firmware actif.
- Routage distinct des commandes électrolyseur et désinfection chimique. En mode inconnu ou désactivé, les commandes dépendantes du traitement sont indisponibles. L’ancien `display.treatment` est accepté mais ignoré.
- Switch autonome Électrolyseur retiré des équipements ; « Pompe désinfectant » pilote l’électrolyseur en mode « Electrolyse », la pompe désinfectant pour « Chlore/Brome » ou « Oxygène actif ».
- Libellé de la mesure dans « Qualité de l’eau » fixé à « ORP », indépendamment du traitement actif.
- En mode électrolyse, la remise à zéro désinfection cible le compteur électrolyseur ; remplissage et estimation d’injection désinfectant masqués.
- Détails : [notes de release 0.3.3](docs/releases/v0.3.3.md).

## 0.3.2 — construite

- Libellé « Injecté aujourd’hui · estimé » déplacé sous chaque jauge pH/ORP correspondante.
- Détails : [notes de release 0.3.2](docs/releases/v0.3.2.md).

## 0.3.1 — en préparation

- Jauges agrandies et estimations d'injection placées sous la jauge correspondante.
- Détails : [notes de release 0.3.1](docs/releases/v0.3.1.md).

## 0.3.0 — en préparation

- Espacements et alignements uniformisés entre les sections, cuves rapprochées des équipements et section Horaires remontée.
- Titres Supervision et Historique harmonisés, icônes mises en valeur et badge d'alarme vert à zéro / rouge clignotant en cas d'alarme.
- Diagnostic de configuration masqué en l'absence d'entités manquantes.
- Détails : [notes de release 0.3.0](docs/releases/v0.3.0.md).

## 0.2.0

- Entête native compacte avec traitement et compteur d'alarmes.
- Jauges compactes et durées intégrées à la frise de filtration.
- Estimations d'injection et configuration étendue des équipements, cuves et diagnostics.
- Notes : [release 0.2.0](docs/releases/v0.2.0.md).

## 0.1.0

- Première version stable ; voir [notes de release 0.1.0](docs/releases/v0.1.0.md).
