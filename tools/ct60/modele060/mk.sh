# mk.sh TAG SRC [-D...] : moteur + rendu compiles pour QEMU-user (68060)
T=$1; S=$2; shift 2; cd /home/user/w/m; O=o_$T; mkdir -p $O
CF="-mcpu=68060 -O2 -w -fomit-frame-pointer -std=gnu++11 -fno-pic -fno-pie -fno-strict-aliasing -Ishim -I$S/src/main -DPLATFORM_ATARI -DPLATFORM_FALCON -DROMD=\"/home/user/w/roms\" -DRESD=\"$S/res\" $*"
L=$(grep -oE 'SRC\)/[A-Za-z0-9_/]+\.cpp' $S/Makefile.atari | sed 's|SRC)/||' | sort -u | grep -v '^atari/\|main_atari\|ffeedback')
for f in $L atari/video_falcon.cpp atari/options.cpp atari/screenshot.cpp; do echo $f; done | xargs -P4 -I{} sh -c 'm68k-linux-gnu-g++ '"$(printf '%q ' $CF)"' -c '$S'/src/main/{} -o '$O'/$(echo {} | tr / _).o || echo FAIL {}'
for a in $S/src/main/atari/{road,sprite_asm030,sprite,tile,truecolor,stpump,c2p8}*.S; do b=$O/$(basename $a).o; m68k-linux-gnu-gcc -mcpu=68060 $* -c $a -o $b || continue; m68k-linux-gnu-nm $b | awk '$NF ~ /^_/ {print $NF" "substr($NF,2)}' | sort -u > $O/syms; m68k-linux-gnu-objcopy --redefine-syms=$O/syms $b; done
m68k-linux-gnu-g++ $CF -c stub2.cpp -o $O/stub2.o; m68k-linux-gnu-g++ $CF -c h.cpp -o $O/h.o && m68k-linux-gnu-g++ -static -no-pie $O/*.o -o h_$T -z noexecstack -Wl,--defsym=modplayer=0,--defsym=_ZN9ModPlayer4loadEPKcj=atari_pcm_channel 2>/dev/null && m68k-linux-gnu-nm h_$T | awk '$2=="t"||$2=="T"' | sort > h_$T.sym
