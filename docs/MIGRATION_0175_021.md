# Migration Windows de la 0.1.7.5 vers la 0.2.1 de développement

## Résultats

La première migration a pris **30 min 22 s** en additionnant les opérations CPU et shaders. Les objets CPU de cette installation 0.1.7.5 sont tous incompatibles. Les 23 417 shaders déjà validés ont été conservés.

| Opération | Première migration | Après restauration de la 0.1.7.5 |
| --- | ---: | ---: |
| Détection et mise à jour CPU | 1 769,880 s | 503,869 s |
| Dont génération de 1 027 unités de fonctions | 420 s | 420 s |
| Dont recherche dans le cache et compilation Clang | 1 223,46 s | 0,79 s |
| Objets réutilisés / compilés | 0 / 1 029 | 1 029 / 0 |
| Préparation des shaders | 52,115 s | Cache reconnu prêt |
| Shaders repris / retraduits / en échec | 23 417 / 10 / 0 | Aucune nouvelle traduction |

Un seul passage par scénario. Le premier total additionne les durées mesurées séparément, hors copie du banc, vérifications supplémentaires et temps entre essais. [La référence à froid](BENCH_INSTALLATION_021.md) avait pris 38 min 01 sans anticipation. L'essentiel de l'économie observée provient du cache de shaders.

## Protocole et vérifications

- Source publique v0.1.7.5 (2aafb75), installation locale GCC 16.2.0. Vérification du runtime par empreinte avec le binaire du kit, de la DLL par son manifeste et des données ExeFS/RomFS par module_build.game_inputs. Jeu identique à la référence à froid. Copie isolée incluant Orbitals.discovered, les sources C et les 1 044 objets d'origine.
- Cible locale b356202 sur i7-14650HX et 32 Go. Chemin launcher/code_update.py, plan puis apply avec Clang/Zig 0.15.2, huit tâches, -O2 et anticipation désactivée. Outils disponibles. Aucun téléchargement, aucune extraction NUP. Les deux vérifications du plan après chaque migration indiquent Already built et aucune nouvelle optimisation. Le contrôle natif --check-code passe. Les FPS et le démarrage graphique ne sont pas mesurés.
- Copie du cache et des archives décodées du profil A du banc public 0.1.7.5. Le marqueur PREPARED initial signale 23 417 succès et 10 échecs sur la chaîne a86c88c82ea89686. launcher/core.py, shader_preparation déclenche la reprise ciblée. prepare_shaders avec huit workers atteint la traduction à 48,7 s et termine à 52,1 s. Les 23 427 shaders sont validés. Sans cache compatible, cette durée ne s'applique pas.
- Retour arrière par code_update.rollback dans la copie. Runtime, DLL, manifeste, fichier de découverte et INI identiques aux originaux par SHA-256. Le cache conserve les 1 044 objets GCC et les 1 029 objets Clang. La seconde migration réutilise les objets Clang de la première. Les 2 073 dates de modification restent inchangées.

## Pourquoi conserver GCC ne suffit pas

Le contrat de module passe de 417705e5… à 0a685050… avec les changements de codegen.py et des en-têtes et helpers CPU. La DLL précédente ne passe pas le contrôle de compatibilité du nouveau runtime.

Dans switchrecomp.py, gen_module et split_units remplacent les noms séquentiels comme code_000.c par des noms liés aux adresses comme code_08000000.c. Sur les 1 042 anciens fichiers de fonctions et les 1 027 nouveaux, aucune empreinte de contenu en commun, même en ignorant les noms. Deux unités auxiliaires portent toujours le même nom mais leur contenu diffère.

Contrôle des clés réelles de compile_all sans relancer une compilation GCC. Le calcul avec le kit 0.1.7.5 retrouve 1 044 clés sur 1 044 dans le cache de départ. Avec les nouvelles sources et le même exécutable GCC, object_cache_context change même en rétablissant les options d'origine, car le contexte inclut les en-têtes prétraités. Zéro correspondance avec les options actuelles ou anciennes. Ne pas contourner ces contrôles.

## Écart à approfondir

La migration a réutilisé 66 173 entrées de découverte, contre 65 714 à froid. Après fusion avec les entrées du kit, 67 417 adresses en migration contre 66 958 à froid. La migration ajoute 644 adresses et en omet 185 par rapport à cette référence. Ces différences ne prouvent pas que des fonctions manquent dans le code final. discovery_key dépend des identifiants des modules du jeu. Avant de généraliser la réutilisation, vérifier la couverture réelle et envisager de versionner aussi la méthode de découverte et ses entrées. Pour le retour arrière, le principal gain potentiel reste de reconnaître une génération déjà vérifiée avant de réémettre tout le C.
