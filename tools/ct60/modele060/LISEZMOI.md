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
