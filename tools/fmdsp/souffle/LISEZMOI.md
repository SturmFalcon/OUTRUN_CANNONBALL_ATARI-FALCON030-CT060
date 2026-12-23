# Le souffle dans la musique (23/12/2026, 22 h 45, heure de Paris)

STurm entend du souffle dans la vidéo Hatari. Deux causes mesurées :

1. Dans le jeu : le SegaPCM lit la batterie (12 à 24 kHz) en prenant l'échantillon le plus proche, à
   12292 Hz au lieu de 31 kHz sur la borne. Les aigus se replient en souffle.
2. Dans la vidéo seulement : Hatari sort le son 12292 Hz sans filtre, donc avec des images au-dessus
   de 6,1 kHz (-31 dB environ). Le convertisseur du Falcon est censé les filtrer [HYPOTHÈSE].

Correction (`-DPCMFIN`, `CB060.TOS`) : au démarrage, les sons PCM sont recopiés à 4 fois leur
fréquence à travers un filtre passe-bas (1,5 Mo). La lecture garde la même boucle. Les sons lents
(delta < 96 : moteur, foule) sont joués comme avant. `pcm_raw=1` rend l'ancien son.

Bruit / son de la batterie seule, par rapport à une lecture idéale, 3 morceaux de 67 s [SIM] :

| Bande | Avant | x2 | x4 (retenu) | x8 |
|---|---|---|---|---|
| 0,1-1 kHz | -17 dB | -24 | -30 | -36 |
| 1-2 kHz | -11 à -13 | -19 à -20 | -24 à -26 | -29 à -30 |
| 2-4 kHz | -10 | -15 à -16 | -21 | -26 |
| 4-5,8 kHz | -8 à -9 | -10 à -12 | -11 à -14 | -11 à -15 |

Outils : `reghook.cpp` (remplace `sndhook.cpp`, note les registres YM et PCM à chaque pas ;
`YM2151::write_reg` doit appeler `reg_log`), `ren.cpp` (rejoue les registres à toute fréquence ;
mode 435 = table x4 coupée à 0,35), `res2.py` (compare). Chemins écrits en dur.
Reste : le repliement de la FM elle-même (faible, sous la batterie), non traité.

Vérifications : vitesse identique avant / après, 27,6 ms par image, 0 en retard [H] ; ordres envoyés
au son identiques ; vrai code 68k = modèle à l'arrondi près ; CB030 (779016a4) et CLASSIQUE=1
(7448b012) inchangés. Pas encore écouté par STurm ni essayé sur le vrai CT60.

## Le moteur (23 h 15)

STurm entend encore du souffle après cette correction. Mesuré son par son (`src.py`) : le bruit
continu entre 2 et 6 kHz vient de l'échantillon du moteur (banque 1, 0x000-0x6FF, en boucle), 10 dB
au-dessus de tous les autres sons. Il est ainsi sur la borne. `engine_soft=1` le coupe vers 2 kHz :
effets et batterie passent de -35 / -34 dB à -44 / -45 dB (2-4 / 4-6 kHz, médiane, vrai code) [SIM].
0 par défaut : STurm a choisi le moteur original (23/12, 23 h 44). `ren3.cpp` : VAR=0 normal, 1 moteur adouci, 2 sans moteur.
