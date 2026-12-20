# Suivi · carte unique `flowio-card`

Branche : `feature/carte-unique` (issue de `dev`). Dernier commit de référence : `d39b270c`.
Objectif : une seule carte Flow.io remplace les 18 cartes actuelles. Les règles permanentes du projet restent dans `SUIVI.md`.

## Décisions validées

### Principe
- Une seule carte `flowio-card`, avec des **sections au choix** ; les 18 cartes actuelles sont supprimées du sélecteur Home Assistant.
- Chaque section **réutilise la carte existante** : visuels, options et éditeurs conservés à l'identique.
- Pas de migration automatique des anciens tableaux de bord : les configurations YAML doivent être migrées vers `sections:` (à documenter).

### Réglages généraux
- Titre, instance Flow.io (détection automatique, jamais codée en dur), design (`flowio` / `standard`).
- Nombre de colonnes : 0 = automatique, 1 à 4. Réglage global de la carte. Arbitrage carte par carte à reprendre quand toutes les sections seront revues.

### Sections (toutes les cartes sont intégrées)
- **Piscine** : État du bassin (jauges), Pool, Modes, État système, Lien.
- **Équipements** : Filtration, Traitement, Équipements, Actionneurs, Forçage, Sondes.
- **Appareils RS485** : PAC Polytropic, AquaGem. **Pas de détection** : toujours proposées, l'utilisateur les ajoute ou non à la main (la PAC peut être désactivée l'hiver tout en étant présente).
- **Alarmes** : Alarmes, Gestion des alarmes (`alarm-detail`).
- **Historique** : Historique, Historique des états, Graphique.
- Les trois sections Filtration, Polytropic et AquaGem gardent leurs visuels animés actuels.

### Éditeur
- Réglages dans l'éditeur ; l'aperçu est celui de Home Assistant (l'aperçu intégré a été retiré : il faisait doublon).
- Sections en liste ordonnée (monter / descendre, case d'affichage, suppression), ajout par groupes déroulants.
- Un clic dans l'aperçu doit ouvrir les réglages de la section (prévu, non fait).
- Éléments rangés par groupe, comme dans la carte « Flow.io Piscine ».

### Icônes
- Icônes parlantes par défaut sur chaque élément, section et groupe (comme la carte Pool).
- Changeables via le sélecteur d'icônes de Home Assistant : éléments, sections et groupes (champ `icon: mdi:xxx`).
- Icônes par défaut proposées : groupes Piscine `mdi:pool`, Équipements `mdi:tune-variant`, RS485 `mdi:serial-port`, Alarmes `mdi:bell-alert-outline`, Historique `mdi:chart-line` ; sections voir `src/unified-model.ts`.

### Séparateurs
- Élément `type: separator` : titre et icône facultatifs, style plein, pointillé ou espace, placé entre sections **et** entre éléments d'une même section.

### Modes d'affichage par élément
- **Jauges** : valeur, barre, demi-cercle, 3/4 de cercle, avec les codes couleurs adéquats (pH, ORP, pression Nextion, température eau/air). Choix jauge par jauge.
- **Interrupteurs** : interrupteur à bascule (style demandé), case à cocher, bouton, tuile, pastille d'état en lecture seule ; segmenté (Arrêt / Auto / Marche) pour les éléments à trois états. L'icône seule est écartée.
- Les équipements commandables gardent la confirmation ou le verrou contre les bascules accidentelles.

### État système
- L'ordre des valeurs doit être réglable dans l'éditeur.

## État au 17/12/2026 au soir (reprise demain)
- Branche `feature/carte-unique`, dernier commit de code : `d0fb6704` (étape 1 par éléments). Version testée dans HA : release `v2026.12.15.28` (`016e6f2a`) pour l'éditeur de base ; l'étape 1 n'est pas encore essayée dans HA.
- Rappel : après une mise à jour du bundle, faire **Ctrl+Maj+R** dans HA (cache du navigateur, qui avait fait croire à un défaut).
- Décisions du 17/12 :
  - une carte neuve ne contient que la section Lien ;
  - pas de détection de Polytropic et AquaGem : toujours proposées, l'utilisateur les ajoute à la main ;
  - l'aperçu intégré à l'éditeur est retiré (doublon avec celui de HA) ;
  - la section monolithique « Piscine » est retirée : on compose élément par élément ;
  - ordre des groupes d'ajout : Piscine, Entrées, Équipements (sorties) ;
  - jauges : demi-cercle par défaut, pas de pastille de qualité (codes couleurs seuls) ;
  - interrupteurs : toggle par défaut (dessin de référence), case à cocher, bouton, tuile, pastille d'état.
- Pour la suite : éléments Traitement, Alarmes (une par alarme), Système (une valeur par élément, ordre réglable), Historique (un graphique par mesure ou état) ; les blocs composites (Filtration, Polytropic, AquaGem, historiques, graphique) restent des éléments entiers.
- Entrées du firmware (`src/Core/Values/catalog.json`) : analogiques `a00` à `a23` (suffixes `io_orp`, `io_ph`, `io_psi`, `io_wat_tmp`, `io_air_tmp`…), numériques `i00` à `i15` (suffixes `data_160`…), valeurs calculées `v00` à `v04`. Sorties : suffixes `io_flt_pmp`, `io_ph_pmp`, `io_chl_pmp`, `io_chl_gen`, `io_wat_htr`, `io_robot`, `io_lights`, `io_fill_pmp`.

## Fait (commit `d39b270c`, branche poussée)
- `src/unified-model.ts` : modèle, validation, sections, séparateurs, colonnes, configuration transmise aux cartes réutilisées.
- `src/flowio-card.ts` : rendu de la carte unique.
- `src/flowio-card-editor.ts` : éditeur (réglages, liste de sections, groupes d'ajout, aperçu, options de chaque section via l'éditeur de sa carte).
- `src/flowio-cards.ts` + `src/index.ts` : les anciennes cartes restent chargées comme composants, sans s'enregistrer seules.
- Jauges `three_quarter` (3/4 de cercle) et `value` (valeurs seules) dans la carte État du bassin ; pH et pression ajoutés aux mesures par défaut.
- Tests `tests/unified-model.test.ts` ; démo `demo/cards.html` (paramètre `?c=` pour les colonnes) ; changelogs français et anglais.
- Vérifié : `tsc`, compilation, 158 tests unitaires, rendu de la carte dans la démo.

## Refonte « élément par élément » (étape 1 faite)
- Les éléments s'ajoutent un par un (composant `flowio-element`) : mesures Eau, Air, pH, ORP, Pression (jauges : demi-cercle par défaut, 3/4 de cercle, barre, valeur ; pas de pastille de qualité, les zones de couleur suffisent), entrées analogiques (`sensor`), entrées numériques (`binary`), sorties (`switch` : interrupteur par défaut, case à cocher, bouton, tuile, pastille d'état).
- Chaque élément : nom, icône, mode d'affichage, entité (filtrée sur l'instance choisie).
- Ordre des groupes d'ajout : Piscine, Entrées, Équipements (sorties), puis Appareils RS485, Alarmes, Historique.
- La section monolithique « Piscine » est retirée. Les autres cartes entières (État du bassin, Modes, Équipements, Sondes, Traitement…) restent proposées en attendant leur remplacement par des éléments.
- Limite actuelle : la commande d'une sortie est un simple marche/arrêt, sans le verrou et la confirmation de la carte Équipements.

## Étape 2 (18/12/2026 matin, travail autonome, non testée dans HA)
- Élément **Logo Flow.io** (image fournie, recadrée avec marges égales, fond `#0d1117`) : proposé dans Piscine, et contenu d'une carte neuve à la place du lien.
- Nouveaux éléments : **valeur** (ligne, tuile, texte), **choix** (liste déroulante, boutons : `select.select_option`), **réglage** (champ, curseur, boutons + et − : `number.set_value`).
- Boutons **« Toutes les sorties / entrées analogiques / entrées numériques / alarmes »** : ajoutent d'un coup les éléments de l'instance (reconnus par l'`unique_id` du registre HA : `io_*` pour les sorties et entrées analogiques, `data_160` à `data_179` pour les entrées numériques, `alm_*` pour les alarmes). À vérifier sur ton installation : les motifs sont déduits du firmware, pas essayés dans HA.
- Groupe **Système** ajouté. Cartes entières **remplacées par des éléments** et plus proposées à l'ajout : État du bassin, Modes, Équipements, Sondes (leurs types restent lus dans un YAML existant). Restent proposées : Filtration, Traitement, Actionneurs, Forçage, Polytropic, AquaGem, Alarmes, Gestion des alarmes, État système, Lien, Historique, Historique des états, Graphique.
- Guide utilisateur : section « 4 bis » sur la carte unique, avec exemple YAML.
- Limites connues : commande des sorties en simple marche/arrêt (pas de verrou ni de confirmation) ; les noms par défaut viennent du `friendly_name` de HA (préfixe « Flow.io Waveshare » compris : renommer dans l'élément) ; pas d'ordre réglable dans État système (point 3) ; pas d'e2e pour `flowio-card` ; code des anciennes cartes pas encore nettoyé ; ajout en une fois sans détection de doublons.

## Carte PAC Polytropic (18/12/2026, d'après la table Modbus RS485 fournie)
- Interrupteur marche/arrêt **optionnel** (`show_switch`, affiché par défaut), réglable dans l'éditeur de la carte.
- Affiché : mode de fonctionnement (registre 1000, bits 0 à 3 : Standby, Auto, Cooling/Heating + Smart/Boost/Eco), circulation d'eau (bit 3 du mot 0), dégivrage (bit 15 du mot 3), consigne ±, températures (compresseur sortie et entrée, entrée et sortie d'eau, échangeur, extérieure, IPM), ventilateur 1 seul (vitesse brute tr/min), tension, courant, code défaut EA01 à EA19.
- Retirés de l'affichage : température du bassin, fréquence compresseur en ligne (reste utilisée pour l'état « En chauffe » et le ventilateur animé).
- Hypothèses à vérifier sur ton installation : le mode est lu dans la métrique 27 (mot de commande = registre 1000) ; la circulation d'eau est le `binary_sensor` de la métrique 10 (`data_186` pour le slot 7), « Non diffusée vers HA » s'affiche si le firmware ne la publie pas.

## À faire (liste du 17/12 : en grande partie réalisée depuis, voir les sections suivantes)
0. Remplacer les cartes entières encore proposées (État du bassin, Modes, Équipements, Sondes, Traitement, Alarmes…) par des éléments, puis les retirer. Ajouter l'ajout en une fois de toutes les sorties et de toutes les entrées, et reprendre le verrou et la confirmation de commande des équipements.
1. **Essayer l'éditeur dans Home Assistant** (non testé visuellement : la démo n'a pas les composants de formulaire de HA) et corriger ce qui ressort.
2. Mode d'affichage **par élément** : jauges (valeur, barre, demi-cercle, 3/4 de cercle) et interrupteurs (cinq modes + segmenté). Aujourd'hui seule la forme des jauges de la section État du bassin existe, pour toute la section.
3. **Ordre des valeurs** de la section État système.
4. **Icônes par élément** et par groupe (aujourd'hui : icône de section et de séparateur).
5. **Colonnes** : arbitrage carte par carte une fois les sections revues.
6. **Clic dans l'aperçu** : ouvre les réglages de la section.
7. Tests e2e (`pio run -e homeassistant -t e2e`) : adapter ou ajouter pour `flowio-card` ; régénérer les captures du README si elles changent.
8. **Guide utilisateur** à réécrire pour la carte unique ; section « Migration » (ancienne carte → `sections:`).
9. Nom de la ressource HACS et version à décider.
10. Retirer ensuite le code mort : éditeurs et modèles des anciennes cartes qui ne servent plus.

## Hors sujet restant (anciens points)
Utilisateurs HA non administrateurs, alarmes en double pour `flowiolab`, test natif `test_ha_alarm_discovery.py`, captures du README, sensor « Version Flow.io », suppression de la branche `feature/io-mqtt-externe`.

### Présentation compacte (18/12/2026)
La carte PAC reprend l'esprit de l'écran réel mais avec nos représentations : rangée d'icônes d'état (mode, circulation d'eau, ventilateur, compresseur, dégivrage, allumées ou grisées), cadran 3/4 (centre = température réelle de l'eau = entrée d'eau ; arc = consigne ; pastille orange = consigne avec − et +), quatre blocs (eau entrée/sortie, extérieur, compresseur sortie/entrée, échangeur), détails techniques repliés (IPM, ventilateur 1, tension, courant, code défaut). Interrupteur optionnel dans l'en-tête.

## Liste de modifications en attente (18/12/2026)
### PAC Polytropic
- **Choisir le mode de fonctionnement** : FAIT. Liste déroulante alimentée par `select.<instance>_pd7_mode` (options = libellés configurés dans le firmware, état = mode courant ; commande `pooldevice.mode`). Confirmation avant envoi ; le premier mode (Standby) arrête la PAC. La liste n'apparaît que si l'entité existe.
- PAC (18/12) : bloc « Électrique » (tension, courant, code défaut) ; IPM dans le bloc Compresseur ; vitesse brute du ventilateur 1 affichée dans l'icône du ventilateur ; « Détails techniques » supprimé.

## Audit du 18/12/2026
Vérifié : `tsc`, 167 tests, build ; aucune référence au propriétaire du dépôt, à `fio`, à une instance codée en dur ni à du MQTT direct ; `binary_sensor` pour les métriques booléennes confirmé dans le firmware (`syncDataSensors`, `pl_on` = `True`).
Corrigé : code mort de la carte PAC (imports et CSS), circulation d'eau / dégivrage « indisponible » au lieu de « inactif », README (la carte unique n'y figurait pas), doc PAC (mode, présentation, pas de vitesse).
Reste à faire / à signaler :
- Aucun test automatique de `flowio-card`, `flowio-element` ni de l'éditeur (seul le modèle est testé) ; pas de e2e de la carte unique ni de la carte PAC.
- Captures du README et exemples YAML (`examples/`, `demo/index.html`) toujours basés sur les anciennes cartes.
- Confirmations : retirées partout dans les cartes PAC et AquaGem (18/12), comme pour les sorties.
- Voyant « Compresseur » de la PAC : gris tant que la fréquence (métrique étendue 34) n'est pas diffusée vers HA.
- Liste « Valeurs » du menu Ajouter : tous les capteurs de l'instance (longue).
- Version affichée en console codée à la main (`src/version.ts`, vérifiée par test), sans numéro de build.
- Bundle de 1,1 Mo (anciennes cartes encore embarquées comme composants).

## Suppression des anciennes cartes (18/12/2026)
Supprimées : Piscine, État du bassin (entête), Modes, Équipements, Sondes, avec leurs 33+ tests e2e Playwright, la démo `demo/index.html`, les captures du README, `docs/DISPLAY.md` et `docs/INJECTIONS.md`, plus les modules devenus orphelins (jauge, horaires, panneau firmware, alarmes de maintenance, tuiles). Restent 12 tests e2e (dont un nouveau pour la carte unique) et 164 tests unitaires.
À savoir : des modèles de données de la carte Piscine (`model.ts`, `header-model.ts`, `injection-model.ts`, `timing-model.ts`…) sont encore importés par des blocs conservés ; un nettoyage plus fin du code mort est possible. `docs/CHEMISTRY.md`, `DESIGN.md`, `TIMING.md` et `MAINTENANCE.md` sont à relire. Les images README des blocs restants (filtration, traitement, alarmes, état, forçage, graphiques, historiques) ne sont plus régénérables automatiquement.

## Synoptique piscine et compteur d'eau (18/12/2026, validé par l'utilisateur)
Nouveau bloc `synoptic` de la carte unique (`src/flowio-synoptic-card.ts`, `src/synoptic-model.ts`) : dessin vectoriel du bassin, avec cadrans pH / ORP / pression (zones de qualité du firmware), température d'eau, température extérieure, logo Flow.io, canard et bouée flamant (qui clignent des yeux), canalisation métallique translucide animée, pompes doseuses péristaltiques avec bidons gradués (niveau rouge sous 20 %), pompe de filtration et PAC avec boutons marche/arrêt, plaque MODE (`select.<instance>_pl_operating_mode`), consigne sur l'écran de la PAC (`pd7_setpoint`), vitesse (tr/min) et débit (l/min, comme le Nextion) de la pompe si les deux sont publiés, compteur d'eau à 9 chiffres (litres, 3 derniers en rouge), vanne de remplissage (désactivée par défaut), boutons Éclairage / Alertes / Robot / Réglages. Chaque accessoire s'active avec une case `show_*` (YAML à plat). Entrées lues : total sur `meter_input` (i01, « Water Meter »), débit sur `flow_input` (i05, « Flow Meter ») ou `flow_entity`. Retour visuel (pulsation) entre le clic et la confirmation du firmware ; pas de confirmation de commande. Hélices de la pompe et de la PAC redessinées en vectoriel, centrées sur le moyeu.
Nouvel élément « Compteur d'eau » (tuile ou ligne). Menu Ajouter : les entrées numériques listent aussi impulsions, fréquence, total et débit converti de chaque entrée (ex. « Flow Meter »).
Limites connues : pas de test automatique du synoptique au-delà du modèle (`tests/synoptic-model.test.ts`) ni e2e ; disposition fixe (pas de placement libre) ; « Total converti » (`data_65`) non diffusé vers HA par défaut (« Diffusion des données ») ; compteur et débit supposent les entrées i01 et i05 (réglables) ; quelques pixels bleus de l'ancienne hélice de la PAC peuvent dépasser de l'ouverture ; rendu vérifié sur la démo uniquement, hors firmware réel.
Idées restantes : placement libre des accessoires, aiguille sur les cadrans, retour d'alerte plus détaillé.
Fin de la liste : `tsc`, 174 tests unitaires et build verts ; branche fusionnée dans `dev` (voir l'historique git).

## État du bassin (18/12/2026)
Bloc `pool_status` (`src/flowio-pool-status-card.ts`, `src/pool-status-model.ts`) : oublié lors de la suppression de la carte d'entête. Textes repris de l'interface web (`pool.summary.*`, `pool.state.*` dans `fr.json`) ; sans jauges. L'ancien calcul (`poolStatus`, `statusDescription`) est retiré de `header-model.ts`.

## Cartes rendues inopérantes et pompe de filtration (20/12/2026)
- Les anciennes cartes ne s'affichent plus seules. `src/section-element.ts` introduit la marque `data-flowio-section`, l'avis `flowio-obsolete-notice` et la base `FlowioSectionElement` (rendu via `renderSection()`). `flowio-card` marque chaque composant qu'elle instancie ; les 15 cartes héritent de la base. Hors carte unique, une carte affiche l'avis d'obsolescence à la place de son contenu (choix validé : avis au rendu, pas de renommage des tags).
- Démo `demo/cards.html` : ses cartes sont marquées comme sections pour rester visibles ; nouveau test e2e `e2e/section-gate.spec.ts` (carte seule → avis).
- Carte Filtration : réglage `show_pump` (case « Afficher la pompe animée » dans l'éditeur) pour masquer la pompe animée de l'en-tête ; `src/filtration-model.ts`, éditeur de la carte, `tests/filtration-card.test.ts`, e2e `e2e/filtration-card.spec.ts`.
- Vérifié : `tsc`, 178 tests unitaires, build, 13 tests e2e.
- Reste : les cartes internes (`flowio-element`, `flowio-machine`, `flowio-graph-chart`, `flowio-history-chart`, `flowio-order-list`) ne sont pas des cartes proposées et ne sont donc pas filtrées.

## Titre de la carte graphique (20/12/2026)
`src/graph-model.ts` et `src/flowio-graph-card.ts` : le titre par défaut n'est plus la chaîne `'Graphique'` (comparaison de chaîne retirée). Le modèle conserve `title` vide par défaut, et le rendu n'affiche le nom de l'entité que si le titre est vide et qu'une seule série est présente ; sans titre ni série unique, l'en-tête n'affiche aucun nom (plus de repli automatique sur « Graphique »). Un titre saisi, y compris « Graphique », est affiché tel quel. Le champ de l'éditeur n'est donc plus prérempli avec « Graphique » (libellé « Titre (vide : nom de l'entité) ») et n'est jamais complété automatiquement. `src/flowio-graph-chart.ts` : l'`aria-label` du graphique omet le titre absent au lieu de produire une virgule orpheline. Tests : `tests/graph-card.test.ts`, e2e `e2e/graph-card.spec.ts`.

## Titre général de la carte unique (20/12/2026)
`src/unified-model.ts` : `normalizeUnifiedConfig` ne retombe plus sur `'Flow.io'`. Le titre passe par le même helper que les autres champs (`text(raw.title, 'title') ?? ''`) : absent ou vide → chaîne vide, valeur non textuelle → erreur. `serializeUnifiedConfig` omet `title` quand il est vide (champs vides omis, comme le reste du YAML). `src/flowio-card.ts` : `getStubConfig` porte toujours le titre « Flow.io » pour une carte neuve, mais un champ vidé dans l'éditeur n'est plus réécrit. Tests : `tests/unified-model.test.ts`, e2e `e2e/unified-card.spec.ts` (aller-retour éditeur → YAML → éditeur).
