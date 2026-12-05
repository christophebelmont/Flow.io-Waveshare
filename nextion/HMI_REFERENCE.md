# HMI Nextion : référence technique unique

La [procédure officielle de fabrication HMI/TFT](PROCEDURE_FABRICATION_HMI_TFT.md) constitue la référence opérationnelle unique.

Le HMI maître est sélectionné selon le modèle : release canonique ou candidat OTA explicitement actif. Un candidat actif invalide ou incomplet bloque la fabrication au lieu de revenir silencieusement à une autre version. L'extraction NXWright est vérifiée par SHA-256 et n'est jamais une seconde source de vérité. Le travail s'effectue sur une copie native isolée.

Le fond graphique exact approuvé par le propriétaire est verrouillé par modèle, page, résolution et SHA-256. Les éléments dynamiques restent des composants Nextion. La fabrication ne retouche jamais ce fond. Le HMI fabriqué est contrôlé et simulé à la résolution native ; seul le fichier exact approuvé peut passer aux vérifications TFT et à la publication.

Le HMI canonique 800 × 480 est commun aux écrans 5 et 7 pouces ; leurs TFT sont compilés séparément. Les pages et ressources hors périmètre restent intactes. Le [README Nextion](README.md) détaille les modèles et les répertoires.
