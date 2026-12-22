# run.sh TAG N0 N1 COND PAS [plugin args]
cd /home/user/w/m; T=$1; D=r_$T$DS.$2.$4.$5; mkdir -p $D; cp outrun.ini $D; cd $D
QEMU_CPU=m68040 ../../q/qemu-8.2.2/b/qemu-m68k -plugin file=../cc060.so,sym=../h_$T.sym,o=r.txt,oi=r.img$6$PLG ../h_$T $2 $3 $4 $5 > s.txt 2>&1
awk -v t="$D" -v s="$(tail -1 s.txt)" '{a+=$2;b+=$3;if($2>0)n++} END{printf "%-16s rendu %.2f  ecran %.2f  total %.2f ms (%d) %s\n",t,a/n/89150,b/n/89150,(a+b)/n/89150,n,s}' r.img
