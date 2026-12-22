# ab.sh TAG... : trois scenes x trois conduites, rendu/ecran en ms du modele
for t in "$@"; do for s in "800 840 0" "1400 1440 1" "1800 1840 0" "1800 1840 2" "2600 2640 0" "3400 3440 1"; do echo "$t $s ${PAS:-2}"; done; done | xargs -P4 -L1 bash /home/user/w/m/run.sh | sort -t. -k2,3 -s
