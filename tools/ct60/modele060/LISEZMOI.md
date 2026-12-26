# Modèle 68060 de Cannonball (22/12/2026)

Le moteur et le rendu du jeu tournent sous qemu-m68k ; le greffon `cc060.c` estime le temps
68060 (paires d'instructions, caches, écritures en ST-RAM). Sans le son. Aucune ROM ici.

Préparation : QEMU 8.2.2 compilé avec `--enable-plugins`, ROM et liens en minuscules dans
`/home/user/w/roms`, ce dossier copié dans `/home/user/w/m` (chemins écrits en dur).

- `mk.sh TAG SOURCES -D...` compile, `moy.sh TAG...` compare 6 scènes (ms par image) et vérifie
  que les images sont identiques.
- `hat.sh` / `hatf.sh NOM PRG SECONDES` : même programme sous Hatari, `hatf.sh` à cadence fixe 15.

## Résultats, ms par image

| Version | [SIM] rendu | [SIM] écran | [SIM] total | [H] écran | [H] coût total |
|---|---|---|---|---|---|
| référence | 12,87 | 15,53 | 28,40 | 11,5 | 39,8 |
| TCMOTS + SPR_RECIP | 12,28 | 12,37 | 24,65 | 15,2 | 43,8 |
| + CIELFIXE | 10,88 | 11,85 | 22,73 | 15,0 | 42,5 |

[H] : `hatf.sh`, 400 images, 800 pas de jeu dans les trois cas, jeu complet.

**Les deux outils se contredisent.** Le modèle annonce -20 %, Hatari +7 %. Le modèle donne
15,5 ms d'écran pour la référence, le vrai CT60 18,2 à 19,4 ms, Hatari 11,5 ms : Hatari
compte la ST-RAM trop bon marché, donc les écritures évitées y rapportent trop peu. C'est
l'explication probable, pas une preuve : seul le vrai CT60 tranche (CB-VIT-RCT60-01 à -03).

Rejeté : `essai_route_canon_rejete.diff` (un seul indice par couleur pour les bandes de la
route), 24,08 ms contre 22,73.

## Son entièrement au DSP (SNDDSP) et série CT60, 2026-12-22 15:10 (Paris)

Hatari, cadence fixe 15, son actif, 400 images [H] (le CT60 réel n'a rien mesuré encore) :

| version | coût ms/image | son ms/pas | plus long appel son | trous |
|---|---|---|---|---|
| son actuel (CBV0) | 40,3 | 2,88 | 4,9 ms | - |
| SNDDSP | 38,6 | 1,64 | (3,2 ms) | 0 |
| + TCMOTS + SPR_RECIP | 42,6 | 1,64 | 3,2 ms | 0 |
| + CIELFIXE | 41,5 | 1,65 | 3,2 ms | 0 |

Enregistrement de la sortie : tempo identique, aucun silence pendant la course. Hatari joue le
son DMA 8 bits 4 fois moins fort (x64 au lieu de x256) : l'écart de niveau vient de lui. Deux
versions à l'ancien son diffèrent entre elles autant que l'ancienne et la nouvelle (instants des
bruitages). Sortie du jeu propre (Pterm 0, DAC et DSP rendus).

Pistes écartées sans les programmer : garder le décor dessiné et le faire défiler (les deux couches
ne bougent ensemble que sur 5 à 8 % des images [SIM]) ; remplir le ciel en move16 (0,2 ms au mieux).
Pas encore essayé : ciel et décor en une passe (au plus 1,3 ms, et seulement quand ça défile).

## Écran 256 couleurs, image identique (ECR256), 2026-12-22 16:05 (Paris)

`couleurs.c` : 152 couleurs au plus par image, 8 700 images, trois conduites [SIM].

| version | rendu | écran | total [SIM] | longs écrits en ST-RAM |
|---|---|---|---|---|
| référence 16 bits | 12,87 | 15,53 | 28,39 | 15 500 |
| ECR256, blocs entiers | 12,88 | 12,62 | 25,49 | 8 500 |
| + SPR_RECIP + CIELFIXE + seuls les longs changés | 10,89 | 11,21 | 22,10 | 5 600 |

0 image différente sur 3 x 1500. [H] écran 15,9 ms contre 14,3 (CS2) et 10,8 (référence), 0 rangée
fausse sur 100 images, sortie propre. **Pourquoi Hatari dit le contraire :** il tourne ici à 28 MHz
mesurés, le vrai CT60 à 89 [RCT60] : le calcul y coûte trois fois trop par rapport aux écritures.

À savoir : bleu et rouge ont 5 bits, placés en haut des 6 du Videl.

## Sprites gardés tout agrandis (SPRCACHE), 2026-12-22 16:53 (Paris)

89 à 94 % de la surface des sprites est une forme déjà dessinée à la même taille [SIM]. Chaque forme est
gardée en Fast RAM en suites de points déjà colorés (`src/main/hwvideo/sprcache.inc`). La première fois,
elle est dessinée comme avant, puis préparée pendant l'attente de l'écran (`idle()`), quatre rangées à la
fois. Si le jeu n'attend jamais : une forme au plus par passe de dessin, dès la cinquième vue.

| version | rendu | écran | total [SIM] |
|---|---|---|---|
| ECR256 + SPR_RECIP + CIELFIXE | 10,89 | 11,21 | 22,10 |
| + SPRCACHE, formes préparées dans l'image | 9,99 | 11,19 | 21,18 |
| + SPRCACHE, formes préparées pendant l'attente | 9,07 | 11,16 | 20,24 |

La préparation n'est pas dans ces totaux : elle prend du temps d'attente. 0 image différente sur 3 x 1500,
et sur 1500 sans aucune attente (REPOS=0). Réserve occupée : 8 à 17 Mo, jamais vidée.
[H] même programme sans puis avec : 42,2 puis 36,4 ms par image, sprites 12,8 puis 6,3 ms.

**L'image isolée à 157 ms [H]** : les 254 couleurs étaient toutes prises et `collect()` relisait trois
images d'un coup. Le tri se fait maintenant à l'avance, pendant l'attente (`e256_idle()`) : pire image 66 ms
[H]. Il ne reste dans l'image que si le jeu n'attend jamais.
Rien de cette page n'a été vu sur le vrai CT60 depuis ECR256.

## Image composée en octets (OCTETS), 2026-12-22 (Paris, soir)

Avec ECR256 seul, le moteur dessine encore des numéros de couleur de 16 bits et la conversion cherche la
couleur d'écran de chaque point. Avec OCTETS, le décor, la route, les sprites et le texte sont dessinés
directement dans les couleurs d'écran, un octet par point (`src/main/atari/octets.hpp`, `octets.inc`,
`hwvideo/{fond8,tiles8,road8,sprcache8}.inc`). Demande ECR256, CIELFIXE et SPRCACHE ; VGA seulement.

| version | rendu | écran | total [SIM] | longs ST |
|---|---|---|---|---|
| référence 16 bits | 12,87 | 15,53 | 28,39 | 15 500 |
| ECR256 + SPRCACHE | 9,07 | 11,16 | 20,24 | 5 520 |
| + OCTETS | 8,53 | 7,45 | 15,97 | 5 720 |
| + premier dessin des sprites resserré | 8,23 | 7,45 | 15,68 | 5 720 |
| + couleurs numérotées par apprentissage | 8,24 | 6,96 | 15,20 | 4 960 |

Exactitude [SIM] : 0 image différente sur 3 x 1500, sur 1600 images prises dans les 15 étapes (`tout.sh`),
sur la pause et sur les textes déplacés du menu. [H] contrôle rangée par rangée : 0 fausse sur 100 images ; 36,4 puis 31,1 ms par image. Jamais vu sur le vrai CT60.

**Numérotation des couleurs** (`octets_pens.inc`) : un long d'écran porte deux des huit plans ; si deux
couleurs qui se remplacent ne diffèrent que dans peu de paires de plans, il y a moins à écrire. `appr.c`
apprend le numéro souhaité de chaque entrée de palette sur des images des 15 étapes (recuit simulé), `tab.py`
écrit la table. Choisie parmi six sur les six scènes du tableau : le gain ailleurs peut être un peu moindre.

Rejeté [SIM] : ne plus garder les couleurs affichées et tout convertir (16,84 : la moitié des groupes n'a pas
changé) ; grouper les couleurs par palette dans des blocs de 16 (aucun gain) ; chercher plus souvent les
couleurs libres (aucun gain). Il reste surtout l'attente de la ST-RAM, environ 3 ms par image.

## Route par aplats, conversion en deux temps, 2026-12-22 20:05 (Paris)

Branche `essai/pistes-2212`. [SIM] normal : le calcul continue pendant qu'une écriture part vers la ST-RAM.
[SIM] bloquant (`PLG=,serie=1 DS=s bash moy.sh TAG`) : chaque écriture arrête le calcul. Le vrai CT60 n'a pas
encore tranché entre les deux ; `tools/ct60/stovl2.cpp` le fera (le premier STOVL ne le pouvait pas : son
calcul passait lui-même par le bus). ms par image :

| version | [SIM] normal | [SIM] bloquant | [H] |
|---|---|---|---|
| OCTETS avant | 15,20 | 15,72 | 31,1 |
| + décor par lignes de tuiles + ROUTEPLATS | 13,89 | 14,41 | 29,6 |
| + C2P2 (repérer les groupes changés, puis convertir) | - | - | 30,6 |
| + C2PMOT (n'écrire que le plan changé) | 12,68 | 14,30 | 31,8 |

- ROUTEPLATS : une ligne de route de 320 points ne contient que 8 ou 9 aplats ; les 512 lignes du dessin de
  route sont gardées en listes d'aplats. Route 2,75 à 1,7 ms.
- C2P2 et C2PMOT restent des options, à garder ou non selon STOVL2 et une mesure du jeu sur le vrai CT60.
- Exactitude [SIM] : 0 image différente (3 conduites, sans attente, 15 étapes, pause, texte déplacé).
- La logique du jeu coûte 2,7 ms pour deux pas (`LOGIQUE=1 DS=l bash moy.sh TAG`).

Rejeté [SIM] : bandes de 8 ou 16 lignes composées puis converties (13,13 et 13,17 contre 12,77 ; branche
`essai/bandes8-rejete-2212`) ; raccourci pour 16 points de même couleur (12,77, aucun gain) ; lignes de route
gardées toutes faites (55 % déjà vues, gain estimé sous 0,3 ms) ; numéros de couleurs réappris avec le coût des
demi-écritures (12,68 à 12,76 contre 12,68).

## Viser 60 images par seconde, 2026-12-23 01:40 (Paris)

Même branche. À 60 images par seconde (`PAS=1`) il faut une image et un pas de jeu (1,36 ms) en moins de 16,7 ms.
Moyennes des six scènes, ms par image, [SIM] (bloquant = chaque écriture en ST-RAM arrête le calcul) :

| version | une image pour deux pas | bloquant | à 60 images/s |
|---|---|---|---|
| ROUTEPLATS | 13,89 | 14,41 | 14,25 |
| + C2PXOR | 13,12 | 13,60 | 13,30 |
| + texte gardé, lignes entières converties d'un coup | 12,95 | - | 13,12 |
| + ombres par mots longs, sprites non préparés resserrés | 12,77 | - | - |
| + tuiles : pas d'appel ni de test lent par tuile, tuile pleine d'un bloc | 12,41 | - | - |
| + route : tables de couleurs gardées | 12,33 | 12,80 | 12,53 |

- C2PXOR : l'écart entre les points nouveaux et ceux affichés donne exactement les plans à écrire ; la copie de
  l'écran en Fast-RAM ne sert plus. Seul le plan changé d'une paire est écrit (C2PLONG : toujours la paire,
  12,84 et 13,26 en bloquant). C2P2 et C2PMOT sont dépassés : ne plus les essayer.
- 87 % des images des six scènes tiennent dans 16,7 ms avec leur pas de jeu à 60 images/s, 74 % avec 10 % de
  marge ; ni le son ni les écarts du vrai CT60 ne sont comptés.
- [H] coût total 29,9 ms (29,6 avant) : conversion +1,2, le reste -0,9. Hatari ne lance qu'une instruction à la
  fois à 28 MHz et compte la mémoire presque gratuite, C2PXOR y perd. [HYPOTHÈSE] le vrai CT60 suit le modèle.
- Exactitude : 0 image différente [SIM] (mêmes séries), 0 fausse sur 500 [H].

## Hors de l'image : couleurs renumérotées, son, 2026-12-23 07:50 (Paris)

Même branche. ms par image, [SIM] :

| version | six scènes | six scènes jamais vues par les réglages | à 60 images/s | bloquant |
|---|---|---|---|---|
| C2PXOR (plus haut) | 12,33 | 12,35 | 12,54 | 12,80 |
| + PENS_MOVE, ancienne table de numéros | 12,29 | 12,26 | - | - |
| + PENS_MOVE, table réapprise | 12,14 | 12,04 | 12,19 | 12,62 |

- PENS_MOVE : 60 % des couleurs ne recevaient pas le numéro qui coûte le moins d'écritures, une autre l'occupait
  encore. Dès qu'il se libère, la couleur y passe, une par image au plus et pendant les attentes. La table
  réapprise seule ne rapportait rien (12,40 contre 12,35 sur les scènes neuves) : elle ne sert qu'avec PENS_MOVE.
  Ramasser les numéros libres plus tôt (PENS_GC=40) perd un peu.
- SNDPAIR : quand le DSP a ses deux registres vides (ISR bit 2), deux mots de son partent pour une seule question.
  [H] 1309 ms de son contre 1326 pour 804 pas, 0 coupure. Gain attendu sur le vrai CT60 environ 0,1 ms par pas
  [estimation], jamais entendu sur la machine.
- Logique du jeu 1,36 ms par pas, sans point chaud (le plus gros, do_sprite, 0,17).
- Sans aucun temps d'attente pour préparer les sprites, l'image à 60 images/s passe de 12,5 à 14,0 ms (avant PENS_MOVE).
- Exactitude : 0 image différente sur 4 x 1500, 1600 sur 15 étapes, 450 en pause, 750 au menu [SIM].
  [H] 29,9 ms, pire 65 ms, inchangé. PRG par défaut inchangé (md5 7448b012).

## Pistes inhabituelles, 2026-12-23 10:10 (Paris)

Six scènes habituelles / six scènes neuves (`neuf.sh`), à 60 images/s, ms par image, [SIM] :

| essai | habituelles | neuves | décision |
|---|---|---|---|
| départ (PENS_MOVE) | 12,19 | 11,59 | |
| ECRANS6 : six écrans, reprise de celui qui a les mêmes bandes de route | 11,92 | 11,58 | gardé |
| un seul écran, écrit derrière le faisceau (borne, sans la synchronisation) | 11,50 | 11,22 | à faire, demande le vrai CT60 |
| BANDEPAL : bandes de la route par échange de couleurs | 12,28 | - | écarté (branche essai/bandepal-rejete-2312) |
| défilement matériel du décor (Phase Scroll, borne, écritures seules) | -3 % en moyenne | - | écarté |

- ECRANS6 : l'écran 256 couleurs n'occupe que la moitié de la place réservée pour le 16 bits, six écrans tiennent
  donc dans la même ST-RAM (+ 0,4 Mo de Fast-RAM). Les bandes de la route reviennent au bout de quelques images,
  selon la vitesse (`bandes.py`) : reprendre l'écran de cet âge évite de les réécrire. À 30 images/s :
  12,06 contre 12,14. Prendre à chaque fois le meilleur écran du moment ne marche pas : les autres vieillissent
  et ne servent plus jamais ; il faut choisir un âge et faire tourner les écrans.
- Faisceau : écrire dans l'écran affiché ne laisse qu'une image d'écart. À 30 images/s c'est perdant (12,42 contre
  12,14). Il faut commencer après la ligne 129 environ et avant la VBL, sinon l'image se déchire : l'écran caché
  reste le secours.
- BANDEPAL : 28 % de zones changées en moins sur la moitié basse à 60 images/s, mais les lignes blanches ne peuvent
  plus partager la couleur de la route, il y a plus de morceaux à dessiner.
- Exactitude ECRANS6 : 0 image différente (mêmes séries) [SIM], 0 fausse sur 500 [H] ; 29,9 ms, 0 coupure de son [H].

## Écrire derrière le faisceau (FAISCEAU), 2026-12-23 10:32 (Paris)

Option `-DFAISCEAU` (avec ECRANS6), à 60 images/s seulement. JAMAIS ESSAYÉE SUR LE VRAI CT60.

| à 60 images/s, ms par image [SIM] | habituelles | neuves |
|---|---|---|
| ECRANS6 | 11,91 | 11,56 |
| + FAISCEAU (attentes non comptées) | 11,50 | 11,21 |

- Principe : la nouvelle image est écrite dans l'écran affiché, chaque ligne après le passage du faisceau et avant
  son retour. Elle apparaît une VBL plus tôt qu'avec un écran caché. La position vient du temps écoulé depuis la
  VBL (Timer C), pas du compteur vidéo.
- La boucle y passe après 60 images de suite prêtes à temps, et revient aux écrans cachés dès qu'une image manque sa
  VBL ; l'attente avant un nouvel essai double à chaque fois. Entrer saute une image, sortir en garde une deux VBL.
- `tools/ct60/faisceau/simule.py` fait tourner le vrai vsync.cpp avec une horloge et un faisceau simulés : 0 tranche
  déchirée sur 2,4 millions, que la VBL tombe au début ou à la fin du retour vertical. La première marge (1,95 ms)
  était trop courte de 26 us, l'essai l'a montré.
- [H] Hatari est trop lent pour 60 images/s. Avec `-DFAISCEAU_TOUT` (essai, toutes cadences) à 15 images/s :
  286 images écrites ainsi, 1 manquée, 0 déchirure d'après les heures relevées, 0 coupure de son. Hatari ne montre
  pas les déchirures lui-même, et ROWCHECK est trop lent pour contrôler ce mode : il n'a vérifié que les écrans cachés.
- Au journal : BEAM pictures / missed / torn / stalls. À régler sur la machine : `beam_last` (vsync.cpp).
- Exactitude [SIM] : 0 image différente, avec du travail d'attente entre le dessin et l'écriture.
- Correction ECRANS6 : avec six écrans et peu d'attente, les 254 numéros de couleurs pouvaient manquer (8 images
  approchées sur 1600 dans le parcours des 15 étapes). Seuls les trois derniers écrans protègent maintenant leurs numéros.

## Dans la version normale, et nouvelles pistes, 2026-12-23 11:54 (Paris)

STurm, 23/12 : « intègre les améliorations et optimise encore ». `build_atari.sh` met maintenant toutes ces options
dans CB060.TOS ; `CLASSIQUE=1` donne l'ancienne version, à l'octet près (md5 7448b012). CB030.TOS ne change pas.
FAISCEAU y est, mais dort tant que `beam=1` n'est pas dans outrun.ini. RIEN DE TOUT CELA N'A ENCORE TOURNÉ SUR LE VRAI CT60.

| piste, ms par image à 60 images/s [SIM] | habituelles | neuves | |
|---|---|---|---|
| avant (avec FAISCEAU) | 11,50 | 11,21 | |
| TEXTE_GARDE : le texte inchangé n'est ni effacé, ni redessiné, ni comparé | 11,34 | 10,83 | gardé |
| le même sans FAISCEAU (réglage par défaut) | 11,77 | - | (11,91 avant) |
| liste des longs de chaque ligne de texte | 11,78 | - | écarté : plus de mémoire à lire que les caractères |
| ROUTE_ECART : ne pas comparer les blocs de route de même couleur dans l'écran visé | 11,73 | - | écarté : 11 % de blocs en moins, tenir les comptes coûte plus |
| C2PUNI : planches toutes prêtes pour les blocs d'une seule couleur | 11,33 | - | écarté : trop peu de blocs changés sont unis |
| sprites et décor compilés par GCC 13 au lieu de 4.6.4 | -1,4 % (avec la route, [H] : 29,9 -> 29,2) | - | écarté : un second compilateur pour si peu |

- Exactitude : 0 image différente, 4 x 1500, 15 étapes, menu, pause, et dans chaque réglage d'outrun.ini, en VGA et en
  RGB (`reglages.sh`). `road_hres=1` n'a plus d'effet : la route par morceaux unis est complète et coûte moins.
- RGB (écran 16 bits) : 40,2 -> 31,3 ms par image [H], grâce aux sprites gardés, au ciel fixe et au son sur DSP.
- GCC 4.6.4 et 13 se mélangent si le second est lancé avec `-D_GLIBCXX_USE_CXX11_ABI=0` (taille de std::string).

## Images trop longues et à-coups, 2026-12-23 14:05 (Paris)

STurm, 23/12 : « Pas de saccades ? » Mesuré image par image sur trois conduites (10 800 images, 60 images/s) [SIM],
puis la règle AUTO rejouée avec ces coûts (`auto.py`, logique et son ajoutés). Deux familles d'images longues :
les virages chargés (16 à 23 ms, plusieurs dizaines de suite) et des pointes (30 à 44 ms) au changement de décor
et sur la grille de départ, où les sprites ne sont pas encore prêts.

| | avant | après |
|---|---|---|
| pire image | 44 ms | 34 ms |
| grille de départ, moyenne | 28,9 ms | 25,9 ms |
| moyenne des six scènes | 11,77 | 11,67 |
| images en retard à 30 images/s fixes, temps x 1,18 | 44 sur 5 400 | 0 |
| changements de cadence AUTO par minute (x 1 / x 1,18) | 7,3 / 3,3 | 3,7 / 2,0 |
| à-coups par minute (x 1 / x 1,18) | 11,3 / 6,0 | 5,7 / 3,3 |

- DIRECT2 : un sprite pas encore prêt est dessiné sans division (deux par ligne) et lit une seule table au lieu de
  trois (2 Mo de Fast-RAM) ; le choix du numéro d'une nouvelle couleur commence par les plus proches.
- AUTO_CALME : si 60 images/s ne tient pas 20 s après une montée, la montée suivante attend deux fois plus (3 s, 6 s...
  une minute au plus). Prix : la part du temps passée à 60 images/s baisse de 35 à 28 % (x 1).
- Garder une image d'avance de plus à 60 images/s (vsync_lat 2) : essayé dans auto.py, presque rien, écarté.
- Exactitude : 0 image différente, mêmes séries que ci-dessus.
- [H] Hatari, 400 images : en retard 8 -> 1 à 15 images/s fixes ; AUTO 18,9 -> 19,2 images/s ; RGB sans retard ; 0 coupure de son ;
  ROWCHECK 0 fausse sur 400. Essayée aussi entre 30, 20 et 15 images/s, la règle AUTO_CALME faisait perdre 10 % : gardée pour 60 / 30 seulement.

## Réécritures pour le 68060, 2026-12-23 22:20 (Paris)

Scènes chargées = 534-552, 1808-1822, 3296-3306 (conduite 0), 1978-1990, 3500-3520, 700-720 (conduite 2), une image
par pas de jeu, sans logique ni son. Tout [SIM], ms par image.

| | scènes chargées | six scènes à 60/s | scènes jamais réglées |
|---|---|---|---|
| avant (703b060) | 18,88 | 11,67 | 11,14 |
| + DIRECT3 : sprite pas encore prêt dessiné d'un bout à l'autre en assembleur (spr8_asm.inc) | 18,23 | - | - |
| + C2PAHEAD=2 : les deux groupes suivants lus AVANT d'écrire à l'écran | 16,82 | - | - |
| + ombres en assembleur, tuiles rangées sur 9 lignes de cache | 16,66 | - | - |
| + route sans champ de bits | 16,63 | 10,65 | 10,45 |

- C2PAHEAD : une lecture hors cache attend que toutes les écritures en ST-RAM soient finies. Lire la suite d'abord
  laisse le 060 comparer et tourner le groupe suivant pendant ces écritures. Quatre instructions. Ne sert que si la
  ST-RAM est « imprécise » : si chaque écriture bloque (`serie=1`), 19,68 devient 19,01 au lieu de 18,88 et 16,63.
- MODE_ST, `st_buffer=1` (éteint) : passe les pages des écrans du mode 2 au mode 3 du MMU, remis à la sortie. Ligne
  STMODE du journal : mode trouvé. [H] sans MMU : mode -1, rien n'est touché. Jamais essayé en vrai.
- ORDRE_BITS : sprite_copy() lisait 512 compteurs, un par ligne de cache. Un pas de jeu 2,81 à 2,55 ms.
- FPU : pas essayé dans le jeu. Zoom : la position doit redevenir un entier à chaque point, plus cher que
  addition + décalage. Remplissages : 2 cycles par 16 points au mieux, 0,03 ms de route par image [estimation], et un
  nombre à virgule ne transporte pas toutes les suites d'octets sans les changer.
- Écarté : une fonction par ligne de sprite (19,39, l'appel coûte plus que la boucle ne gagne) ; plus de sprites
  préparés d'avance (SPLATE 0 ou 1, budget 2 ou 1000 : 20,71 à 21,99 contre 20,82, sans temps libre).
- Exactitude : 0 image différente (4 x 1500, 15 étapes 1600, pause 450, menu 750, réglages VGA et RGB). ROWCHECK
  0 / 400 [H]. CB030 (779016a4) et CLASSIQUE=1 (7448b012) inchangés.
- [H] VGA 29,7 à 28,3 ms ; RGB 31,1 ; aucune image en retard ; 0 manque de son.

## Route et lignes partielles, 2026-12-23 22:20 à 22:25 (Paris)

- ROUTE_ASM : les aplats d'une ligne de route en assembleur, tout dans les registres. 16,63 à 16,51.
- C2PCOLS : les groupes changés d'une ligne traités en un appel au lieu d'un par suite de groupes, et la lecture
  d'avance (C2PAHEAD) saute ceux qui ne sont pas à faire. 16,51 à 16,41 ; décor fixe (700-720) 11,05 à 10,55.
- Écarté : draw() (sprites déjà prêts) en assembleur, 16,61 contre 16,63 : ce sont les lectures de la mémoire qui
  coûtent, pas les instructions. Début d'aplat écrit non aligné, en C : 16,65.
- Exactitude : 0 image différente (4 x 600, 15 étapes 1600, pause 450, menu 750). CB030 inchangé (779016a4).
- [H] VGA 28,3 à 27,6 ms, RGB 31,1 ; `vrate=30` : 30 images/s tenues dans Hatari sur la première étape.

## Nouvelle passe et revue des techniques, 2026-12-26 (Paris)

STurm, 26/12 00:16 : « Et regagne encore en vitesse, repasse en revue toutes les techniques connues ». Tout [SIM] sauf
mention. Nouvelle mesure, plus large : `large.sh REPOS TAG` (trois conduites entières, une image sur 25, 324 images ;
REPOS = tours de temps libre, 30 à 60 images/s, 100 à 30). Point de départ : 10,29 ms en moyenne, 16,50 pour les 10 %
les plus lourdes. Une image attend la mémoire 3,6 ms et la ST-RAM 1,2 ms ; mauvais sauts 0,75 ms.

| essai de cette passe | moyenne | 10 % lourdes | verdict |
|---|---|---|---|
| départ (R=30 / R=100) | 10,29 / 10,18 | 16,50 / 16,11 | |
| sprites gardés par ligne, zooms à venir devinés | 10,31 / 10,20 | 16,33 / 15,94 | écarté |
| temps libre 2,5 fois moins cher | 10,28 / 10,27 | 16,43 / 16,34 | écarté |
| 4 lignes lues d'avance (`read_ahead=4`), à la place de C2PAHEAD | 10,18 / 10,08 | 16,16 / 15,82 | gardé |

- `read_ahead` (C2PBLOC) : gagne si une lecture hors cache attend TOUTES les écritures en attente, perd 0,4 ms si elle
  n'attend que l'écriture en cours, 0,15 ms si chaque écriture bloque. Les mesures du vrai CT60 désignent le premier cas,
  voir « Calage » plus bas. Avec le modèle calé : scènes lourdes 14,11 à 13,99, 10 % lourdes 13,97 à 13,81, moyenne
  inchangée (8,79 / 8,81). Petit gain, seulement là où il compte. `read_ahead=0` : aucune lecture d'avance.
- Exactitude : 0 image différente (4 x 1500, 15 étapes 1600, pause 450, menu 750, réglages VGA et RGB).
- Route : 48 à 54 % des lignes ont la même géométrie qu'à l'image d'avant, 42 à 47 % sont identiques. Rien à en tirer :
  les sprites ont été dessinés par-dessus, et ROUTE_ECART (même idée côté écran) perdait déjà.

| technique connue | état | mesure ou raison |
|---|---|---|
| suivi des modifications par écran, delta | en service | C2PXOR, ECRANS6 |
| lire avant d'écrire à l'écran | en service | C2PAHEAD : -1,4 ms ; puis C2PBLOC, 4 lignes à la fois |
| sprites prêts d'avance en Fast-RAM | en service | SPRCACHE |
| route par morceaux unis, assembleur | en service | ROUTEPLATS, ROUTE_ASM |
| ciel et texte redessinés seulement s'ils changent | en service | CIELFIXE, TEXTE_GARDE |
| son calculé par le DSP | en service | SNDDSP |
| écriture derrière le faisceau | réglage `beam=1`, éteint | -0,5 ms, à juger sur la machine |
| mode d'accès du MMU | réglage `st_buffer=1`, sans objet | le CT60 de STurm est déjà en mode 0, tampon d'écriture actif [RCT60] |
| défilement par l'adresse Videl | écarté | route et décor bougent autrement à chaque ligne |
| palettes par bandes, cycle de couleurs | écarté | essai/bandepal-rejete-2312 |
| dessin par bandes de 4 ou 8 lignes | écarté | plus lent |
| MOVE16 | écarté | 0,2 ms au plus, sur les aplats [estimation] |
| FPU pour zooms et remplissages | écarté | 0,03 ms [estimation] |
| BLiTTER, DSP pour l'image | non essayé en vrai | passent par la ST-RAM ou le port hôte, plus lents que le 060 ; à mesurer [HYPOTHÈSE] |
| sprites compilés (une suite d'instructions par forme) | non essayé | plus de mémoire à lire que les points, or c'est elle qui freine [HYPOTHÈSE] |
| décor sans sprite converti dès qu'il est dessiné | non essayé | 0,3 ms au mieux [estimation], gros remaniement |
| GCC 13 | écarté | 1 à 2 % |

### Calage du modèle sur de vraies mesures du CT60

Deux journaux du vrai CT60 existaient déjà : STOVL (CB-STOVL-RCT60-02, 17/11) et ISOBENCH 0.1 (projet CyberR). DEFIL 1.1 à
1.3a (CyberR, 3 au 5/11) donne aussi le réglage du MMU : pages de la ST-RAM en CM=0 (écriture directe), Fast-RAM en
copyback, CACR A0808000 (tampon d'écriture actif). `calage/cal.cpp` rejoue ces essais dans le modèle (`cal.sh ",miss=10,push=3,st=42"`).

| essai, ms | vrai CT60 | attend tout | attend l'écriture en cours | chaque écriture bloque |
|---|---|---|---|---|
| conversion 640x480 vers l'écran (st=56) | 66,9 | 60,7 | 48 | 62 [estimation] |
| copie 300 Ko vers l'écran (st=56) | 53,5 | 51,3 | 48 | 52 [estimation] |
| conversion du jeu, part de l'écran (G - H, st=42) | 4,1 | 5,1 | 5,1 | 6,6 |

- La première ligne exclut la simple attente de l'écriture en cours, la troisième exclut le blocage : le calcul continue pendant les écritures, une lecture
  hors cache attend qu'elles soient toutes finies. C'est l'hypothèse du modèle depuis le début.
- Un long écrit en ST-RAM coûte 42 cycles dans STOVL et 56 en 640x480 256 couleurs : le Videl prend le reste. Notre
  écran 320 points 256 couleurs lit 320 octets par ligne : 42 est le plus probable [HYPOTHÈSE], le modèle comptait 56.
- Avec miss=10, push=3, st=42 : 8,8 ms par image en moyenne au lieu de 10,2, sans logique ni son. Mais la conversion vers la
  Fast-RAM (H) sort à 13,6 ms contre 18,0 en vrai, et la conversion 640x480 9 % trop vite : compter jusqu'à 25 % de plus.
- [H] Hatari, 400 images : VGA 27,7 à 28,0 ms (sa mémoire est presque gratuite, lire d'avance n'y rapporte rien), RGB 31,3,
  aucune image en retard. CB030 (779016a4) et CLASSIQUE=1 (7448b012) inchangés.
- Hatari peut planter en RGB au changement de mode (son propre affichage, `ConvGen_Convert`, y compris avec un programme
  d'avant cette passe) : lancer avec `--borders false`.
