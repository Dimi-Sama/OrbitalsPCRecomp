# Préparation de Liftoff 0.2.1 – candidat local

Référence v0.2.0 (46f12c7), branche de travail issue de 44f8509. Windows, Core i7-14650HX, 24 processeurs logiques, Python 3.14.7, Orbitals main d6efcc0a. Les mesures portent sur des étapes séparées. La charge de la machine variait pendant les essais, avec notamment une génération C en parallèle du second passage shaders et du comparatif CPU. Pour chiffrer le temps d'installation, refaire plusieurs installations complètes sans charge concurrente.

## Shaders

[023a1f4](../tools/nxshader/nxs_prepare.py) modifie translate et [prewarm](../tools/nxshader/nxs_live.py). Chaque worker reçoit les clés et numéros de dossier des paires existantes dans un petit index JSON. Pour cette archive cela supprime la création de 46 854 liens ou copies temporaires. Le processus .NET existant reste ouvert entre lots de 192 avec repli par lot si nécessaire. Le cache de préparation évite la compression et l'écriture du répertoire final/ qui était supprimé à la publication. Les fichiers vk/ et xlate/, le contrôle des clés et la validation SPIR-V restent actifs. L'outil hors ligne classique garde son comportement sans index.

[cd9ce01](../launcher/recomplauncher.py) réserve les derniers points de progression à l'écriture des lots, au contrôle du cache puis à la fin de l'installation. Avant, le dernier lot traduit pouvait déjà afficher 100 %. Le changement concerne le chemin RecompLauncher avec préparation activée. La création des pipelines Vulkan par le pilote pendant le jeu reste inchangée. Le texte exact de la review n'a pas été retrouvé. Voir également [l'issue 69](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/69).

Temps mural cumulé en secondes sur les mêmes 1 536 paires triées, une sur quinze, quatre workers, sorties neuves, après extraction et décodage. Ordre A B puis B A.

| Passage | Fin traduction | Fin publication | Fin contrôle |
|---|---:|---:|---:|
| A1 stable | 53,627 | 57,952 | 65,497 |
| B1 candidat | 43,897 | 47,098 | 51,975 |
| B2 candidat | 48,094 | 50,333 | 56,593 |
| A2 stable | 55,550 | 60,308 | 65,976 |

Baisse du temps de 20,6 % puis 14,2 %. À chaque comparaison, mêmes octets pour 3 073 fichiers vk et 3 430 fichiers xlate. Après ajout des événements de progression, le script livré a aussi validé 1 536 shaders en 54,667 s et confirmé ces 6 503 fichiers. Les premiers échantillons utilisaient des liens en entrée, le script fourni copie le sous-ensemble avant chronométrage.

Archive complète à froid avec huit workers, premier prototype avant les finitions sur les diagnostics, l'index et la progression. Extraction, décodage de 2 748 groupes, traduction, publication et contrôle en 590,5 s. Chaîne a86c88c82ea89686. Sur 23 427 paires, 23 417 modules validés, zéro invalide, dix traductions refusées. Ces dix clés isolées ont toutes reproduit le même statut et le même message avec la stable. Le code de sortie 2 indique ce résultat partiel. Aucune extrapolation du gain sur l'archive entière. Le décodeur et les dépendances étaient déjà disponibles.

## Analyse ARM64

Dans le commit 7c24598, [switchrecomp.py](../switchrecomp.py) contient discover_entries qui avance dans les intervalles triés sur les mots déjà chargés. DiscoveryProgram évite le calcul initial des leaders et réutilise le décodage des branches. restart élimine les anciennes fonctions et recrée le set des indices à partir de la liste triée. Une fusion en place peut changer l'ordre d'exploration, donc les frontières des unités. Un cache de découverte valide conserve le chemin existant.

| Étape hors chargement du jeu | Stable | Candidat |
|---|---:|---:|
| Découverte et initialisation | 65,413 s | 46,241 s |
| Analyse finale | 49,991 s | 38,331 s |
| Total chronométré | 115,405 s | 84,571 s |

Un passage par version, 66 958 indices, 402 536 fonctions et 31 682 071 instructions. Gain observé de 26,7 % sur ces deux étapes uniquement. La génération C, les options du compilateur, les clés du module, le runtime et l'ABI restent inchangés. Aucun changement de backend, aucune seconde compilation. Les essais Cranelift et la compilation parallèle expérimentale restent dans la recherche séparée.

Contrôle complet sous Windows, depuis les données extraites, sans compiler la DLL. Le candidat a généré 2 247,5 Mo de C en 487 s, pour 597,2 s au total avec chargement et analyse sous charge concurrente. Comparaison SHA-256 avec les fichiers de l’installation de référence conservée localement et vérifiée contre la stable. Les 1 029 unités C et le manifeste generation.json sont identiques, y compris leur ordre et le contrat du module. Ce contrôle ne compare pas le binaire lié.

## Reproduction

Utiliser deux checkouts, un jeu extrait appartenant au testeur et des dossiers de sortie neufs. Depuis le candidat, définir A comme chemin de la stable et GAME comme dossier contenant exefs et romfs. Pour les shaders, mettre .NET 10 dans PATH et définir NXSHADER_TOOLS vers SPIRV-Tools. DECODER désigne le décodeur du kit local et OUT un dossier de travail vide avec suffisamment de place. Exemple PowerShell.

```powershell
$bench = "tools/bench/prepare_compare.py"
python -B $bench analysis $A $GAME
python -B $bench analysis . $GAME
python -B "$A/switchrecomp.py" $GAME -o Orbitals --outdir "$OUT/a" --no-build --no-copy-data
python -B switchrecomp.py $GAME -o Orbitals --outdir "$OUT/b" --no-build --no-copy-data
python -B $bench compare cpu "$OUT/a/Orbitals_build" "$OUT/b/Orbitals_build"

python -B tools/nxshader/nxs_prepare.py --romfs "$GAME/romfs" --work "$OUT/work" --cache "$OUT/cache" --decoder $DECODER --workers 8
$pairs = "$OUT/work/pairs/Orbitals-Switch2"
python -B $bench shaders $A $pairs "$OUT/a1"
python -B $bench shaders . $pairs "$OUT/b1"
python -B $bench shaders . $pairs "$OUT/b2"
python -B $bench shaders $A $pairs "$OUT/a2"
python -B $bench compare shaders "$OUT/a1/cache" "$OUT/b1/cache"
python -B $bench compare shaders "$OUT/a2/cache" "$OUT/b2/cache"

$env:NXSHADER_TEST_DOTNET = (Get-Command dotnet).Source
python -B -m unittest discover -s tests -p "test_nxs*.py"
foreach ($test in "discovery","code_update","tasks","recomplauncher","launcher") {
    python -B -m unittest discover -s launcher/tests -p "test_$test.py"
}
```

Le sous-ensemble est spécifique à ce corpus. La comparaison CPU inclut generation.json et les sources C, hors module_identity.c produit à l'étape de compilation. Pour comparer l'archive complète, relancer nxs_prepare.py de la stable avec deux autres dossiers vierges et comparer les deux répertoires de cache. Ne jamais utiliser un cache de jeu actif comme destination.

## Limites avant intégration

156 tests ciblés réussis et deux ignorés sous Windows car spécifiques à Linux. À vérifier sur Linux et Steam Deck avec le kit distribué, notamment la disponibilité de l'hôte .NET, la RAM maximale, l'interruption puis reprise, et la parité des caches complets. Mesurer aussi le temps total et les temps de trame en jeu sur la même scène avant d'affirmer une absence de régression ou 30 FPS stables. Un hôte persistant pourrait retenir davantage de mémoire. Les fichiers décodés doivent rester accessibles pendant la traduction.

Aucune source externe incorporée, aucun changement de licence ni de dépendance redistribuée. Les outils et mentions de licence du dépôt sont conservés. Les caches, données et sources générées du jeu restent locaux.
