# HMI Nextion : référence technique unique

La [procédure officielle de fabrication HMI/TFT](PROCEDURE_FABRICATION_HMI_TFT.md) constitue la référence opérationnelle unique.

Le HMI maître est le fichier natif canonique de la version courante dans `nextion/releases/`. Toute mise à jour validée est committée directement à cet emplacement.

Le fond graphique exact approuvé par le propriétaire est verrouillé par modèle, page, résolution et SHA-256. Les éléments dynamiques restent des composants Nextion. La fabrication ne retouche jamais ce fond. Le HMI fabriqué est contrôlé et simulé à la résolution native ; seul le fichier exact approuvé peut passer aux vérifications TFT et à la publication.

Le HMI canonique 800 × 480 est commun aux écrans 5 et 7 pouces ; leurs TFT sont compilés séparément. Les pages et ressources hors périmètre restent intactes. Le [README Nextion](README.md) détaille les modèles et les répertoires.
