# 0.2.1 – corrections Ampere et essais CPU/GPU pour Steam Deck

## Résultat sur les shaders

Le commit local 75d70ac conserve le traducteur livré. [nxs_front.py](../tools/nxshader/nxs_front.py) appelle le correctif uniquement après un échec correspondant à la version du traducteur, à l'architecture sm86, à la clé, au stade et au diagnostic attendus. La liste est limitée aux dix clés du [diagnostic précédent](DECK_35_ET_MEMOIRE_021.md). L'assembly de secours est isolé du processus persistant. Le [patch et sa reproduction](../tools/nxshader/fixes/README.md) couvrent uniquement l'index d'échantillon de fragment et la comparaison-échange atomique 32 bits. Assemblage reproduit à l'identique depuis les sources avec .NET 10.0.405. Mentions MIT conservées.

Avec les archives déjà décodées de la version 1.0.5 et un cache de traduction vide, huit workers ont produit 23 427 modules sur 23 427, tous validés, zéro échec. La chaîne reste a86c88c82ea89686. Les 46 835 fichiers vk/ de référence et les 52 362 fichiers xlate/ de référence sont tous identiques octet par octet. Les dix clés supplémentaires sont précisément celles attendues. Un second contrôle spirv-val avec la cible Vulkan 1.3 puis spirv-dis confirme sept BuiltIn SampleId et trois OpAtomicCompareExchange, un par nouveau module. Ces clés ne figurent pas dans la liste de pipelines du parcours de référence. Leur rendu ou le résultat de leur calcul en jeu reste à observer.

Le temps de 683,7 secondes inclut une compilation de runtimes et des copies de caches concurrentes, avec les archives déjà décodées. Il ne permet pas de chiffrer le surcoût des dix tentatives. Un essai de reprise sur 32 paires déjà préparées et les dix manquantes a réutilisé les 32 premières sans changer leurs dates ni leur contenu. La deuxième exécution a réutilisé les 42. Le lanceur reconnaît l'ancien bilan partiel 23 417/23 427 et permet une nouvelle préparation si l'outil corrigé est disponible. La marque ampere_retry évite une boucle. La préférence de préparation de l'utilisateur reste respectée.

## Options Vulkan expérimentales

À tester séparément, toutes à zéro par défaut. Ces options agissent pendant le jeu et n'altèrent ni le module CPU recompilé ni la qualité graphique demandée.

| Option | Mécanisme | Risque à vérifier |
|---|---|---|
| NXRT_VK_SET_CAPTURE=1 | fc0b442, [write_set_](../runtime/nvn/vk/vk_replay.c). Lors du calcul de la clé, retenir les indices et les valeurs des textures et des samplers en UBO. Si le jeu de descripteurs manque, parcourir seulement les images retenues et réutiliser ces valeurs. Durée de vie limitée à l'appel. | Une mise à jour concurrente de l'UBO entre les deux parcours pourrait changer la valeur observée. Surveiller les textures, le coût des écritures temporaires et les latences CPU. |
| NXRT_VK_WB_BATCH_READBACK=1 | 5ab0dd8, [wb_close_batch](../runtime/nvn/vk/vk_mem.c). En fin de soumission, regrouper les copies CPU consécutives du même tampon vers des destinations réservées disjointes. Vider le lot avant une comparaison GPU, à 256 régions ou au changement de source. | Contrôler les copies mixtes et la synchronisation sur RADV. Le nombre d'octets reste inchangé. |
| NXRT_VK_WB_DEFER_HOST=1 | 5ab0dd8, vkm_gpu_writebacks. Quand toutes les lectures sont différées ou couvertes, la barrière hôte de vkm_wb_close couvre leur écriture. Une copie immédiate conserve la barrière locale. Les dépendances GPU et les barrières de fin de soumission restent en place. | Vérifier les découpes de soumission, les écritures invitées et les scénarios avec repli faute de place. |

Tests hôte réussis avec MinGW. tests/test_wb_core.c exerce la gestion des réservations. [test_wb_recording.py](../tests/test_wb_recording.py) vérifie avec un pilote simulé l'ordre et les paramètres de 1 000 lots, y compris les groupes de 512 lectures, les comparaisons GPU et les chemins immédiats ou différés.

## Mesure Windows

Même runtime construit avec les trois options et même module 0.2.0. Parcours coopératif scripté, RTX 5070 Laptop, 540p interne, fenêtre 172–198 s, caches chauds. A désigne les options coupées, B les trois options actives. Une copie privée du même cache de pipelines a servi au début de chaque essai. Les shaders du parcours proviennent du cache de référence. Les temps CPU de traduction NVN et les temps GPU se chevauchent.

| Essai | FPS | 1 % low | p99 ms | CPU ms | GPU ms | Dessins par image |
|---|---:|---:|---:|---:|---:|---:|
| B1 avec comparaison des caches en parallèle | 50,37 | 30,76 | 27,30 | 16,77 | 7,05 | 4 424 |
| A1 | 62,84 | 48,55 | 19,69 | 12,40 | 7,39 | 4 423 |
| B2 | 63,37 | 49,68 | 19,47 | 12,39 | 7,14 | 4 417 |

La comparaison de fichiers tournait pendant la fenêtre de B1. Elle était terminée avant les fenêtres de A1 et B2. Le premier passage est conservé comme mesure sous charge, sans attribuer son ralentissement à une cause unique. Les deux autres donnent un écart observé de +0,53 FPS et −0,25 ms GPU, sans gain CPU net. Un seul couple comparable ne permet pas de trancher sur les performances.

Sur B2, les compteurs médians par image indiquent 5 577 valeurs de liaisons échantillonnées reprises du calcul de clé, 202 barrières hôte reportées et 87 commandes de copie économisées. Aucun intervalle supérieur à 28,571 ms sur les 1 647 observés en B2 ni sur les 1 633 en A1. Les trois parcours signalent le même stub nvnWindowBuilderGetPresentInterval et une texture tampon lue comme une image. Aucune preuve de parité visuelle sur l'ensemble du jeu. Laisser les options coupées par défaut.

## Validation à faire sur le Deck

La connexion SSH au Deck a été refusée. Le runtime Linux x86-64 PIE a été compilé avec succès. Aucune mesure de cette branche sur Deck. L'objectif de 35 FPS minimum exige zéro intervalle au-delà de 28,571 ms dans la fenêtre. La référence 0.2.0 sur le hub en co-op était de 28,5 FPS en moyenne et 14,6 en 1 % low.

Avec un module Linux et une installation de test privés de la même version, deux chemins de caches de travail préchauffés, 15 W, fréquences automatiques et un affichage actif, utiliser le [comparateur](../tools/bench/compare_versions.py). Le runtime de test est le même pour A et B. Inverser les deux --install à la deuxième série. Tester ensuite chaque interrupteur seul avec les autres coupés. Vérifier la scène et la charge de dessin, les compteurs, les captures, les 1 % low, le pire intervalle et les journaux Vulkan. Inclure les grottes, les jardins et le scénario #31 avant activation par défaut.

```bash
python3 -B tools/bench/compare_versions.py \
  --install "A=$INSTALL" --install "B=$INSTALL" \
  --runtime "A=$RUNTIME" --runtime "B=$RUNTIME" \
  --common-set "NXRT_SHADER_CACHE=$SHADERS" --common-set "NXRT_VK_CACHE_DIR=$PIPELINES" \
  --only-new-set B --set NXRT_VK_SET_CAPTURE=1 --set NXRT_VK_WB_BATCH_READBACK=1 \
  --set NXRT_VK_WB_DEFER_HOST=1 --height 540 --start 270 --seconds 322 --rounds 3 --out deck-ab
```
