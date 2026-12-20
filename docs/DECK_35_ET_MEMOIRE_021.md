# 0.2.1 – temps cumulé, mémoire et cible Deck

## Quel temps pour un premier lancement ?

Orbitals 1.0.5, Windows sur i7-14650HX, 32 Gio, jeu déjà extrait. Addition de mesures indépendantes sous charge variable. Le calcul ne chronomètre pas un clic sur « Installer ». Téléchargements, extraction du paquet du jeu, copie des données et premier rendu Vulkan exclus. Le runtime et les outils sont déjà disponibles.

| Étape | Secondes |
|---|---:|
| Chargement, découverte, analyse, génération des 1 029 unités C | 597,204 |
| Préparation du compilateur, 1 030 objets dont l’identité, 16 tâches, cache vide, Clang -O2 | 929,320 |
| Lien et contrôle du module | 18,391 |
| Sous-total recompilation | 1 544,915 |
| Archives de shaders, extraction, décodage, traduction, publication et contrôle, 8 workers | 590,500 |
| **Cumul indicatif** | **2 135,415 soit 35 min 35 s** |

Les shaders et la génération C proviennent des mesures initiales du candidat. La compilation native a été mesurée ensuite, en concurrence partielle avec des tests du traducteur et une nouvelle génération C. Les chronos se chevauchent sur la machine. Leur somme décrit un coût par étape, sans gain global revendiqué. La [référence historique 0.2.0](PERFORMANCE_v0.2.0.md) donne 24 min 51 s pour l’installation et 811 s de shaders mesurés séparément. La copie du jeu et la charge diffèrent. Aucune mesure complète sur un petit PC ni sur Deck.

Le module généré reprend les entrées, la version du compilateur et les options de la référence. Vérification du contrat réussie. Même taille de DLL (719 933 952 octets), six sections sur sept identiques. Seule la section .buildid diffère parmi les sections PE. SHA-256 commun du code machine .text, 4fd8c5ecaae153f33bb940266d8b65a1be3fe7e404c643b025d2883add4ab5f4. Cette comparaison précède la libération anticipée des tables d’analyse.

## Les dix échecs de traduction

Chaque entrée a été rejouée avec le traducteur 0.2.0, avec le même statut et le même diagnostic que le candidat. Les dix clés sont absentes du [relevé de pipelines co-op fourni](../tools/nxshader/pipeline_seeds/README.md). Ce relevé ne couvre pas toutes les scènes. On ne peut attribuer ni un effet visuel précis ni une perte de FPS à ces dix cas.

| Clé | Stade | Instruction | Premier décalage signalé |
|---|---|---|---|
| 0819ab8858b617e1 | fragment | 0x925 forme 3 | 0x0 |
| 0e26bcc8edf5c314 | fragment | 0x925 forme 3 | 0x0 |
| 385967bc77240485 | fragment | 0x925 forme 3 | 0x20 |
| 4351363e6bd5c64b | fragment | 0x925 forme 3 | 0x0 |
| 6cfd40a81e52c869 | fragment | 0x925 forme 3 | 0x20 |
| 94fc31af51f92571 | fragment | 0x925 forme 3 | 0x20 |
| beb34ca39fe55da6 | fragment | 0x925 forme 3 | 0x0 |
| 0097f74976d86a51 | calcul | 0x3A9 | 0x4A0 |
| 8231498273516914 | calcul | 0x3A9 | 0x8C0 |
| fee6d07ef75f36a6 | calcul | 0x3A9 | 0x3F0 |

Test séparé de nxnative 60a56b00, sources disponibles localement. Les deux licences MIT sont déjà documentées dans [NOTICE.txt](../NOTICE.txt) et xlate_bin. Aucun binaire expérimental intégré. Dans dm/third_party/ryujinx/src/Ryujinx.Graphics.Shader/Instructions, les deux traitements sont les suivants.

- InstEmitAmpereAlu.cs, APixelCovered, ccd834e0. La forme 3 demande l’index de l’échantillon courant. Les sept SPIR-V contiennent le BuiltIn SampleId. Vérifier la capacité SampleRateShading et le rendu avec et sans multisampling.
- InstEmitAmpereMem.cs, AAtomgCas, 04df08d42. ATOMG.CAS effectue une comparaison et un échange atomiques sur 32 bits. Les trois modules contiennent OpAtomicCompareExchange. Vérifier le retour de l’ancienne valeur et les écritures concurrentes. Voir aussi la [documentation du traducteur](https://git.dukantic.fr/dukantic/nxnative_patch/src/branch/smash/docs/reference/shaders.md).

Dix sur dix validés avec spirv-val dans un cache isolé. Sur 1 536 autres shaders, 1 502 SPIR-V changent, dont 1 075 fragments, 216 sommets et 211 calculs. La liste de descripteurs change de taille dans 1 114 cas et les capacités changent dans 32 cas. Cela appelle une vérification d’ABI et de rendu. La chaîne change de a86c88c82ea89686 à d083b4e325898416, ce qui ferait reconstruire le cache. Chercher à porter seulement ces deux instructions sur la révision du traducteur livré, puis contrôler les 23 417 autres entrées et les effets en jeu avant intégration. Ne pas recopier des entrées entre chaînes.

Reproduction du test hors ligne dans une copie de travail privée de nxnative à la révision indiquée, avec le SDK .NET 10.0.405, les outils SPIR-V et le runtime .NET 10 du kit. Choisir un répertoire neuf pour LAB. PAIRS désigne le dossier de paires décodées, comme dans [le protocole de préparation](PREPARATION_021.md). FULL_LOG contient la sortie JSON ligne par ligne de nxs_prepare.py.

```powershell
$sha = python -B "$NX/dm/gfx/tools/dmsh_chain.py" --xlate-source-sha
dotnet publish "$NX/dm/gfx/tools/dmsh_xlate/dmsh_xlate.csproj" -c Release -o "$LAB/result" -p:PublishAot=false -p:UseAppHost=false -p:XlateSourceSha=$sha -p:GeneratePackageOnBuild=false
New-Item -ItemType Directory "$LAB/ten"
foreach ($line in Get-Content $FULL_LOG) {
    $event = $line | ConvertFrom-Json
    if ($event.phase -eq 'shader_error' -and $event.key -cmatch '^[0-9a-f]{16}$') {
        foreach ($ext in 'ctl','code') { Copy-Item -LiteralPath "$PAIRS/$($event.key).$ext" -Destination "$LAB/ten" }
    }
}
python -B tools/nxshader/nxs_live.py --offline --dump "$LAB/ten" --cache "$LAB/test10" --xlate "$LAB/result" --dotnet $DOTNET --jobs 2
```

## Petites configurations

Le [lanceur](../launcher/core.py) tient compte du masque d’affinité Windows. Dans le test limité à quatre processeurs, Python 3.14 annonçait 24 processeurs et GetProcessAffinityMask donnait 0xf. Le lanceur retrouve désormais quatre. La limite existante de compilation selon la RAM reste en place. Pour les shaders, le lanceur retient trois workers pour quatre ou cinq processeurs logiques, sinon la moitié, entre un et huit. Il réduit ce nombre selon la RAM **disponible** au démarrage, avec 2 Gio de réserve et un budget prudent de 768 Mio par worker, au minimum un. Ce calcul ne constitue pas un plafond garanti. Il ne concerne pas une invocation indépendante de nxs_prepare.py.

| CPU logiques autorisés | RAM disponible | Tâches Clang | Workers shaders |
|---:|---:|---:|---:|
| 2 | 4 Gio | 1 | 1 |
| 4 | 4 Gio | 1 | 2 |
| 4 | 7 Gio | 3 | 3 |
| 8 | 7 Gio | 3 | 4 |
| 8 | 10 Gio | 8 | 4 |
| 24 | 16 Gio | 16 | 8 |

Ces valeurs illustrent la règle sans surcharge manuelle. Les deux étapes sont successives. La mémoire disponible peut changer entre elles.

### Essais sous contraintes Windows

Sous-ensembles pris toutes les quinze clés dans les paires triées, cache vide à chaque essai. Quatre processeurs logiques du i7 autorisés au groupe de processus et plafond Windows de 2 Gio de mémoire engagée pour l’arbre de préparation. Une génération C indépendante tournait en parallèle. Le pic d’engagement du groupe diffère de la RAM physique résidente. Les relevés décrivent ce PC contraint, sans simuler l’architecture du Deck.

| Shaders | Workers | Secondes | Pic engagé en Mio |
|---:|---:|---:|---:|
| 384 | 1 | 38,67 | 642,1 |
| 384 | 2 | 26,81 | 880,2 |
| 384 | 4 | 20,52 | 1 003,5 |
| 768 | 2 | 43,47 | 896,4 |
| 768 | 3 | 38,14 | 940,5 |
| 768 | 4 | 37,27 | 1 226,1 |

Même contenu des 1 629 ou 3 245 fichiers publiés pour chaque taille selon le nombre de workers. Sur 768, deux premiers essais à quatre et deux workers ont pris 54,86 s et 50,20 s avec de la compilation en concurrence. Le tableau retient les reprises une fois ce travail terminé. Un essai exploitable par ligne, sans garantie statistique. Trois workers réduisent ici de 5,33 s le temps par rapport à deux. Le quatrième économise 0,87 s et ajoute 285,6 Mio au pic.

Douze unités C sélectionnées par quantiles de taille, quatre processeurs logiques, deux compilateurs, plafond de 4 Gio engagés. 59,90 s et 3 480,2 Mio au pic avec les shaders en concurrence sur les mêmes processeurs. Hors analyse, module.c et lien. Ne pas multiplier ce temps par le nombre d’unités.

La génération complète sur la machine non bridée libère désormais les tables de recherche des adresses et des branches dès que les points d’entrée sont connus, avant l’émission du C. Dans [switchrecomp.py](../switchrecomp.py), release_analysis_tables réduit la mémoire résidente de 5 214 à 3 586 Mio au passage, soit 1 628 Mio libérés. Nouvelle génération complète, 1 029 fichiers C et generation.json identiques à la référence par SHA-256. Le pic déjà atteint de 5 256 Mio pendant l’analyse demeure. Une machine de 8 Gio peut encore paginer. La prochaine cible est de compacter les ensembles d’adresses et les tuples de branche dès leur construction. Conserver les mêmes limites de fonctions et contrôler le contrat de recompilation.

### Reproduire les essais limités

Utiliser des dossiers neufs et le même Zig que le kit. Pour reprendre les limites des tests, le premier nombre indique l’affinité, le deuxième le plafond total en Mio. Le script ne modifie pas les paramètres Windows du reste de la machine.

```powershell
$cap = "tools/bench/windows_budget.py"
$bench = "tools/bench/prepare_compare.py"
foreach ($workers in 2,3,4) {
    python -B $cap 4 2048 $bench shaders . $PAIRS "$OUT/limited-$workers" --count 768 --workers $workers --dotnet $DOTNET
}
python -B $bench compare shaders "$OUT/limited-2/cache" "$OUT/limited-3/cache"
python -B $bench compare shaders "$OUT/limited-2/cache" "$OUT/limited-4/cache"
python -B $cap 4 4096 $bench units . "$OUT/b/Orbitals_build" $ZIG --jobs 2
```

## Objectif Deck de 35 FPS minimum

Une image doit tenir en 28,571 ms. Un seul intervalle supérieur suffit à manquer l’objectif strict sur une fenêtre. Tester sans plafond à 30, sans génération d’images, en 540p interne, 15 W, fréquences automatiques, caches identiques, mêmes sauvegardes. Suivre la moyenne, le nombre et la part d’intervalles hors budget, le pire intervalle, p99 et le 1 % low. L’accès SSH au Deck a été refusé pendant cette session. Les données suivantes viennent des essais antérieurs du projet.

- [0.2.0 publiée et essais du candidat](PERFORMANCE_v0.2.0.md), hub coopératif déplafonné. 28,5 FPS, 1 % low à 14,6, p99 à 60,8 ms. Environ 52 % des images dépassent déjà 33,3 ms. La cible impose de retirer 6,52 ms de l’intervalle moyen et plus de 32 ms au p99 pour le ramener à 28,57 ms. Le relevé détaillé local BENCHMARK-0.1.7.5-VS-0.2.md donne 32,4 ms de traduction CPU et 31,7 ms GPU. Ceux-ci se chevauchent. Il faut gagner au moins 3,83 ms sur le premier et 3,13 ms sur le second dans cette scène. La grotte atteint 37,3 FPS de moyenne sur un seul passage déplafonné, sans preuve de stabilité.
- **CPU en premier.** La traduction NVN vers Vulkan pendant la partie se distingue de la traduction hors ligne des shaders. Phase 5, série p5w, même binaire. Les options page_memo, host_copy et completion_wake ensemble donnent 30,79 FPS contre 30,80, avec une amélioration des images lentes. Déjà présentes dans le runtime par 65ed9f3, désactivées par défaut pour les deux premières. Comparer les options séparément, vérifier les écritures concurrentes et le scénario #31. Puis profiler [vkm_use et pool_sync](../runtime/nvn/vk/vk_mem.c), [vkd_host_copy](../runtime/nvn/vk/vk_defer.c) et [write_set](../runtime/nvn/vk/vk_replay.c). Prototyper le calcul anticipé des parties immuables des descripteurs sur le fil d’enregistrement. Maintenir l’ordre des accès mémoire invités, des changements de génération des pools et des écritures GPU. Chercher à réduire l’attente du jeu sur les commandes non encore traduites.
- **GPU en parallèle.** DCC et pass_barrier=2 déjà actifs depuis a922d7f. Les anciennes traces de phase 4 à fréquence fixe trouvent 235 passes d’éclairage pour 4,25 ms et neuf passes de profondeur pour 3,26 ms. La fusion seule a déjà réduit le nombre de passes sans gain net de FPS en automatique. Chronométrer à nouveau ces groupes à 15 W, en gardant les coupures de soumission. Dans dispatch et vkm_wb_prepare, compter les octets et chevauchements des copies avant et après calcul. Tester le regroupement des plages uniquement si elles partagent la même version, les mêmes dépendances et la même durée de vie. Comparer le résultat mémoire, les captures et les temps de trame. Les 2,1 ms historiques des copies ne sont pas un gain récupérable garanti. Éviter la suppression globale des barrières, 202 dispatches sur 211 prenaient des instantanés dans le profil antérieur.
- **Saccades.** Relever les pipelines créés au premier usage dans le hub, les grottes et les jardins. Tester un complément de liste de préchauffage par zone, contrôler les doublons, le démarrage et le coût mémoire. Séparer le test à cache vide du test en régime établi. Aucun de ces axes ne démontre à lui seul 35 FPS.

Le [comparateur](../tools/bench/compare_versions.py) accepte maintenant la fenêtre Deck et rapporte également la part hors budget dans les fichiers de résultats. Lancer sur les deux installations Linux privées préchauffées, échanger leur ordre à la deuxième série. Vérifier que la route et les quelque 4 400 dessins par image sont comparables. L’outil nécessite un affichage et une carte graphique.

```bash
python3 -B tools/bench/compare_versions.py --install "stable=$A" --install "essai=$B" --height 540 --start 270 --seconds 322 --rounds 3 --out deck-ab
```
