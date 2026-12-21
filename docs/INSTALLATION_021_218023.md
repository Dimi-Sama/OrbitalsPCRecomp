# Installation Windows et préparation des shaders en 0.2.1

## Ce que les journaux permettent de mesurer

| Rapport | Configuration | Mesure |
| --- | --- | --- |
| 221359 | i7-14700F, RX 9070 XT, 32 Go | Installation en 51 min 48 avec 16 tâches Clang. Préparation des shaders en 24 min 49 avec 23 417 succès et 10 échecs. Somme des deux étapes en 1 h 16 min 37 hors intervalles. |
| 218023 | Ryzen 5 7600X, RTX 4070 SUPER, 31 Go | En 0.2.0, démarrage à 12 h 36 min 11 avec 12 tâches, sans fin journalisée. Redémarrage du lanceur à 12 h 57 min 59. Nouvelle compilation avec 5 tâches à 12 h 58 min 01. Mise à jour terminée à 13 h 20 min 10 en 1 330,253 s selon code_update. |

Sur le Ryzen, les 43 min 59 écoulées incluent l'intervalle de relance. La cause de l'interruption et du changement de parallélisme reste inconnue. Les 25 min 22 d'installation précédentes appartiennent à la 0.1.7.5. Le journal ne contient aucun événement shader_preparation. Une traduction en jeu reste possible. Il faudrait une trace du runtime pour la quantifier.

Dans launcher/core.py et launcher/recomplauncher.py, les nouveaux événements indiquent la demande de préparation, la réutilisation, les étapes de l'installation et le nombre d'objets réutilisés. Les temps des jalons sont cumulatifs dans chaque opération. Prendre les différences entre jalons successifs.

## Mesures locales

Windows, i7-14650HX, 32 Go. Référence locale 0fb93d8, déjà en développement pour la 0.2.1. Archives déjà décodées, cache de destination vide à chaque essai. Les durées excluent l'extraction NUP, le décodage, la compilation CPU et le lancement du jeu.

Sur 1 536 paires ctl/code prises à intervalle de 15 dans la liste triée, avec quatre workers, temps en secondes depuis le départ.

| Essai | Traduction terminée | Cache publié | Contrôle terminé |
| --- | ---: | ---: | ---: |
| Référence A1 | 42,300 | 46,201 | 52,683 |
| Optimisations intermédiaires | 37,083 | 37,928 | 42,951 |
| Version finale B | 37,092 | 40,164 | 41,421 |
| Référence A2 | 39,601 | 45,141 | 49,627 |

B prend 19 % de temps en moins que la moyenne des deux références. Un seul passage final sur l'échantillon limite la précision. Aucune extrapolation aux deux PC signalés.

Sur 23 427 shaders avec huit workers, traduction en 374,792 s, publication en 57,775 s et contrôle en 24,246 s. Total de 456,813 s. Tous validés. Comparaison binaire avec le cache complet de référence 0.2.1 incluant les deux correctifs antérieurs, chaîne a86c88c82ea89686. Les 46 855 fichiers vk et 52 382 fichiers xlate correspondent tous, sans ajout ni retrait.

## Changements et limites

- tools/nxshader/nxs_spv.py accélère Module.reindex et la recherche des utilisations. Le profil de référence sur 384 shaders comptait 25,6 millions d'appels à result_id.
- tools/nxshader/nxshader.py réutilise le module réindexé pour la réflexion dans Builder.finish. spirv_val valide les octets en mémoire avec la bibliothèque partagée et garde la voie fichier pour le validateur externe.
- tools/nxshader/nxs_prepare.py mutualise la lecture des métadonnées par lots de 32, avec quatre lecteurs au plus et 1 024 entrées en vol au maximum. Sur stockage lent, vérifier la contention.
- switchrecomp.py propose SWR_PIPELINE_COMPILE=1 pour tester la compilation anticipée avec Zig/Clang sans options personnalisées. Désactivée par défaut. overlap_jobs réserve théoriquement 5 Gio et compte 1,5 Gio par tâche, avec six tâches au maximum. Aucun lancement anticipé si la mémoire disponible est inconnue, insuffisante ou si moins de quatre tâches sont demandées. Ce budget ne garantit pas un plafond de consommation.
- Sur 12 unités C échantillonnées parmi 1 028, deux tâches anticipées pour quatre demandées et 10 986 Mio disponibles. compile_all a réutilisé les douze objets. Les fichiers COFF bruts diffèrent. Comparaison des sections hors .debug$S et .debug$T, de leurs relocalisations et des symboles hors enregistrements auxiliaires de ces deux sections réussie. Les options de compilation et les clés de cache restent inchangées.

Tests locaux du lanceur et des shaders réunis, 362 réussis et 2 ignorés. Avant d'activer la compilation anticipée, comparer les pics de mémoire et les temps à froid sur installation complète, avec et sans anticipation, y compris sur machine à mémoire limitée. Vérifier les temps d'image en jeu sur Steam Deck. Aucun gain de FPS mesuré ici.
