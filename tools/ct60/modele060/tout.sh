# tout.sh TAG REF : 15 etapes, pause/quitter, texte deplace
cd /home/user/w/m; T=$1; R=$2
for t in $T $R; do
echo "TOUT=1 SAUTE=1 SANSTEMPS=1 CRCP=1 timeout 110 qemu-m68k -cpu m68040 ./h_$t 0 40000 1 2 > v_$t.tout 2>/dev/null"
echo "PAUSE=1 CRCP=1 timeout 110 qemu-m68k -cpu m68040 ./h_$t 0 900 0 2 > v_$t.pause 2>/dev/null"
echo "MENU=1 CRCP=1 timeout 110 qemu-m68k -cpu m68040 ./h_$t 0 1500 2 2 > v_$t.menu 2>/dev/null"
done | xargs -P4 -I{} sh -c '{}'
for k in tout pause menu; do echo "$k : $(diff <(grep ^P v_$T.$k) <(grep ^P v_$R.$k) | grep -c '^>') differentes / $(grep -c ^P v_$T.$k) (ref $(grep -c ^P v_$R.$k))"; done
