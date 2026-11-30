# Outils Nextion maintenus

La chaîne Nextion 7.0.0 utilise nxwright épinglé, installé dans un environnement
Python séparé sous `.pio/nextion-nxwright-venv/`. La compilation et la
synchronisation se font localement, sans flasher l'ESP32 ni le Nextion.

## Commandes (depuis la racine)

| Commande | Fonction |
|---|---|
| `pio run -e nextion` | Compiler les deux familles HMI avec caches indépendants ; sorties ignorées sous `.pio/nextion-output/`, export des trois TFT et du manifest vers `binary/`. |
| `pio run -e nextion -t sync` | Importer les HMI Editor, compiler les trois modèles, vérifier et publier les releases locales, les PNG et le manifest. |
| `pio run -e nextion -t force` | Reconstruire les trois modèles depuis les sources, sans contrôle de provenance ni cache ; exporter les trois TFT fraîchement compilés dans `binary/` ; ne modifie pas les releases suivies par Git. |
| `pio run -e nextion -t manifest` | Exporter les compilations locales validées et correspondant aux sources actuelles, ou les releases versionnées si le cache est absent/invalide ; sans compiler. |

Les sorties de `force` (deux HMI, trois TFT) se trouvent dans `.pio/nextion-output/` et `.pio/nextion-output/800x480/7.0.0/`. La commande `manifest` vérifie les empreintes des entrées et sorties de chaque famille, puis conserve les TFT locaux valides. Un cache absent, périmé ou corrompu entraîne un repli explicite vers la release versionnée de cette famille. Les deux TFT 800x480 sont toujours sélectionnés ensemble. Utiliser `sync` pour publier durablement.

## Travailler avec Nextion Editor

1. Modifier et enregistrer le HMI dans `nextion/releases/7.0.0/`, puis fermer
   Nextion Editor avant la synchronisation.
2. Exécuter `pio run -e nextion -t sync`.
3. Examiner `git status` et `git diff`, puis tester les TFT sur les écrans réels.
4. Commiter ensemble les HMI, les sources nxwright, les TFT, les PNG et les
   fichiers `editor-sync.json` modifiés. Le push reste manuel.

La synchronisation sauvegarde les deux HMI et leurs sources dans
`.pio/nextion-sync/`. Elle compare le HMI de référence Git, le HMI modifié et
les sources locales ; elle refuse les conflits et les modifications des images
contrôlées par les générateurs Python. Ces dernières doivent être réalisées
dans les scripts de rendu correspondants. En l'absence de reçu précédent, le
point de référence initial est déduit de l'historique Git : vérifier le diff.

Le mode simulation ne modifie ni les sources ni les releases :

```bash
FLOW_NEXTION_SYNC_PREVIEW=1 pio run -e nextion -t sync
```

Sous PowerShell :

```powershell
$env:FLOW_NEXTION_SYNC_PREVIEW="1"
pio run -e nextion -t sync
Remove-Item Env:FLOW_NEXTION_SYNC_PREVIEW
```

Le 5″ et le 7″ partagent le HMI NX8048P050, mais nécessitent deux TFT avec des
identifiants matériels différents. La synchronisation réutilise le compilateur
800x480 et les tests existants, y compris les comparaisons strictes avec les
régions et événements approuvés. Un changement volontaire au-delà de ces
contrats exige d'adapter et de valider les tests avant publication.

Les releases ne sont promues qu'après les deux chaînes de compilation et de
validation. En cas d'erreur, les sources et les fichiers de synchronisation
sont restaurés ; si l'erreur se produit pendant la publication, une sauvegarde
des releases et des fichiers exportés permet également leur restauration.

## Fichiers utiles

| Script | Rôle |
|---|---|
| `pio_nextion_targets.py` | Cibles PlatformIO |
| `run_nextion.py` | Orchestration des deux familles, caches, importation et publication locale |
| `check_editor_sync.py` | Contrôle de provenance HMI et reçus SHA-256 |
| `build_nextion_800x480.py` | Compilation native des deux TFT 800x480 |
| `stage_nextion_800x480_release.py` | Validation et promotion des releases 5″/7″ |
| `refresh_nextion_manifest.py` | Export des trois TFT et vérification du manifest |

La validation logicielle ne dispense pas de tester chaque modèle sur le
matériel réel. Aucun commit ni push GitHub n'est exécuté par `sync`.
