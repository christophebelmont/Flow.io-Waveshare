# Ressources web Waveshare (chargement modulaire)

## Objectif
Réduire le pic mémoire/IO au chargement de l'interface locale Waveshare sur ESP32-S3 en évitant les chargements massifs au démarrage.

## Découpage appliqué
- `data/webinterface/index.html`
  - bootstrap minimal.
- `data/webinterface/app-core.js`
  - bootstrap runtime
  - fetch avec retry `503 Busy` (prise en compte de `Retry-After`)
  - chargement idempotent JS/CSS (`loadScriptOnce`, `loadCssOnce`)
- `data/webinterface/app-core.css`
  - styles globaux (shell + dashboard + system + config + calibration).

Le runtime charge un unique CSS global au boot.

## cfgdocs segmenté
Les docs de configuration sont segmentées dans `data/wc/` avec des noms courts compatibles SPIFFS:
- `i.j` (index)
- `mXXXXXXXX.j` (module)

Génération:
- `scripts/generate_cfgdoc_chunks.py`

API backend:
- `GET /api/cfgdoc/index`
- `GET /api/cfgdoc/module?name=<module>`

Fallback:
- si les chunks ne sont pas disponibles, le frontend retombe sur `cfgdocs.fr.json` / `cfgmods.fr.json`.

## Sans accès à Internet

Aucune page ne charge de ressource hors de l'ESP32 (contrôlé par
`scripts/tests/test_web_offline_assets.py`).

- Police d'icônes : `data/webinterface/msr.woff2`, extrait de Material Symbols
  Rounded (Google, licence Apache 2.0) limité aux icônes utilisées par l'interface
  et par le firmware (environ 55 Ko au lieu de plusieurs Mo). `app-core.js`
  l'enregistre avec la version des fichiers, le navigateur la garde donc en cache.
- Après l'ajout d'une icône, le test liste les noms manquants ; régénérer avec
  `scripts/build_web_icon_font.py` (mode d'emploi en tête du script).

## Premier chargement

- `app-core.js` lit `/api/web/meta`, puis demande ensemble la feuille de style,
  la structure (`sh.html`) et `app.js` ; `app.js` réutilise cette réponse meta
  au lieu de la redemander.
- Les fichiers versionnés (`?v=`) sont gardés par le navigateur, `sh.html` compris.
- La version des fichiers est calculée à la compilation
  (`webinterface/version.txt`), l'ESP32 n'a plus à relire tous les fichiers.
- Le tableau de bord lit ses modules PoolLogic en une requête,
  `GET /api/flowcfg/bundle?names=a,b,…` (16 modules, 48 Ko au plus), en même
  temps que leur documentation ; en cas d'échec il revient à
  `GET /api/flowcfg/module` module par module.
- Dans l'image SPIFFS, les `.js` perdent leur indentation et leurs lignes de
  commentaire (`scripts/web_minify.py`, environ 12 % de moins compressé) ; le
  contenu des gabarits `` `…` `` est conservé tel quel.

## Compression
Le pipeline compresse désormais aussi:
- `app-core.js(.gz)`
- `app-core.css(.gz)`
- `pages/*.css(.gz)`
- `wc/*.j(.gz)`
- `modbus.js(.gz)`

Scripts:
- `scripts/gzip_web_assets.sh`
- `scripts/prepare_spiffs_data.py`

## Régénération
1. `scripts/generate_cfgdoc_chunks.py`
2. `scripts/gzip_web_assets.sh`
3. build/upload SPIFFS habituel

## Limitation des lectures JSON

Dans `app.js`, les lectures GET utilisant `fetchJsonResponse` (directement ou via `fetchOkJson`) partagent une file FIFO limitée à deux requêtes actives par page navigateur. Le créneau reste occupé jusqu’à consommation du corps JSON, y compris durant les réessais du transport. Les erreurs libèrent le créneau. Les 16 lectures de noms de sorties PoolLogic utilisent cette même file ; cache et rechargement forcé sont conservés. Les requêtes d’écriture ne passent pas par cette file. Cette limite ne couvre pas les assets chargés par le navigateur ni les autres onglets ; elle ne remplace pas la régulation côté serveur.
