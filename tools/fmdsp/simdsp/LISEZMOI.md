# Contrôle du son joué par le DSP (22/12/2026)

`snd_dsp.asm` calcule la FM, ajoute les bruitages PCM et joue le résultat. Contrôle sans Falcon :

1. `sndhook.cpp` : le vrai jeu tourne sous qemu-m68k et enregistre, pas par pas, les mots envoyés
   au DSP et le son de référence (émulations d'origine du YM2151 et du SegaPCM).
2. `sim.cpp` : le cœur DSP de Hatari rejoue ces mots avec une horloge de convertisseur à 12293 Hz
   et un 68060 qui regarde le DSP 60 fois par seconde, puis compare chaque échantillon joué.

`dsp_core.c`, `dsp_cpu.c` et `dsp_disasm.c` viennent des sources de Hatari (GPL), non copiées ici.
Chemins écrits en dur (`/home/user/w`). Les ROM ne sont pas dans le dépôt.

Résultat [SIM] : 4 morceaux, 3001 pas chacun, 9,84 millions d'échantillons, 0 faux, aucun trou pendant
le jeu, voies gauche et droite dans l'ordre. Calcul moyen 20,6 à 22,5 ms par pas de 33,3 ms, pointes
jusqu'à 53 ms absorbées par l'avance (2000 mots, 81 ms). Il tient encore à 28 MHz au lieu de 32 ;
à 25 MHz un des deux morceaux essayés déborde.

`ecr.cpp` (compilé comme `sim.cpp`) : vérifie que le programme n'écrit rien dans X:$3E00-$3FFF,
où le système garde son chargeur de programmes DSP (P:$7EA9 = X:$3EA9). Résultat : 0 mot écrasé.
