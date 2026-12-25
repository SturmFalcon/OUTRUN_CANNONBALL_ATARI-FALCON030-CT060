# optx.sh TAG REF : memes images dans chaque reglage, en VGA et en RGB
cd /home/user/w/m
for t in $1 $2; do for o in base vs67 vs50 hres nosh nosc; do echo "2 $o $t"; done; echo "1 base $t"; echo "1 vs67 $t"; done |
xargs -P4 -L1 sh -c 'MON=$0 INI=ini/$1.ini CRCP=1 REPOS=100 timeout 100 qemu-m68k -cpu m68040 ./h_$2 0 1200 2 2 > x_$2.$0.$1 2>/dev/null'
for k in 2.base 2.vs67 2.vs50 2.hres 2.nosh 2.nosc 1.base 1.vs67; do echo "$k : $(diff <(grep ^P x_$1.$k) <(grep ^P x_$2.$k) | grep -c '^>') differentes / $(grep -c ^P x_$1.$k) $(grep -c ^P x_$2.$k) $(tail -1 x_$1.$k | cut -c1-60)"; done
