# Configurer le token UDP du Remote Display

Le Remote Display ESP32 possède une interface Web légère, disponible sur son
adresse IP après connexion Wi-Fi, et dans son portail de configuration AP.
Aucun serveur Web supplémentaire n'est créé.

## Configuration depuis l'interface

1. Ouvrir `http://<IP-du-RemoteDisplay>/` sur le réseau local.
2. Descendre jusqu'à **Appairage Flow.io / Nextion UDP**.
3. Le message indique uniquement si un token est **configuré** : sa valeur
   n'est jamais renvoyée par cette API et ne préremplit pas le champ.
4. Saisir un nouveau token de **1 à 32 caractères ASCII imprimables** et
   cliquer sur **Enregistrer le token**. Le Remote Display le stocke dans la
   clé NVS de `fcd/udp/token` et programme son redémarrage après la réponse
   HTTP ; son prochain `Hello` UDP emploie la nouvelle valeur.
5. Pour revenir au token vide, cliquer sur **Effacer le token** puis confirmer.
   Laisser le token vide dans **les deux appareils** pour un appairage ouvert.

Sur **Flow.io ESP32-S3**, le champ correspondant se trouve dans le
ConfigStore : `hmi/nextion/token` (transport `remote` sélectionné au boot). Si Flow.io exige un token, saisir
**exactement le même** sur Remote Display (casse et espaces compris), sinon
l'appairage UDP sera refusé. Un redémarrage du Remote Display renégocie
l'appairage ; Flow.io reste en écoute des annonces tardives sans scanner le
réseau.

## Interfaces et sécurité

- `GET /api/fcd/udp/token` → `{"ok":true,"configured":true|false}`.
  Le texte du token n'est pas exposé.
- `POST /api/fcd/udp/token` → formulaire URL-encodé `token=<valeur>`
  ou `clear=1`. Requiert le header `X-Flowio-Token-Update: 1`.
- Le champ est masqué par défaut ; « Afficher pendant la saisie » montre
  **uniquement ce qui est en cours de saisie**, jamais le token enregistré.
- Le serveur léger ne dispose pas d'authentification HTTP. Le header dédié
  empêche une soumission intersite par formulaire classique mais **n'est pas
  une authentification**. Réserver cette interface à un réseau local de
  confiance, et ne jamais l'exposer sur Internet.
- Le token est comparé via son CRC32 dans les trames UDP : il aide à
  l'appairage mais ne doit pas être considéré comme un chiffrement ou une
  authentification cryptographique.

Le portail intégré utilisé uniquement pour les mises à jour OTA n'affiche
pas la configuration du token et ne récupère pas ses données.

## Tests

`python NextionRemoteDisplay/scripts/tests/test_udp_token_portal.py`

`pio run -e NextionRemoteDisplay`

Les trois fichiers `light.html`, `light.css` et `light.js` sont empaquetés
par le générateur existant `NextionRemoteDisplay/scripts/generate_portal_assets.py`
pendant la compilation pour Linux, Windows et macOS.
