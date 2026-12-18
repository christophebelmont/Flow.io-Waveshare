# Outils de fabrication Nextion

`hmi_fabricate.py` : reconstruit un HMI 800 × 480 modifié, refuse tout changement hors des pages déclarées et compile les TFT 5″ et 7″. `test_nextion_calibration_runtime.py` : simule la page `pageCalib` avec ses trames exactes.

La [procédure officielle](../PROCEDURE_FABRICATION_HMI_TFT.md) définit les commandes, entrées, preuves, validations et conditions de publication. Lancer les commandes à la racine du dépôt avec l'environnement NXWright épinglé. Les deux HMI et trois cibles TFT sont décrits dans le [README Nextion](../README.md).

| Phase | Entrée opérationnelle |
|---|---|
| 1 | `hmi_reference.py prepare --model <modèle> --page <page>` |
| 2 | `hmi_reference.py wallpaper` — présentation et verrouillage du PNG exact après approbation |
| 3 | `hmi_reference.py design`, édition de la copie native, `plan-review`, puis `finish-design --review <revue.json>` |
| 4 | `hmi_reference.py fabricate` — fabrication avec cache et aperçus natifs ; `runtime --stage <dossier> --scenario <json>` ; validation automatique du HMI exact après revue réelle et fond approuvé |
| 5 | `hmi_reference.py verify-tft --stage <dossier> --approved-sha <sha>` |
| 6 | `prepare-update --stage <dossier> --approval <json> --destination <dossier neuf>`, `firmware-impact --base <commit compatible>`, puis transfert vérifié ; ou `publish-release --release-stages <dossier 3.5> <dossier 5/7>` pour une release complète |

Les paramètres exacts sont ceux de la procédure et de `hmi_reference.py --help`. Aucun HMI/TFT n'est publié avant les validations requises. Les contrôles Pillow, géométrie, protocole et intégrité doivent réussir ; l'inspection visuelle native est indispensable.

`pio run -e nextion -t manifest` reconstruit uniquement les copies OTA et leur manifeste local. Aucun fichier de `binary/` n'est suivi par Git. Les HMI/TFT de la version courante sont committés directement dans releases/.

Le scénario réutilisable Anim 800 × 480 se trouve dans `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/anim-runtime-scenario.json`. Il couvre les retours confirmés, les commandes tactiles, les modes et des valeurs formatées ; compléter les essais selon les modifications.

### Enchaînement des phases 4–6

`hmi_reference.py complete --model <modèle> --scenario <scenario.json> --destination <colis> --base <commit-compatible>`
fabrique et simule, puis s'arrête si la revue visuelle native est absente. Reprendre avec
`--stage <phase4> --approval <revue-visuelle.json>` après inspection effective des captures :
les empreintes attendues sont dans `process-report.json`. Le reçu automatique, les TFT
vérifiés et le colis isolé sont générés sans redemander une approbation du fond inchangé.
Le transport Git authentifié utilise le plan différentiel ; une fois publié,
`confirm-publication --stage <phase4> --destination <colis> --branch <branche> --commit <SHA>`
vérifie le résultat distant. Aucun flash et aucune compilation parallèle.
Les cas simples déjà explicités dans les contrats peuvent remplacer `--scenario`.
Voir la procédure officielle pour les mesures de cadrans et le format de revue.
