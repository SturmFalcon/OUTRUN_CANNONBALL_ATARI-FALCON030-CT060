# large.sh REPOS TAG... : 3 conduites entieres (300-3000), une image sur 25 mesuree, a 60 images/s ; ms par image (rendu / ecran / total, 10 % les plus lourdes)
cd /home/user/w/m; export REPOS=$1 ECH=${ECH:-25}; R=$1; shift
for t in "$@"; do for c in 0 1 2; do echo "$t 300 3000 $c 1"; done; done | DS=L$R xargs -P4 -L1 bash run.sh > /dev/null
python3 resl.py $R "$@"
