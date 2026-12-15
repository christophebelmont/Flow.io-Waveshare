# Suivi — Résilience du ModuleManager

Dernière mise à jour : 2026-12-14.
État : EN COURS — 0/9 étapes d'implémentation réalisées.
Branche de travail envisagée : feature/module-manager-resilient-boot (créée depuis dev 7d09ea4b).

## Objectif et contexte

Éviter qu'une défaillance isolable d'un module empêche le démarrage de Flow.io, sans compromettre la sécurité des équipements physiques.

Incident de référence : sur flash vierge, Modbus TCP Server exigeait HA alors que HA n'était pas enregistré lorsque MQTT était désactivé. buildInitOrder échouait. Le correctif conditionne cette dépendance et conserve la publication HA lorsqu'elle est activée.

Références dev :
- 0cae0a55dc81e7c0fa3f19f02fda106a33c77c5f : correctif de démarrage.
- b6f44ed6c9fd590fd8bcb31b310da33d50f3ce0e : correctif d'import ConfigStore.

## Décisions validées et contraintes

- Chantier indépendant, sur branche dédiée, fusion dev après validation.
- Mutualiser dans le cœur de Flow.io ; ne pas masquer les erreurs.
- Préserver les performances normales, limiter RAM/PSRAM, préserver OTA et ConfigStore.
- Priorité absolue à la sécurité physique ; aucune économie de tokens au détriment des contrôles.
- Analyse incrémentale par défaut, réutilisation des analyses précédentes, prise en compte des derniers commits ; aucune réanalyse complète sans justification.
- Un audit initial, cartographie automatisée des dépendances si possible, contrat technique unique, tests automatisés et compilation ciblée.
- Maintenir ce document à chaque étape : décisions, fichiers/commits, résultats des tests, blocages et prochaine action.

## Conception proposée — à valider avant implémentation

Trois classes de modules : critiques, essentiels, optionnels. La classification exacte et les états sûrs des équipements restent à valider.
Trois modes : normal, dégradé (fonctions indépendantes et sûres), secours (équipements en état sûr, diagnostic et réparation lorsque possible).
Ne pas ignorer globalement les dépendances manquantes ; distinguer dépendances obligatoires et optionnelles, propager les échecs obligatoires et traiter les cycles. Ne pas promettre la disponibilité réseau/OTA si leurs propres prérequis sont défaillants.

## Prévention à la construction — décision validée

Le C++ reste la source de vérité unique des modules : identifiants, dépendances obligatoires et optionnelles, conditions d'enregistrement, criticité et contrats de tâches lorsque statiquement exprimables. Réutiliser les déclarations existantes, privilégier constexpr si adapté et mutualiser les contrôles dans shared lorsque pertinent.

- Aucun YAML manuel, catalogue parallèle, duplication de déclarations ni fichier généré à maintenir dans Git.
- Le Bootstrap, le ModuleManager et le validateur doivent exploiter les mêmes contrats et conditions d'enregistrement ; éviter toute divergence.
- Un nouveau module doit bénéficier automatiquement des contrôles dès son intégration au mécanisme commun, sans modification manuelle du validateur.
- Utiliser static_assert pour les invariants statiques et un validateur hôte intégré à PlatformIO/CI pour les configurations possibles, y compris MQTT/HA désactivés.
- Détecter les dépendances absentes, cycles, identifiants dupliqués et contrats de tâches incohérents lorsqu'ils sont vérifiables avant exécution.
- Bloquer la construction/publication des binaires et manifestes OTA si la validation échoue. Générer la cartographie automatiquement si nécessaire.
- Aucun surcoût mémoire inutile sur l'ESP32 ; conserver les protections runtime pour les erreurs liées à la configuration réelle, aux ressources et au matériel.

Le mécanisme technique exact sera choisi après audit. La compilation seule ne peut garantir toutes les configurations runtime. L'étape 0 commence par l'audit ciblé nécessaire à la conception du contrat ; sa mise en œuvre peut être coordonnée avec les étapes 1 et 3.

## Portabilité et budget mémoire — contraintes validées

- Support Linux, Windows, macOS Intel et Apple Silicon, ainsi que GitHub Actions et les environnements Codex (local et cloud).
- Même commande de validation et mêmes contrats C++ en local, GitHub Actions et Codex ; réutiliser la toolchain PlatformIO épinglée du projet, sans dépendance à un environnement interactif ni privilèges administrateur. Vérifier la compatibilité effective en CI et dans Codex avant validation du chantier ; signaler explicitement les restrictions réseau ou dépendances indisponibles, sans contourner les contrôles.
- Aucun compilateur hôte à installer manuellement, exécutable précompilé à versionner, chemin système codé en dur ou commande supplémentaire. Validation automatique via pio run ; éviter les téléchargements répétés.
- Privilégier constexpr/static_assert avec la toolchain ESP32 fournie par PlatformIO. Un validateur natif séparé reste une option seulement si sa portabilité et ses prérequis sont maîtrisés. Le choix précédent d'un validateur hôte est donc une proposition, non une obligation.
- Validation exclusivement à la compilation : objectif strict de zéro octet supplémentaire en RAM interne, PSRAM et Flash du firmware.
- Résilience runtime : minimiser la RAM interne, éviter les allocations PSRAM permanentes supplémentaires, réutiliser les tableaux, TaskHealth et logs existants ; masques binaires dimensionnés selon la capacité réelle, constantes en Flash lorsque possible.
- Aucun surcoût CPU ou ralentissement de démarrage significatif en fonctionnement normal. Mesurer avant/après chaque lot : taille firmware, RAM statique, heap interne libre et plus grand bloc, PSRAM, marges de pile et temps de démarrage, dans des conditions comparables. Les budgets runtime chiffrés restent à fixer après mesure de référence.
- Ne pas sacrifier la sécurité pour respecter un objectif mémoire.

## Plan de travail

| Étape | Travail | État |
|---|---|---|
| 0 | Contrat C++ unique et validation statique/précompilation bloquante | En cours — primitive constexpr et tests synthétiques |
| 1 | Audit ModuleManager : graphe, initialisation, démarrage, tâches, points de blocage | En cours — audit ciblé réalisé |
| 2 | Classification des modules et validation utilisateur | À faire |
| 3 | Contrat des dépendances obligatoires/optionnelles, détection des absences et cycles | À faire |
| 4 | Isolation des modules défaillants et propagation aux dépendants obligatoires | À faire |
| 5 | États sûrs des relais, pompes, doseuses, chauffage, électrolyseur ; validation des règles | À faire |
| 6 | Modes dégradé/secours ; maintien réseau, Web, logs, ConfigStore et OTA si sûr et possible | À faire |
| 7 | Diagnostic par module : état, cause, dépendances, conséquences | À faire |
| 8 | Tests automatisés, validation matérielle, CI et documentation | À faire |

Lots : 1 = étapes 0–2 et conception ; 2 = étapes 3–4 ; 3 = étapes 5–6 ; 4 = étapes 7–8.

## Tests

Baseline dev déclarée validée par l'utilisateur le 2026-12-14 :
- [x] Installation sur flash vierge et démarrage
- [x] Démarrage sans MQTT/HA
- [x] Interface Web
- [x] OTA firmware + SPIFFS
- [x] Import ConfigStore (sauvegarde avec 64 cartes)
- [x] Persistance après redémarrage
- [x] Publication Modbus TCP vers HA

Ces résultats concernent les correctifs existants, pas le futur chantier.

Tests à concevoir et exécuter pour le chantier :
- [ ] Validateur de construction : reproduire le défaut historique HA absent, vérifier les configurations valides et le blocage de publication en cas d'incohérence
- [ ] Vérifier que les contrats C++ sont partagés sans catalogue manuel et que les contrôles ne divergent pas du runtime
- [ ] Dépendance obligatoire absente, optionnelle absente, cycle
- [ ] Échec d'initialisation/démarrage/création de tâche et propagation
- [ ] Isolation d'un module optionnel et fonctionnement des modules indépendants
- [ ] Défaillance critique, état sûr des équipements, absence de commande dangereuse
- [ ] Modes normal/dégradé/secours, diagnostic et réparation OTA si disponible
- [ ] Régression des sept tests baseline, mesure RAM/PSRAM et performances
- [ ] Validation matérielle et accord utilisateur avant fusion dev

## Audit initial ciblé — 2026-12-14

Sources inspectées sur dev : src/Core/Module.h, ModuleManager.h/.cpp, src/Profiles/Waveshare/WaveshareProfile.h et WaveshareBootstrap.cpp, ModbusTcpServerModule.h, platformio.ini.

Constats :
- Module.h : moduleId(), dependencyCount(), dependency() sont virtuels ; les contrats actuels ne sont pas directement évaluables statiquement. Le header dépend aussi de FreeRTOS et ESP-IDF.
- ModuleManager.cpp:55–81 : add() détecte les doublons, identifiants invalides et dépassements de capacité, mais les appels registerModules() du Bootstrap ignorent les retours.
- ModuleManager.cpp:88–155 : tri topologique existant, dépendance absente ou cycle bloquant ; ligne 107, identifiant de dépendance invalide ignoré.
- ModuleManager.cpp:158–209 : initAll() globalement bloquant sur graphe, déclaration de tâches ou échec de démarrage ; callbacks init/onConfigPrepared/onConfigLoaded/onStart de type void.
- ModuleManager.cpp:234–259 : canStart() et dépendances peuvent différer le démarrage ; échec de création de tâche remonte false. Examiner les démarrages partiels et délais lors de l'audit complet.
- ModuleManager.cpp:273–313 : contrôles de tâches existants (nom, entry, pile, marge, capacité, ID unique), tâches désactivées HA également déclarées.
- WaveshareBootstrap.cpp:70–73,156–202 : MQTT NVS false par défaut, HA conditionnel, Modbus TCP enregistré indépendamment ; conditions de compilation FLOW_ENABLE_BOOT_LOG_CAPTURE et FLOW_ENABLE_TFT_S3. MQTT module lui-même toujours enregistré dans cette fonction.
- WaveshareProfile.h:48–85 : instances regroupées ; point d'intégration possible.
- platformio.ini:49–54 : scripts pre: existants pour le firmware ; environnements Nextion et RemoteDisplay distincts.

Proposition à valider : contrat C++ léger indépendant des headers matériels, identifiants et dépendances statiques au plus près des modules, conditions de présence centralisées dans le mécanisme de registration réellement utilisé ; validateur hôte et firmware partagent le graphe/algorithme, sans extraction fragile par regex ni catalogue manuel. Tester les deux états MQTT/HA et les variantes des flags TFT/boot log supportées (jusqu'à huit combinaisons booléennes avant filtrage des variantes non supportées). Vérifier que les modules optionnels présents sont ordonnés avant leurs consommateurs ; distinguer présence, disponibilité et criticité. Intégrer le contrôle au build firmware et aux chemins de publication OTA, sans l'imposer aux builds Nextion seuls.

Limites : audit ciblé des points d'entrée, pas de cartographie exhaustive des dépendances de chaque module, pas de vérification des workflows de publication (lecture de l'arbre Git non aboutie), pas de compilation ni test. Classification et contrat final non validés. Étape 1 entamée, aucune étape terminée. Prochaine action : cartographie des déclarations et des dépendances de services réelles, vérification des variantes et des chemins CI, puis validation du contrat et de la classification avant code.

## Lot initial — primitive de validation

Branche dédiée créée depuis dev 7d09ea4b. Arbre Git récupéré ; workflows et headers identifiés, cartographie exhaustive encore à faire (limite du nombre d'appels du connecteur).
- 1396a25e : shared/core/ModuleGraphValidation.h, validation constexpr indépendante du matériel : ID invalide, doublon, dépendance obligatoire absente, cycle, dépendance optionnelle présente ordonnée.
- fe962c60 : src/Core/ModuleGraphValidationChecks.cpp, six cas synthétiques via static_assert, sans exécutable hôte requis pour le build firmware.
- Test local Linux g++ C++14 -Wall -Wextra -Werror -pedantic : six assertions réussies ; objet de test text/data/bss = 0/0/0. Ce résultat ne mesure pas le firmware ESP32. Build PlatformIO ESP32-S3 Linux validé ensuite par l'utilisateur (voir ci-dessous). Windows/macOS/Codex et CI restent à vérifier.
- Le graphe réel des modules n'est pas encore connecté au validateur : ne pas considérer le défaut historique comme couvert en production. Pas de changement du Bootstrap ni du ModuleManager. Prochaine action : cartographier les déclarations et conditions, définir le contrat unique et le brancher au graphe réel sans duplication, puis vérifier les chemins de publication. Les six cas synthétiques ne constituent pas un catalogue de modules.

## Validation PlatformIO Linux — 2026-12-14

Log utilisateur : Flowio-waveshare-esp32-s3 SUCCESS en 472,35 s, firmware et SPIFFS 2026.12.12, package OTA pair vérifié. size ModuleGraphValidationChecks.cpp.o : text=0, data=0, bss=0. Les six assertions synthétiques compilent donc avec la toolchain ESP32. Aucun flash matériel effectué dans ce test.
Référence de compilation (pas une mesure du heap runtime ni une comparaison A/B) : RAM PlatformIO 127980/327680, Flash 3191202/6488064, DIRAM 198906/341760, IRAM 16384/16384, image 3280870 octets. PSRAM runtime non mesurée.
Attention : le log montre que l'export SPIFFS et une mise à jour du manifeste précèdent le linkage. Le futur contrôle bloquant de publication doit donc aussi couvrir ce chemin, pas seulement le linkage du firmware. Aucun commit des binaires demandé.
Étape 0 toujours en cours : intégrer le graphe réel et tester les échecs de construction/publication, puis vérifier les autres environnements.

## Journal et reprise

2026-12-14 : conception initiale et plan acceptés pour un chantier ultérieur ; aucun code du chantier implémenté. Pause jusqu'au renouvellement des crédits.
2026-12-14 : validation du principe de prévention à la construction et de la source de vérité C++ unique, sans YAML manuel ; ajout de l'étape 0. Aucun code implémenté.
Prochaine action : sur demande explicite de reprise, vérifier les derniers commits dev, créer la branche dédiée et effectuer l'audit initial ciblé. Présenter la cartographie et la classification pour validation avant implémentation.
Aucun travail automatique ou workflow lancé par ce document.

## Validation du graphe réel — 2026-12-14

Compilation utilisateur Linux SUCCESS après migration des 31 contrats et mutualisation de la liste de registration (a7a17d5a). Les assertions HA activé/désactivé passent pour les options de compilation courantes. RAM 127980 (+0), Flash 3191210 (+8), DIRAM 198906 (+0), IRAM 16384 (+0), image 3280878 (+8). Origine des 8 octets non isolée; heap et PSRAM runtime non mesurés. Package OTA 2026.12.12 généré et vérifié localement, pas de publication demandée. Aucun test matériel. Restent les tests négatifs, variantes TFT/BootLogCapture, protection des exports SPIFFS/OTA et validation CI/multiplateforme. Étape 0 toujours en cours.

### Tests négatifs sur PC — 2026-12-14

Test utilisateur Linux `python3 scripts/tests/test_module_graph_negative.py -v` : OK, 0.204 s, six sous-cas (graphe valide accepté, dépendance absente, cycle, doublon, ID invalide et reproduction synthétique Modbus/HA rejetés). Commit testé e592feb8. Reste à vérifier le rejet sur le Bootstrap réel avec la toolchain ESP32, les variantes TFT/BootLogCapture et la protection des exports. Windows/macOS/CI/Codex non encore validés.

### Test négatif du profil réel ESP32 — 2026-12-14

Validation utilisateur Linux avec FLOW_TEST_MODULE_GRAPH_MISSING_HA=1 (8b119472) : FAILED attendu après 314.49 s. Diagnostic ProfileGraphCheck<true, ModuleGraph::Error::MissingRequired, 27, 20> : ModbusTcpServer=27, Ha=20. Échec de compilation WaveshareBootstrap.cpp.o confirmé. Aucun nouveau firmware lié dans le log fourni; absence de modification des exports SPIFFS/OTA non vérifiée. Restent compilation normale après retrait du flag, variantes et protection des exports.

### Contrôle des exports après échec

Après le test négatif ESP32, `git status --short -- binary/ NextionRemoteDisplay/binary/` ne retourne aucune entrée. Aucun changement détecté par Git dans ces répertoires. Ce contrôle ne démontre pas l'absence de réécriture à contenu identique ou de fichiers ignorés, ni la protection générale de tous les chemins d'export. Audit des exports et variantes toujours requis.

### Régression exports OTA — 2026-12-14

Après fcb8d57f, test utilisateur Linux `python3 scripts/tests/test_export_binaries.py -v` : 11 tests OK en 0.047 s. Enregistrement de l'action buildprog, cohérence des packages et manifestes, tailles SPIFFS et compatibilité Nextion validés par tests unitaires. Restent validation SCons/PlatformIO réelle (build normal, incrémental, buildfs, échec volontaire), variantes et CI multiplateforme.

### Validation PlatformIO normale — 2026-12-14

Compilation utilisateur Linux SUCCESS 409.15 s. Action `_export_program_bin` sur buildprog après firmware.bin et factory.bin, export SPIFFS et firmware, package OTA 2026.12.12 vérifié, TFT existants vérifiés, manifest.json actualisé. RAM 127980, Flash 3191210, DIRAM 198906, IRAM 16384, image 3280878 octets : aucun écart depuis le précédent build du graphe réel. Restent build incrémental, buildfs, échec volontaire et vérification Git.

### Validation incrémentale — 2026-12-14

Sans git pull, build Linux SUCCESS 119.22 s contre 409.15 s (-70.9 %). FirmwareVersion.cpp recompilé, édition des liens et firmware.bin régénérés, action buildprog exécutée, package OTA complet vérifié, manifest.json actualisé. Mémoire identique. Le cas entièrement en cache reste non démontré. Restent buildfs indépendant et échec volontaire avec contrôle des empreintes OTA avant/après.

### Validation SPIFFS indépendant — 2026-12-14

Linux `pio run -e Flowio-waveshare-esp32-s3 -t buildfs` SUCCESS 27.36 s. Action `_export_spiffs_bin` exécutée, package et manifestes de release générés, manifest.json inchangé, aucune compilation firmware observée. Le mainteneur confirme que la recompilation systématique de FirmwareVersion.cpp et l'actualisation du manifeste lors du build firmware sont volontaires et doivent être conservées. Build incrémental validé selon ce contrat. Restent échec volontaire avec empreintes avant/après, variantes et CI multiplateforme.

### Protection OTA sur échec réel — 2026-12-14

Linux, injection FLOW_TEST_MODULE_GRAPH_MISSING_HA=1 : FAILED attendu en 284.87 s, ProfileGraphCheck<true, ModuleGraph::Error::MissingRequired, 27, 20>. Comparaison des inventaires SHA-256 de tous les fichiers sous binary/ et NextionRemoteDisplay/binary/ avant/après : diff vide. Protection du contenu OTA validée pour ce scénario. Ne prouve pas l'absence de réécritures identiques. Builds normal, incrémental et buildfs indépendant validés. Restent variantes TFT/BootLogCapture, CI multiplateforme, retrait injection temporaire et validation finale.


### 2026-12-14 — TFT local et BootLogCapture
- Décision : BootLogCapture permanent, sans option ConfigStore ; suppression finale des flags après validation matérielle.
- TFT : configuration et MQTT conservés, caches de rendu PSRAM alloués à la demande et libérés à la désactivation ; attente inactive 500 ms ; signal de rendu atomique. Pile conservée.
- Compilation utilisateur SUCCESS 347,55 s après 5f49c8aa : RAM 127988 (+8), Flash 3191422 (+212), DIRAM 198914 (+8), IRAM 16384 (inchangée), image 3281090 (+212). Package OTA apparié et manifests validés.
- Restent : essais matériels TFT ON/OFF/ON, démarrage TFT OFF, capture boot, mesure PSRAM, nettoyage des flags, validation finale. Pas de fusion dev.


### Validation matérielle utilisateur — TFT et BootLogCapture
- 8/8 OK : démarrage TFT actif, consultation BootLogCapture, désactivation ConfigStore, réactivation sans reboot, trois pages TFT, reboot TFT OFF, réactivation après reboot, Nextion externe.
- PSRAM dynamique : gain non mesuré.
- Prochain lot : suppression définitive des flags FLOW_ENABLE_BOOT_LOG_CAPTURE et FLOW_ENABLE_TFT_S3, puis compilation et validation ; interface hmi/tft : TFT local actif en première position, autres paramètres grisés et non modifiables si OFF, valeurs conservées, réactivation immédiate des champs avant application.


### Compilation après suppression des flags TFT et BootLogCapture
- Build Waveshare SUCCESS 353 s ; RAM 127988, Flash 3191426, DIRAM 198914, IRAM 16384, image 3281094 octets. Écart depuis le lot précédent : RAM 0, Flash +4 octets.
- Package OTA firmware/SPIFFS 2026.12.12 et manifests vérifiés ; six TFT existants vérifiés.
- Les sept références résiduelles signalées par git grep ont été corrigées, notamment réservation des GPIO TFT et génération cfgdocs. Résultat du grep final non communiqué.
- Heap libre observé entre 4,56 et 5,01 Mo même avec TFT actif ; gain dynamique non quantifié, aucune régression mémoire attribuée au TFT démontrée.
- Reste validation matérielle et formulaire Web après installation firmware + SPIFFS.


### TODO — restauration ConfigStore (avant fusion dev)
- MQTT : sauvegarde avec secret masqué `__REDACTED__` signalée ; vérifier que l'import ne remplace jamais un secret existant par ce marqueur. Sur installation vierge, signaler les secrets à renseigner. Connexion rétablie après saisie manuelle du mot de passe, persistance confirmée après reboot.
- HA : paramètres différents de la sauvegarde après import ; vérifier le scénario MQTT désactivé au boot, module HA absent et variables non enregistrées. Dissocier enregistrement de configuration et activation opérationnelle.
- Auditer les autres modules conditionnels et les champs secrets ; signaler explicitement les paramètres ignorés lors de l'import, sans faux succès.
- Tester restauration sur installation vierge et existante, puis reboot. Ne pas journaliser les secrets.


### Validation matérielle finale TFT / BootLogCapture — 2026-12-14
- Correctif Web `6b37a876` : branche ConfigStore réelle `tft/s3`, lecture booléenne mutualisée.
- 8/8 tests confirmés par l'utilisateur : démarrage, consultation BootLogCapture, activation TFT en première position, grisement OFF, réactivation immédiate ON, persistance après reboot, trois pages TFT, Nextion externe.
- Lot matériel validé. Les anomalies de restauration ConfigStore MQTT/HA restent ouvertes avant fusion dev.


### Restauration ConfigStore — validation HA
- Correctifs HA `b44a478`, `1688987`, `e372779` : enregistrement des six paramètres indépendamment de l'activation opérationnelle.
- Restauration des valeurs HA confirmée sur matériel par l'utilisateur.
- Import Web `e0e0fb49` : affichage des secrets omis et du nombre de modules ignorés ; validation spécifique du message et de la préservation des secrets encore à confirmer.
- Audit des autres modules conditionnels et détection serveur des paramètres ignorés restent ouverts.

### Restauration ConfigStore — décisions et audit incrémental (2026-12-14)

- Message après import et conservation des mots de passe existants : tests matériels confirmés OK par l'utilisateur.
- Contrat définitif : ignorer silencieusement les paramètres inconnus ou non conformes, conserver leurs valeurs existantes et poursuivre l'import des valeurs valides ; aucun message d'erreur, avertissement ou compteur pour ces paramètres. Remplace les demandes antérieures de signalement. Conformité du serveur encore à vérifier.
- Audit statique : WaveshareModuleList.inc contient 31 modules, 30 enregistrés systématiquement et HA seul conditionnel. HA dispose désormais d'un enregistrement de configuration indépendant de son activation.
- Enregistrement des paramètres inspecté sans anomalie analogue à HA : MqttConfigModule, Wifi, Ethernet, ModbusTcpServer, HMI/Nextion, AiInsight, IO (SHT40, BMP280, BME680/BME688, INA226, extensions GPIO, entrées/sorties), PoolHistory et HMIBuzzer. TFT local déjà validé sur matériel. Ces constats statiques ne constituent pas des tests d'import matériels.
- Restent à examiner : chemins d'enregistrement PoolDevice et PoolLogic, validateurs ConfigStore (rejet global éventuel), autres champs secrets et appel effectif de MqttConfigModule. Aucune modification du code ni compilation lors de cet audit.
- Maintenir ce fichier au fil des étapes, sans attendre la clôture de l'audit.

### Audit complémentaire des modules conditionnels — 2026-12-14

- PoolDeviceLifecycle.cpp : enregistrement des paramètres par équipement (driver JSON, vitesse, activation, dépendances, débit, réservoir, durée maximale), sans condition liée au type opérationnel dans les déclarations examinées ; allocation de stockage préalable requise.
- PoolLogicLifecycle.cpp:393–472 : enregistrement des modes, régulations, capteurs, sécurité, robot, remplissage, oxygène actif et équipements indépendamment du mode actif.
- MQTTLifecycle.cpp:428–441 : enregistrement réel des huit paramètres MQTT sans condition d'activation.
- app.js:18593–18597,18944–18947 : détection des secrets incluant api_key et traitement des marqueurs de masquage dans le chemin de sauvegarde/restauration Web ; clé OpenAI enregistrée dans AiInsightModule.h. Pas de test matériel spécifique de cette clé.
- Conclusion de l'audit ciblé : aucune autre anomalie analogue à HA identifiée dans les chemins examinés. Audit statique terminé pour le périmètre défini ; pas de test exhaustif de toutes les combinaisons ni de compilation.
- Anomalies transversales distinctes : ConfigStore.cpp:637–701 journalise les modules/clefs inconnus et rejette le patch entier sur validateText ou validateCandidate ; 703–845 accepte des conversions permissives (texte non numérique vers zéro, booléen inconnu vers false, saturation/troncature, conversions signées). app.js:18920–19010 affiche encore le compteur de modules ignorés et interrompt l'import si un patch échoue. Contrat utilisateur non encore satisfait.
- Prochaine action proposée, à valider : distinguer restauration tolérante et modification interactive stricte (applyJson partagé avec les commandes ordinaires). Valider types, plages et chaînes sans conversion destructive ; ignorer silencieusement les champs non conformes ; préserver impérativement les validateurs de cohérence et de sécurité physique, traiter les groupes interdépendants ensemble ; supprimer le compteur de modules ignorés de l'import Web, conserver le message sur les secrets omis et les erreurs réelles de fichier/persistance. Tester les patches mixtes et les contraintes croisées avant publication.
- Aucun changement de code, aucune compilation ni validation matérielle supplémentaire. Pas de fusion dev.

### Décision utilisateur — maintien de l'import existant et sûreté du redémarrage

- Annulation du chantier de modification du comportement d'import : conserver intégralement import/export, conversions, messages et validateurs actuels. Cette décision remplace les propositions précédentes de restauration tolérante.
- Audit ciblé du démarrage : WaveshareBootstrap.cpp:167–218 valide statiquement les graphes HA activé/désactivé et utilise le même booléen MQTT NVS pour l'enregistrement HA et la dépendance Modbus TCP. ModuleManager.cpp:158–208 construit l'ordre avant chargement NVS, puis prépare les modules et tâches. Aucun défaut de graphe lié à l'import identifié.
- ConfigStore.cpp:316–360 recharge les valeurs persistées sans validation globale au boot ; les validateurs actuels s'appliquent aux patches avant mutation, mais ne garantissent pas toutes les valeurs ni l'atomicité NVS. Le risque général de blocage ne peut pas être exclu statiquement.
- Wifi/Ethernet : désactivation ou absence de réseau traitée sans arrêt explicite du boot dans les callbacks examinés ; désactiver les deux peut rendre le Web inaccessible sans signifier un blocage du firmware. PoolDevice : driver invalide ignoré lors de la préparation. MQTT : désactivation traitée dans la boucle.
- Validation restante recommandée : redémarrage après restauration avec MQTT OFF/ON, transport Nextion local/remote/none, configuration réseau accessible, équipements/capteurs désactivés/activés et configuration maximale représentative ; contrôler console série, absence de boucle de reset, Web/OTA. Réutiliser les tests matériels déjà validés, ne pas les répéter inutilement. Aucun test matériel supplémentaire exécuté ici.
- Aucun changement fonctionnel ni compilation. Poursuivre le chantier de résilience du boot indépendamment de l'import.

### Réduction définitive du périmètre — décision utilisateur

- Limiter le chantier aux incohérences détectables à la compilation : contrats C++ mutualisés, graphe de dépendances, identifiants, cycles, dépendances absentes et combinaisons conditionnelles. Conserver les protections et corrections déjà réalisées.
- Abandonner les nouvelles fonctionnalités de résilience runtime : classification critique/essentiel/optionnel, isolation dynamique, mode dégradé/secours, nouveaux diagnostics runtime et simulations de pannes associées. Ne pas modifier les protections physiques existantes.
- Conserver intégralement import/export ConfigStore.
- Restant : vérifier la couverture des contrôles statiques existants, finaliser les tests négatifs et la validation de compilation multiplateforme, vérifier les builds normaux, puis soumettre la branche à validation avant fusion dev. Réutiliser les résultats déjà acquis ; aucun nouveau test matériel systématique.
- Aucun changement fonctionnel ni compilation dans cette étape de cadrage.

### Complément compile-time

- 1294da28 : static_assert sur la capacité maximale ModuleManager pour la liste Waveshare (borne conservatrice incluant HA).
- 784299b4 : quatre cas supplémentaires dans le test compilateur hôte : autodépendance, dépendance ID zéro, ID hors limite, dépendance facultative absente.
- Aucun changement runtime. Tests et compilation firmware non exécutés dans cette session ; restent à valider avant fusion. Prochaine étape : exécuter les tests et builds multiplateformes.

### Validation utilisateur Linux et Windows — fda30928

- Linux : test_module_graph_negative.py -v OK, 10 sous-cas, 0,178 s. Compilation ESP32-S3 SUCCESS 235,66 s ; RAM 127988/327680, flash 3191466/6488064. Firmware 2026.12.12, SPIFFS, package OTA et manifestes générés avec succès.
- Windows : test hôte ignoré faute de compilateur C++ hôte (comportement attendu, aucune installation supplémentaire requise). Compilation PlatformIO encore attendue.
- macOS non testé. Aucun binaire publié par cette mise à jour documentaire. Aucun test matériel supplémentaire demandé.

### Validation Windows complémentaire

- Compilation utilisateur Windows ESP32-S3 SUCCESS 457,60 s (7 min 37 s), manifeste binary/manifest.json actualisé. Assertions statiques firmware acceptées sans compilateur hôte supplémentaire. Les dix cas du test hôte restent non exécutés sous Windows.
- Linux et Windows : compilation normale validée. macOS Intel/Apple Silicon et CI restent non validés ; aucun nouveau test matériel nécessaire pour le périmètre compile-time. Aucun binaire publié par cette mise à jour documentaire.

### Validation macOS — décision utilisateur

La validation macOS est confiée à Christophe. Elle reste en attente de son retour ; ne pas créer de workflow spécifique macOS pour ce test. Linux et Windows restent validés. Aucun changement fonctionnel.

### Validation GitHub Actions

Generated build output guard : succès sur les dix derniers runs examinés. Workflow existant flowio-hmi-rssi-build.yml adapté (9fd4b40, d1cc88e) : déclenchement branche de travail et sources graphe, test hôte, vérification manifeste main sans version codée en dur. Aucun nouveau workflow ni publication Git. Résultat compilation CI et test négatif ESP32 CI encore en attente ; aucun succès CI firmware revendiqué.

### Résultat CI

Run 49361566107 (d1cc88e) SUCCESS : test graphe, RSSI, PSRAM/OTA, compilation ESP32-S3, vérification manifeste et artefact tous réussis. Generated build output guard SUCCESS sur 86ebecad. Injection négative ESP32 déjà validée sous Linux local, non exécutée en CI. macOS confié à Christophe. Aucun changement fonctionnel.

### Décision après fusion

Sur demande utilisateur, restauration du comportement historique de scripts/export_binaries.py et de ses tests (base 7d09ea4b). La réconciliation TFT/manifeste à la construction SCons et les hooks historiques sont rétablis. La garantie de non-modification des exports en cas d'échec de compilation n'est plus revendiquée. Les assertions statiques du graphe restent inchangées. Validation CI après restauration en attente.
