# Petits accès Vulkan et profil du runtime Deck

## Pourquoi cet essai

Les rapports locaux de Claude (Recherche hybride et Rust, §§ 5 et 12, Extreme Performance phases 1, 4 et 5, p4-research-notes) distinguent trois coûts. Kirikae 304a109 pousse à mesurer le temps de production du module avec Cranelift. Le gain en jeu sur Orbitals reste inconnu. MKW b52cc31 et DOD3 inspirent la comparaison contrôlée. Ici chaque configuration redémarre le processus car la politique mémoire est lue une fois. Le travail de profilage d’infamous2 motive un essai du PGO limité au runtime. Aucun code externe repris, aucun changement de licence, de shader ou du module du jeu.

La phase 4 avait déjà testé les barrières conditionnelles et la liste de formats DCC (9d8eca0), actives en 0.2.0. Fusionner les passes avait ralenti le CPU lors d'un test Deck à fréquence fixe. La phase 5 n'a pas confirmé un gain de sortie en 1280×800 en mode portable. Conserver ces réglages. Pour isoler le coût de traduction, les expériences de descripteurs et de transferts de [la série précédente](ESSAIS_VULKAN_021.md) restent désactivées.

## Chemin mémoire expérimental, c00e3d5

[use_trace.py](../tools/bench/use_trace.py) rejoue le hachage de 8 192 cases sur la trace locale de Claude, use-trace.bin. En supposant une insertion à chaque appel, 932 479 défauts sur 3 300 000 appels. Les tailles de 1 à 4 096 octets représentent 1 388 669 appels et 609 744 défauts. Parmi eux 117 363 appels franchissent une frontière de page et correspondent à 30 998 défauts. La trace ignore les écritures, échecs de résolution et changements de soumission. Ces nombres comptent des candidats uniquement.

Dans [vkm_use_](../runtime/nvn/vk/vk_mem.c), NXRT_VK_PAGE_MEMO=0 conserve le comportement de référence. La valeur 1 réutilise le cache de 64 pages de la phase 5 (1b03f6a). La valeur 2 consulte les routes existantes avant la table des intervalles exacts, sans allocation supplémentaire. route_clean_binding vérifie l'enregistrement, la génération, le début du pool suivant, la taille et la fenêtre de buffer. Une ou deux pages sont contrôlées. Écriture GPU en attente ou page à recopier entraîne le retour au chemin habituel. Risques à contrôler en jeu avec des écritures concurrentes, du recyclage de pools, des fenêtres superposées et des textures dynamiques. Un changement de la population de la table peut aussi pénaliser les gros intervalles.

[test_route_clean.py](../tests/test_route_clean.py) compare 422 207 réponses à la recherche complète avec des états de page simulés. Il vérifie les replis. Il ne valide ni les courses entre fils ni les images rendues.

## Profil Deck, fb475b0

[build.py](../tools/steamdeck/cross/build.py) et [compile1](../tools/build_nvn.py) acceptent un profil LLVM optionnel pour les sources C internes de libnvn. Test local de rtlin7.profdata (432 800 octets, profil historique de Claude), séparé du profil de 185 Mo du module. Les avertissements de Clang sont visibles sur les compilations réussies. Sur 33 unités profilées, compteurs ignorés pour 3 fonctions de vk_mem.c, 3 de vk_replay.c, 3 de vk_tex.c et 1 de vk_submit.c. La couverture des chemins chauds reste inconnue. Réentraîner sur cette révision avant toute décision, en incluant les deux chemins de mémoire si le sélecteur reste disponible.

```sh
python tools/steamdeck/cross/build.py runtime --nvn-profile "$PROFILE" --out build/deck-pgo
python tools/steamdeck/cross/build.py runtime --out build/deck-base
```

Le build sans profil conserve la même section .text avant et après ajout de l'option. Les deux essais profilés (audit avec injection des flags puis option dédiée) donnent la même longueur de .text et des empreintes différentes. Utiliser uniquement le binaire issu de l'option dédiée pour une série donnée. Aucun gain Deck attribué au profil à ce stade.

## Reproduction du test, cf62c88

Utiliser la même installation de test et un cache chaud. Pour le Deck ajouter --start 270 --seconds 322. Comparer ensuite les deux runtimes séparément avec PAGE_MEMO=0. Les compteurs de succès du mémo nécessitent NXRT_VK_PHASES=1 dans une série de diagnostic distincte, car le chronométrage détaillé a un coût.

```sh
python tools/bench/compare_versions.py --height 540 --rotate --rounds 6 \
  --install "base=$GAME" --install "page=$GAME" --install "route=$GAME" \
  --runtime "base=$RT" --runtime "page=$RT" --runtime "route=$RT" \
  --label-set base:NXRT_VK_PAGE_MEMO=0 --label-set page:NXRT_VK_PAGE_MEMO=1 \
  --label-set route:NXRT_VK_PAGE_MEMO=2
```

## Première série locale

Windows, i7-14650HX, RTX 5070 Laptop, co-op portable 540p, 172 à 198 s sur 200 s. Un passage chacun, ordre route, base, page. Même SHA-256 de l'exécutable, mêmes paramètres sauf le sélecteur. Travaux de compilation en début de parcours hors fenêtre sur les passages route et page, chauffe non contrôlée.

| Mode | FPS | 1 % low | p99 ms | CPU traduction ms | GPU ms | Dessins | Accès | Appels avec sync |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Base A3 | 63,28 | 48,58 | 19,63 | 12,20 | 7,34 | 4 422 | 55 119 | 7 454 |
| Page C3 | 62,90 | 48,40 | 19,82 | 12,24 | 7,38 | 4 421 | 55 095 | 7 109 |
| Route B3 | 63,89 | 49,55 | 19,24 | 11,92 | 7,13 | 4 414 | 54 793 | 6 713 |

Les compteurs par image sont des médianes de lignes du journal. Les trois parcours ont 434 passes et 13,3 soumissions par image, aucun intervalle supérieur à 28,57 ms dans la fenêtre. Un appel de synchronisation peut ne copier aucun octet. La baisse de 9,9 % des appels à pool_sync ne prouve donc aucune économie de bande passante. Le décalage de 0,61 FPS et la variation du temps GPU restent compatibles avec du bruit. Aucune validation visuelle différentielle. Conserver la valeur 0 et exiger des répétitions sur Deck 15 W, un contrôle des images et des temps longs sur plusieurs scènes, dont le cas #31. L'objectif de 35 FPS reste à vérifier sur matériel.
