# Ressources Nextion Flow.io

La [procédure officielle de fabrication HMI/TFT](PROCEDURE_FABRICATION_HMI_TFT.md) est l'unique référence opérationnelle : sélection et extraction, validation du fond, conception native, fabrication et validation graphique, contrôles TFT/OTA, publication. L'assistant guide le propriétaire aux étapes qui exigent son intervention.

## Modèles et fichiers

| Écran | Résolution | HMI canonique | TFT spécifique |
|---|---|---|---|
| 3,5″ | 480 × 320 | NX4832K035_011 | NX4832K035_011 |
| 5″ | 800 × 480 | NX8048P050_011 | NX8048P050_011 |
| 7″ | 800 × 480 | Même HMI que le 5″ | NX8048P070_011 |

Le HMI est la source technique éditable ; le TFT est compilé pour le matériel exact. Les identifiants internes 5″ (883d9555) et 7″ (a7ba27da) sont distincts : ne jamais renommer un TFT pour l'autre modèle. La version sélectionnée dans `platformio.ini` est 7.0.0.

- `releases/<version>/` : HMI, TFT, archives natives et preuves de validation ; les releases publiées ne sont pas écrasées.
- Les HMI/TFT de la version courante dans `releases/` sont les seuls maîtres publiés. Sur cette branche, le HMI 800×480 contient `pageHomeOrigin` et `pageHomeAnim` ; une intervention sur Anim ne modifie pas Origin.
- `.pio/nextion-hmi-edit/` : extraction vérifiée, fond verrouillé et copie de conception native.
- `scripts/` : outils de fabrication et contrôles ; voir la [référence des outils](scripts/README.md).
- `binary/` : copies OTA locales, jamais suivies par Git.
- `ota-published-manifest.json` : instantané versionné des artefacts OTA.

Nommage : `FlowIO_Nextion_<MODELE>-<VERSION>.HMI`, `.tft` ; captures natives par page `FlowIO_Nextion_<MODELE>-<VERSION>-<PAGE>.png`. L'archive intégrale NXWright porte le nom exact du HMI sans extension.

## Utilisation

Appliquer les six phases de la [procédure officielle](PROCEDURE_FABRICATION_HMI_TFT.md), sans reconstruire le fond approuvé. Avant tout commit Nextion, exécuter le contrôle obligatoire `python nextion/scripts/test_nextion_pillow_compat.py` ; résoudre les avertissements de dépréciation au lieu de les masquer.

Après publication d'une mise à jour et confirmation du commit distant, exécuter à la racine du projet :

```bash
git pull --ff-only
pio run -e nextion -t manifest
```

La commande manifest recrée les TFT locaux et le manifeste depuis les sources publiées, sans recompilation ni publication automatique. Le TFT et son manifeste doivent être servis ensemble à Flow.io. La validation logicielle ne vaut pas validation physique : contrôler le transfert OTA, le réveil, les animations, les valeurs et les commandes sur l'écran réel.

Pour la mise à jour TFT à 460 800 bauds et les essais physiques des deux firmwares, voir [OTA Nextion](../docs/integration/nextion-ota.md). Pour le câblage et la compatibilité des écrans, voir [Écrans Nextion](../docs/hardware/nextion-displays.md). Pour les modes du contrôleur, voir [Modes PoolLogic](../docs/integration/poollogic-operating-modes.md).
