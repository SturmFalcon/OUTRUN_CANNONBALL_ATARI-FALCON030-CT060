| FOBANC : routines 68030 du banc Fallout (syntaxe gas, registres %).
| c2p_rect(chunky, pas_chunky, ecran, pas_ecran, groupes, lignes)
| Convertit des pixels 8 bits « chunky » (1 octet par pixel, comme le moteur de Fallout) en écran Falcon 8 plans
| entrelacés : chaque groupe de 16 pixels = 16 octets chunky -> 8 mots (plan 0 à plan 7).
| Transposition par 5 échanges de bits (10 fusions par groupe), sans table.
        .text
        .globl  c2p_rect
c2p_rect:
        movem.l %d2-%d7/%a2-%a4,-(%sp)
        move.l  40(%sp),%a0             | chunky
        move.l  44(%sp),%a2             | pas chunky (octets)
        move.l  48(%sp),%a1             | écran
        move.l  52(%sp),%a3             | pas écran
        move.l  56(%sp),%d6             | groupes de 16 pixels par ligne
        move.l  60(%sp),%d7             | lignes
        move.l  %d6,%d5
        lsl.l   #4,%d5
        sub.l   %d5,%a2                 | saut de fin de ligne
        sub.l   %d5,%a3
        subq.l  #1,%d6
        subq.l  #1,%d7
        move.l  %d6,%a4
.Lligne:
        move.l  %a4,%d6
.Lgroupe:
        movem.l (%a0)+,%d0-%d3
        | 1 : v1/v0 et v3/v2, décalage 4, $0F0F0F0F
        move.l  %d1,%d4
        lsr.l   #4,%d4
        eor.l   %d0,%d4
        and.l   #0x0f0f0f0f,%d4
        eor.l   %d4,%d0
        lsl.l   #4,%d4
        eor.l   %d4,%d1
        move.l  %d3,%d4
        lsr.l   #4,%d4
        eor.l   %d2,%d4
        and.l   #0x0f0f0f0f,%d4
        eor.l   %d4,%d2
        lsl.l   #4,%d4
        eor.l   %d4,%d3
        | 2 : v2/v0 et v3/v1, décalage 8, $00FF00FF
        move.l  %d2,%d4
        lsr.l   #8,%d4
        eor.l   %d0,%d4
        and.l   #0x00ff00ff,%d4
        eor.l   %d4,%d0
        lsl.l   #8,%d4
        eor.l   %d4,%d2
        move.l  %d3,%d4
        lsr.l   #8,%d4
        eor.l   %d1,%d4
        and.l   #0x00ff00ff,%d4
        eor.l   %d4,%d1
        lsl.l   #8,%d4
        eor.l   %d4,%d3
        | 3 : v2/v0 et v3/v1, décalage 1, $55555555
        move.l  %d2,%d4
        lsr.l   #1,%d4
        eor.l   %d0,%d4
        and.l   #0x55555555,%d4
        eor.l   %d4,%d0
        add.l   %d4,%d4
        eor.l   %d4,%d2
        move.l  %d3,%d4
        lsr.l   #1,%d4
        eor.l   %d1,%d4
        and.l   #0x55555555,%d4
        eor.l   %d4,%d1
        add.l   %d4,%d4
        eor.l   %d4,%d3
        | 4 : v0/v2 et v1/v3, décalage 16 : mot fort de v0 <-> mot faible de v2
        swap    %d0
        move.w  %d0,%d4
        move.w  %d2,%d0
        move.w  %d4,%d2
        swap    %d0
        swap    %d1
        move.w  %d1,%d4
        move.w  %d3,%d1
        move.w  %d4,%d3
        swap    %d1
        | 5 : v0/v2 et v1/v3, décalage 2, $33333333
        move.l  %d0,%d4
        lsr.l   #2,%d4
        eor.l   %d2,%d4
        and.l   #0x33333333,%d4
        eor.l   %d4,%d2
        lsl.l   #2,%d4
        eor.l   %d4,%d0
        move.l  %d1,%d4
        lsr.l   #2,%d4
        eor.l   %d3,%d4
        and.l   #0x33333333,%d4
        eor.l   %d4,%d3
        lsl.l   #2,%d4
        eor.l   %d4,%d1
        | plans 0-1 = v1, 2-3 = v3, 4-5 = v0, 6-7 = v2
        move.l  %d1,(%a1)+
        move.l  %d3,(%a1)+
        move.l  %d0,(%a1)+
        move.l  %d2,(%a1)+
        dbra    %d6,.Lgroupe
        add.l   %a2,%a0
        add.l   %a3,%a1
        dbra    %d7,.Lligne
        movem.l (%sp)+,%d2-%d7/%a2-%a4
        rts

| copie_movem(source, destination, octets multiple de 40)
        .globl  copie_movem
copie_movem:
        movem.l %d2-%d7/%a2-%a6,-(%sp)
        move.l  48(%sp),%a0
        move.l  52(%sp),%a1
        move.l  56(%sp),%d0
        divu.l  #40,%d0
        subq.l  #1,%d0
        move.l  %d0,-(%sp)
1:      movem.l (%a0)+,%d1-%d7/%a2-%a4
        movem.l %d1-%d7/%a2-%a4,(%a1)
        lea     40(%a1),%a1
        subq.l  #1,(%sp)
        bpl.s   1b
        addq.l  #4,%sp
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts

| remplit_movem(destination, octets multiple de 40) : met à zéro
        .globl  remplit_movem
remplit_movem:
        movem.l %d2-%d7/%a2-%a6,-(%sp)
        move.l  48(%sp),%a1
        move.l  52(%sp),%d0
        add.l   %d0,%a1
        divu.l  #40,%d0
        subq.l  #1,%d0
        moveq   #0,%d1
        moveq   #0,%d2
        moveq   #0,%d3
        moveq   #0,%d4
        moveq   #0,%d5
        moveq   #0,%d6
        moveq   #0,%d7
        move.l  %d1,%a2
        move.l  %d1,%a3
        move.l  %d1,%a4
1:      movem.l %d1-%d7/%a2-%a4,-(%a1)
        subq.l  #1,%d0
        bpl.s   1b
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts

| calcul(n) : boucle de registres sans mémoire (témoin : ne doit pas dépendre du Videl)
        .globl  calcul
calcul:
        move.l  4(%sp),%d0
        moveq   #0,%d1
1:      add.l   %d0,%d1
        add.l   %d1,%d1
        eor.l   %d0,%d1
        add.l   %d0,%d1
        subq.l  #1,%d0
        bne.s   1b
        move.l  %d1,%d0
        rts

| ---------------------------------------------------------------- ajouts PCVUE (68060)
| copie_move16(source, destination, octets multiple de 64) : adresses alignées sur 16, Fast RAM -> Fast RAM seulement
        .globl  copie_move16
copie_move16:
        move.l  4(%sp),%a0
        move.l  8(%sp),%a1
        move.l  12(%sp),%d0
        lsr.l   #6,%d0
        subq.l  #1,%d0
1:      move16  (%a0)+,(%a1)+
        move16  (%a0)+,(%a1)+
        move16  (%a0)+,(%a1)+
        move16  (%a0)+,(%a1)+
        subq.l  #1,%d0
        bpl.s   1b
        rts

| copie_long(source, destination, octets multiple de 16) : move.l simple (comparaison 060)
        .globl  copie_long
copie_long:
        move.l  4(%sp),%a0
        move.l  8(%sp),%a1
        move.l  12(%sp),%d0
        lsr.l   #4,%d0
        subq.l  #1,%d0
1:      move.l  (%a0)+,(%a1)+
        move.l  (%a0)+,(%a1)+
        move.l  (%a0)+,(%a1)+
        move.l  (%a0)+,(%a1)+
        subq.l  #1,%d0
        bpl.s   1b
        rts

| ---------------------------------------------------------------- interruption VBL
| À chaque VBL : si vbl_demande != 0, écrit les 256 couleurs de vbl_pal et l'adresse vbl_base dans le Videl
| (pendant le retour de trame : écran et palette changent ensemble à l'image suivante), puis enchaîne sur le TOS.
        .globl  vbl_pcvue, vbl_ancien, vbl_demande, vbl_pal, vbl_base, vbl_compte
vbl_pcvue:
        tst.w   vbl_demande
        beq.s   2f
        movem.l %d0/%a0-%a1,-(%sp)
        lea     vbl_pal,%a0
        lea     0xffff9800.w,%a1
        move.w  #255,%d0
1:      move.l  (%a0)+,(%a1)+
        dbra    %d0,1b
        move.l  vbl_base,%d0
        swap    %d0
        move.b  %d0,0xffff8201.w        | octet fort d'abord (l'écrire remet l'octet bas à 0 sur STE)
        move.l  vbl_base,%d0
        lsr.w   #8,%d0
        move.b  %d0,0xffff8203.w
        move.l  vbl_base,%d0
        move.b  %d0,0xffff820d.w
        clr.w   vbl_demande
        movem.l (%sp)+,%d0/%a0-%a1
2:      addq.l  #1,vbl_compte
        move.l  vbl_ancien,-(%sp)
        rts

        .bss
        .balign 4
vbl_ancien:  .space 4
vbl_base:    .space 4
vbl_compte:  .space 4
vbl_demande: .space 2
        .balign 4
vbl_pal:     .space 1024
