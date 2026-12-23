# Sortie du jeu et transitions entre caméras

## F10, 35f64a4

Windows propose **Quit game** en haut de la fenêtre et dans **Game**, l'ancien onglet Overlay qui conserve les réglages du compteur. Linux/X11 place l'action en fin de liste. Le choix initial est **Cancel**. Seule la validation de **Quit to desktop** demande la fermeture normale via WM_CLOSE ou g_quit. Aucune sauvegarde forcée. Le bouton n'écrit pas de préférence. L'accès par manette reste L + R + Plus.

[test_settings_win32.c](../tests/test_settings_win32.c) exécuté avec MinGW. Le clic ouvre la confirmation. Entrée par défaut, flèches seules et annulation laissent la fenêtre ouverte. La confirmation envoie WM_CLOSE. Le test X11 et le runtime Linux ont été compilés depuis Windows. L'interaction X11 reste à tester sur matériel.

## Signalement RecompLauncher 221359

Version 0.2.0, Windows et Radeon RX 9070 XT. Le journal fourni ne contient que les événements du lanceur. Deux lancements en Vulkan docké et fenêtré, ue_fps=0 (mode de référence), deux sorties normales. Le dernier import de préférences mentionne vsync, upscale, fps_counter. La clé upscale de cet import désigne Standard, Sharp ou FSR1, sans valeur enregistrée dans ce journal. Le réglage temporal est distinct. Impossible d'identifier le moteur actif ou l'état de la génération d'images, de dater le scintillement ou de déduire sa cause à partir de cette pièce seule.

Installation de 20 h 01 min 46 à 20 h 53 min 34, soit 51 min 48. Préparation de 23 417 shaders sur 23 427 en 1 489,1 s. Total des deux étapes 1 h 16 min 37, hors intervalles. Les dix échecs ne permettent pas d'attribuer le défaut à un shader particulier.

b6e5743 ajoute dans launcher.log la demande au lancement et les valeurs spatiale et temporelle enregistrées depuis F10. L'activation réelle reste à vérifier dans Orbitals.log.

## Correctif candidat 3f21b6b

Dans [vk_upscale.inc](../runtime/nvn/vk/vk_upscale.inc), les deux modes utilisent la même préparation des caméras. Auparavant, la stabilité portait sur les tailles seules et pouvait survivre à une absence de plusieurs images. La dernière image de caméra et le dernier calcul temporel réussi pouvaient être différents.

[up_view_ready](../runtime/nvn/vk/vk_up_view.h) suit séparément les deux rectangles source et destination de chaque joueur et le moteur choisi. La reprise requiert dix intervalles consécutifs de géométrie stable. Une vue sans caméra à jour revient au filtre linéaire. Après une coupure, la reprise réinitialise l'historique et FSR reçoit un temps initial de 16,7 ms. Le décalage sous-pixel dépend du calcul réussi à l'image précédente. Risques à vérifier lors des changements rapides de cadre, notamment une douceur temporaire due au filtre linéaire et le premier changement de position après une image stable. Le [test synthétique](../tests/test_up_view.c) couvre les neuf champs, les appels en double, l'absence d'une vue et l'indépendance des deux joueurs.

## Mesures locales

Windows, RTX 5070 Laptop, mode portable 540p, fenêtre 1920 × 1080, deux joueurs, sans génération d'images. Le parcours saute certaines cinématiques. Le joueur a utilisé le mode docké et n'a pas précisé le chapitre. Les durées ci-dessous servent à localiser les pauses. Elles ne constituent ni un test visuel ni une mesure comparative du correctif.

| Parcours de 200 s | Image lente vers 112 s selon Orbitals.log | Création de pipelines sur cette image | FPS 172–198 s | p99 172–198 s |
|---|---:|---:|---:|---:|
| Ancien témoin standard A3 | 1 475 ms | 0 ms | 63,28 | 19,63 ms |
| Premier essai FSR 3.1.6 | 1 569 ms | 0 ms | 60,93 | 20,93 ms |
| Premier essai DLSS | 1 537 ms | 0 ms | 61,26 | 20,60 ms |
| FSR 3.1.6 avec diagnostic de reprise et temps initial corrigé | 1 483 ms | 0 ms | 60,69 | 20,95 ms |

Le témoin est antérieur, les nombres de dessins diffèrent et des compilations ou tests ont eu lieu hors de la fenêtre finale. La pause de chargement reste à diagnostiquer. Le dernier essai montre les deux reprises à historique neuf aux images 11 142 et 11 148, puis les deux à 14 475. DLSS a traité les deux vues vers 113 et 166 s sur la première variante. Un avertissement de texture tampon échantillonnée comme image existe aussi sur le témoin. Aucun lien démontré avec le signalement.

Pour confirmer sur la machine du joueur, comparer la même cinématique avec la même résolution en Standard puis FSR temporel, génération d'images coupée. Relever le chapitre, le moment exact, le journal Orbitals.log, frames.csv et une capture vidéo. Le filtre spatial FSR1 ne passe pas par le chemin temporel modifié.
