# Chaîne Nextion 7.0.0 — documentation des outils existants

> **Nouvelle procédure officielle (5 décembre 2026) :** [PROCEDURE_FABRICATION_HMI_TFT.md](../PROCEDURE_FABRICATION_HMI_TFT.md). Ce document inventorie des commandes historiques ; leur présence ne certifie pas qu'elles respectent déjà la nouvelle procédure. Aucun automatisme de publication hérité ne doit remplacer la validation exigée.

La **référence unique** est le fichier HMI officiel dans `nextion/releases/7.0.0/`.
Nxwright (version épinglée, environnement Python isolé dans `.pio/`) sert
à extraire les HMI, vérifier un aller-retour sans perte et compiler les TFT.
Il existe **deux projets HMI** pour **trois écrans** :

- `NX4832K035_011` : 3,5 pouces, 480 × 320.
- `NX8048P050_011` : HMI commun aux 5 et 7 pouces, 800 × 480.
  Les TFT des modèles `NX8048P050_011` et `NX8048P070_011` sont
  compilés séparément ; leurs identifiants matériels ne sont pas interchangeables.

## Utilisation

| Commande | Fonction |
|---|---|
| `pio run -e nextion` | Détecter les changements HMI, extraire, contrôler nxwright, simuler les pages, compiler les trois TFT, vérifier le manifeste puis publier les artefacts validés sur la branche courante. |
| `pio run -e nextion -t sync` | Même pipeline HMI maître, pour intégrer les modifications de Nextion Editor. |
| `pio run -e nextion -t force` | Forcer le contrôle, les simulations et la recompilation depuis les deux HMI officiels, même en présence d'un cache valide. |
| `pio run -e nextion -t manifest` | Exporter les TFT déjà disponibles et vérifier le manifeste sans reconstruire les HMI et sans publication GitHub automatique. |

### Modification depuis Nextion Editor

Modifier et enregistrer le HMI officiel du modèle concerné, fermer Nextion
Editor puis lancer `pio run -e nextion`. **Aucun `prepare` manuel n'est
nécessaire.** Le programme extrait le HMI modifié et synchronise la source
nxwright dérivée uniquement après réussite des validations.

### Modification des sources par ChatGPT / développeur

1. Extraire une copie éditable du HMI : `python nextion/scripts/hmi_reference.py prepare --model NX8048P050_011`.
2. Modifier uniquement la copie dans `.pio/nextion-hmi-edit/NX8048P050_011/source/`.
3. Reconstruire et contrôler le nouveau HMI, puis les TFT :
   `python nextion/scripts/hmi_reference.py apply --model NX8048P050_011`.

Remplacer `NX8048P050_011` par `NX4832K035_011` pour le 3,5 pouces.

## Validation et sécurité

Le pipeline refuse les conflits entre un HMI modifié et des sources nxwright
modifiées indépendamment. Il exige l'équivalence des pages, événements,
polices et images après extraction/reconstruction. Les captures natives de
toutes les pages sont conservées sous `.pio/nextion-output/<MODELE>/7.0.0/hmi-master-pages/`.
Les deux TFT 800 × 480 sont contrôlés par leur identifiant matériel,
leur taille et leurs empreintes SHA-256.

Après validation locale, le commit/push automatique ne prend en charge que
les HMI, les sources nxwright dérivées, les reçus de synchronisation,
les trois TFT et le manifeste Nextion. Il sait ajouter **explicitement**
les TFT validés même si `binary/` est exclu par `.gitignore` ;
aucun autre firmware n'est ajouté par cette exception. Aucun push forcé.
Un échec de publication est signalé distinctement d'un échec de compilation
et peut être retenté sans perdre les artefacts locaux.

Les jobs GitHub Actions ne poussent pas vers le dépôt.
La validation logicielle ne dispense pas de tester les écrans physiques.

Voir [HMI_REFERENCE.md](../HMI_REFERENCE.md) et
[PROCESSUS_CONCEPTION_VALIDATION.md](../PROCEDURE_FABRICATION_HMI_TFT.md).

## Modules maintenus

| Script | Rôle |
|---|---|
| `hmi_reference.py` | HMI maître, nxwright, validation sans perte, compilation des TFT et orchestration |
| `hmi_reference_preview.py` | Simulation réelle des pages et comparaison |
| `auto_nextion_sync.py` | Reçus et détection HMI/sources dérivées |
| `nextion_git_publish.py` | Vérification des artefacts, commit/push GitHub sécurisé |
| `run_nextion.py` | Point d'entrée PlatformIO Nextion |
| `build_nextion_800x480.py` | Compilation des TFT spécifiques 5 et 7 pouces |
| `refresh_nextion_manifest.py` | Export et contrôle des trois TFT et du manifeste |
