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
