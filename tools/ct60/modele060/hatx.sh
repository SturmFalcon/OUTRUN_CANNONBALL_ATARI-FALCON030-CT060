# hat.sh NOM PRG SEC
cd /home/user/w; D=hd_$1; rm -rf $D; mkdir -p $D/JOURNAUX; cp $2 $D/GAME.TOS; find roms -type f -exec cp {} $D/ \; ; cp ../outrun_cannonball_atari-falcon030-ct060/res/*.bin $D/
printf 'freemint=0\r\nrompath=.\r\nvsync=1\r\nvrate=15\r\nsound=1\r\nfm_dsp=1\r\nsound_irq=2\r\n' > $D/OUTRUN.INI
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=/home/user/w/$D timeout -k 3 $3 ./hatari-falcon --tos etos/emutos-512k-1.3/etos512us.img --machine falcon --cpulevel 6 --cpuclock 32 --fpu internal --cpu-exact on --mmu off --addr24 off --ttram 128 --monitor vga --memsize 14 --dsp emu --harddrive $D --fast-boot true --sound 44100 --trace gemdos,xbios --fast-forward true --conout 2 --auto 'C:\GAME.TOS' > $D.out 2>&1
echo "== $1"; ls $D/JOURNAUX; cat $D/JOURNAUX/* 2>/dev/null; tail -4 $D.out | cut -c1-300
