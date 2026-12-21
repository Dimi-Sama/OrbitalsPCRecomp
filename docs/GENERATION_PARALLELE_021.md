# Génération parallèle et migration accélérée en 0.2.1

Essais locaux sous Windows sur i7-14650HX, 32 Go et RTX 5070 Laptop. Le kit, le décodeur, les données ExeFS et RomFS étaient disponibles. Huit tâches Zig/Clang, -O2 et anticipation désactivée. Les chronométrages excluent téléchargement, extraction NUP et copie des dossiers du banc. Un passage complet par configuration, sans contrôle du cache disque Windows. Les références proviennent des [essais à froid](BENCH_INSTALLATION_021.md) et de la [migration précédente](MIGRATION_0175_021.md).

| Mesure en secondes | Avant | Après |
| --- | ---: | ---: |
| Émission des unités de fonctions à froid | 435 | 78 |
| Compilation à froid, 1 030 objets | 1 235,99 | 961,23 |
| Installation à froid hors shaders | 1 784,25 | 1 137,77 |
| Migration depuis la 0.1.7.5, détection et CPU | 1 769,880 | 1 116,517 |
| Reprise du profil de shaders existant | 52,115 | 48,619 |
| **Migration, somme CPU et shaders** | **1 821,995** | **1 165,136** |

La première migration gagne 10 min 57 s (36 %). Les 1 029 objets cibles ont été compilés. Les 23 417 shaders valides ont été repris et les dix manquants validés. La variation de la phase shaders est à considérer comme du bruit. Aucune modification du traducteur de shaders dans ce changement.

## Mise en œuvre

- switchrecomp.unit_sources distribue les unités à des processus indépendants. Les travailleurs reçoivent les mots ARM64 et les références aux fonctions au démarrage puis uniquement les données des fonctions de l'unité. Le processus parent écrit les résultats dans l'ordre initial. Au plus deux lots en attente par processus. En cas d'échec du pool, reprise séquentielle des unités restantes.
- emission_workers limite le nombre de processus au nombre de tâches demandé et à six. Le calcul déduit 3 Gio de la mémoire disponible après analyse puis compte 768 Mio par processus. Une mémoire inconnue, un petit programme ou un budget insuffisant entraînent une génération séquentielle. Le prototype SWR_PIPELINE_COMPILE=1 garde l'émission séquentielle pour éviter d'empiler les deux groupes de travailleurs.
- Sur ce banc, le maximum observé des jeux de travail cumulés pendant la génération parallèle est d'environ 7,1 Gio. Pic de mémoire privée engagée sur l'ensemble de l'installation à froid de 17 188 Mio contre 19 363 Mio précédemment. Échantillonnage Windows toutes les trois secondes environ, sans garantie de plafond. Le Steam Deck et les PC de 8 Go restent à tester.
- module_cflags ajoute -g0 pour Zig ciblant Windows. Coût de diagnostic supplémentaire en cas de débogage du code généré car les symboles CodeView sont absents. Volume cumulé des objets de référence de 2 783 909 683 octets, réduit à 903 306 288 octets. Les options d'optimisation en jeu restent à -O2.

## Vérification de la compatibilité

Les 1 028 fichiers de fonctions et module.c sont identiques à la référence à froid. Seul module_identity.c change. La comparaison des sections .text des objets par empreinte avec multiplicité retrouve 985 correspondances sur 1 030. Le module lié a un code machine différent, ce qui justifie un contrôle en jeu.

Le calcul du contrat de module dans module_build.runtime_contract reconnaît l'empreinte exacte du générateur parallèle testé comme compatible avec celle de la 0.2.0. Les interfaces, en-têtes et sources CPU restent inclus. Une modification ultérieure du générateur invalide cette équivalence. switchrecomp.compatible_inputs vérifie la recette antérieure pour le couple exact de recettes testé et recalcule la clé de compilation Windows avec les options d'origine. Le contrôle de l'empreinte de la DLL et des marqueurs du module reste obligatoire.

Sur une copie de rc5-lp portant le contrat et la recette du tag v0.2.0, détection et mise à jour rapide en 3,54 s, empreinte SHA-256 de la DLL inchangée. Le contrôle natif --check-code passe puis le plan indique Already built. Ce cas ne couvre pas toutes les installations publiques.

Les chronométrages complets précèdent la normalisation de l'identifiant de compatibilité. Après ce dernier changement, restauration de la 0.1.7.5 et nouvelle migration avec objets déjà en cache en 159,48 s. 1 028 objets repris et un objet recompilé. Contrôle natif réussi, deux plans successifs Already built, shaders prêts. L'écart de découverte signalé dans le précédent rapport de migration reste à étudier.

## Essais en jeu

Parcours automatisé tools/bench/compare_versions.py, 540p interne, Vulkan, fréquence déplafonnée, caches chauds. Quatre passages de 200 s en ordre A B B A. Fenêtre de 172 à 198 s. Le module A est la référence locale native021 avec le runtime précédent. B utilise la nouvelle installation à froid avant normalisation du contrat.

| Passage | FPS | 1 % low | P99 en ms |
| --- | ---: | ---: | ---: |
| A1 | 62,74 | 47,16 | 20,06 |
| B1 | 63,32 | 48,64 | 19,80 |
| B2 | 63,41 | 48,93 | 19,32 |
| A2 | 62,97 | 48,25 | 19,92 |

Aucune régression observée sur cette séquence. Deux passages par configuration ne suffisent pas à établir un gain de FPS ni à garantir le comportement dans les autres scènes ou sur Steam Deck.
