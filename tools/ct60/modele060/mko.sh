bash mkv.sh $1 /home/user/outrun_cannonball_atari-falcon030-ct060 -DECR256 -DE256_SIM -DCIELFIXE -DSPR_RECIP -DSPRCACHE -DOCTETS $2 2>&1 | grep -i 'error\|FAIL' | grep -v 'c2p8\*'; head -5 ld.txt
