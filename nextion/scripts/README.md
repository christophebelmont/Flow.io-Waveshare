# Outils de fabrication Nextion

La [procédure officielle](../PROCEDURE_FABRICATION_HMI_TFT.md) définit les commandes, entrées, preuves, validations et conditions de publication. Lancer les commandes à la racine du dépôt avec l'environnement NXWright épinglé. Les deux HMI et trois cibles TFT sont décrits dans le [README Nextion](../README.md).

| Phase | Entrée opérationnelle |
|---|---|
| 1 | `hmi_reference.py prepare --model <modèle> --page <page>` |
| 2 | `hmi_reference.py wallpaper` — présentation et verrouillage du PNG exact après approbation |
| 3 | `hmi_reference.py design`, édition de la copie native, puis `finish-design --review <revue.json>` |
| 4 | `hmi_reference.py fabricate` — fabrication et aperçus natifs ; validation propriétaire du HMI exact |
| 5 | `hmi_reference.py verify-tft --stage <dossier> --approved-sha <sha>` |
| 6 | Publication ciblée OTA via candidat actif, ou `publish-release --release-stages <dossier 3.5> <dossier 5/7>` pour une release complète |

Les paramètres exacts sont ceux de la procédure et de `hmi_reference.py --help`. Aucun HMI/TFT n'est publié avant les validations requises. Les contrôles Pillow, géométrie, protocole et intégrité doivent réussir ; l'inspection visuelle native est indispensable.

`pio run -e nextion -t manifest` reconstruit uniquement les copies OTA et leur manifeste local. Aucun fichier de `binary/` n'est suivi par Git. Les archives de release et candidats sélectionnés restent canoniques.
