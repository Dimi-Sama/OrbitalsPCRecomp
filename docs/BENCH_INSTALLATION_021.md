# Installation à froid et mises à jour incrémentales de Liftoff 0.2.1

Essais Windows sur la révision 24c6c69, Core i7-14650HX et 32 Go. Questions suivies dans [#77](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/77) et [#79](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/79).

## Protocole

Deux installations indépendantes depuis les mêmes ExeFS et RomFS. Appels réels de launcher.core.stage_install avec clang=True puis prepare_shaders. Chaque essai utilise son propre dossier de jeu, profil, espace temporaire, cache d'objets et cache de shaders vides. Zig 0.15.2 crée un cache temporaire par processus. ORBITALS_COMPILE_JOBS=8, Clang -O2, huit traducteurs de shaders. SWR_PIPELINE_COMPILE vaut 0 pour A et 1 pour B.

Le temps inclut la détection des fonctions, la génération du C, la compilation, le lien, la publication locale du jeu, la lecture et le décodage des archives de shaders, la traduction et la validation. Le kit, le runtime, le décodeur et les outils sont déjà disponibles. Pas de téléchargement, d'extraction NUP, de copie complète des données, de démarrage du jeu ni de mesure des pipelines du pilote. Le cache disque Windows reste actif. Un passage par mode, A puis B, sans redémarrage. La mémoire disponible au lancement varie de 10,20 à 11,40 Gio. Les différences de quelques secondes demandent confirmation.

## Résultats à froid

Durées en secondes mesurées depuis le lanceur. La ligne Clang mesure la phase principale seule. Le travail anticipé de B a déjà eu lieu avant celle-ci.

| Mesure | A classique | B anticipée |
| --- | ---: | ---: |
| Début à lancement de la compilation principale | 523,69 | 569,11 |
| Dont émission des 1 028 unités C | 435 | 436 |
| Compilation principale | 1 235,99 | 1 111,13 |
| Objets réutilisés / nouvellement compilés dans cette phase | 0 / 1 030 | 84 / 946 |
| Jeu publié, cumul | 1 784,25 | 1 699,20 |
| Préparation des shaders | 496,69 | 516,48 |
| **Total** | **2 280,94** | **2 215,68** |
| Pic échantillonné des jeux de travail cumulés, Mio | 8 229 | 8 280 |
| Pic échantillonné de mémoire privée engagée, Mio | 19 363 | 19 457 |
| Minimum de mémoire physique disponible du système, Mio | 4 693 | 5 320 |

Mesures mémoire par arbre de processus Windows toutes les trois secondes environ, à partir de la phase d'analyse initiale. Les jeux de travail peuvent compter des pages partagées plusieurs fois. La mémoire engagée inclut des pages susceptibles d'être paginées. Ces valeurs ne garantissent pas la tenue sur une machine de 8 ou 16 Go.

Les 84 objets anticipés ont tous été réutilisés. Gain observé de 85,05 s sur l'installation hors shaders (4,8 %) et de 65,26 s sur l'ensemble (2,9 %). La traduction des shaders démarre après 23,0 s sur A et 59,4 s sur B. La variabilité de cette étape indépendante réduit le gain global. Les deux essais traduisent et valident 23 427 shaders avec zéro reprise et zéro échec.

Les fichiers C ont les mêmes empreintes et les listes de clés des 1 030 objets concordent. Les manifestes diffèrent uniquement par module_sha256. Les sections PE .text, .rdata, .data, .pdata, .tls et .reloc ont les mêmes empreintes, tailles virtuelles et adresses relatives. Seule .buildid diffère. Les deux couples runtime et DLL passent --check-code. Aucun FPS mesuré.

Dans switchrecomp.overlap_codegen, la fermeture du pool attend le dernier lot. B termine les unités C à 528,73 s et signale la fin du travail anticipé à 568,60 s. Cet intervalle inclut aussi les tables du module. Tester un transfert des tâches en cours vers compile_all avec déduplication et budget mémoire commun avant d'activer cette option par défaut.

## Mises à jour de la deuxième installation

Tests successifs avec anticipation coupée. Mesures de code_update.apply, hors décision initiale, avec vérification native et publication. Les deux contrôles du plan et du statut d'optimisation après chaque mise à jour renvoient Already built et available=False. Le contrôle shader_preparation reste positif.

| Scénario | Durée | Objets réutilisés | Objets compilés |
| --- | ---: | ---: | ---: |
| Aucun changement, contrôle du plan et du statut sur installation fraîche | 1,47 à 1,94 s | DLL conservée | 0 |
| Ancien runtime local compatible remplacé par le runtime du kit | 1,87 s | DLL conservée | 0 |
| Une nouvelle entrée enregistrée en jeu | 528,71 s | 1 027 | 3 |
| 566 nouvelles entrées supplémentaires | 746,04 s | 823 | 207 |

Pour le runtime seul, ajouter 1,57 s de détection. La DLL et les dates des objets restent inchangées. Pour les deux optimisations, importer d'abord la première adresse triée, puis les 567 adresses distinctes de la même trace locale dans Orbitals.hints, avec le bon identifiant de build. La découverte des 65 714 fonctions est reprise. Le plan de mise à jour reste valide, l'optimisation est proposée séparément. Après optimisation, aucune entrée manquante. Ces contrôles exercent le lanceur local, sans reproduire une session graphique complète de RecompLauncher en 0.2.0.

## Priorités

1. Le cache de compile_all évite déjà de recompiler les objets inchangés. Pour une entrée, les 1 028 unités sont néanmoins régénérées en 419 s avant les 17,2 s de compilation principale. Pour les 566 suivantes, ces phases prennent 420 s et 222,6 s. Étudier une empreinte par unité avant emit_function, couvrant aussi les dépendances entre fonctions, les points d'entrée et les options du générateur. Comparer chaque résultat au chemin complet et revenir à celui-ci en cas de doute.
2. Après les deux optimisations, objects-v1 contient 1 240 objets pour 1 030 utilisés, soit 3,18 Gio au total. Les anciennes clés peuvent servir lors d'un retour en arrière. Prévoir un nettoyage borné après publication réussie qui protège les versions actives et restaurables. Aucun nettoyage automatique ajouté ici.
3. Le gain de l'anticipation reste modeste sur ce portable. Répéter en ordre inversé et sous contrainte mémoire avant de modifier le réglage par défaut. Ce test ne permet pas de prédire une durée sur le Steam Deck ou les PC des rapports.
