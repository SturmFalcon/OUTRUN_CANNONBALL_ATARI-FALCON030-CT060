# exact.sh TAG : 3 conduites + sans attente, compare a la reference (N1 = pas max, 3000)
cd /home/user/w/m; T=$1; N=${N1:-3000}
for v in "0 400" "1 400" "2 400" "2 0" ; do echo "$T $v $N"; done | xargs -P4 -L1 sh -c 'REPOS=$2 CRCP=1 timeout 100 qemu-m68k -cpu m68040 ./h_$0 0 $3 $1 2 > i_$0.$1.$2 2> j_$0.$1.$2'
for x in $T.0.400 $T.1.400 $T.2.400 $T.2.0; do c=${x#*.}; c=${c%.*}; n=$(grep -c ^P i_$x); echo "$x : $(diff <(grep ^P i_ref2.$c | head -$n) <(grep ^P i_$x) | grep -c '^>') differentes / $n ; $(tr '\n' ' ' < j_$x)"; done
