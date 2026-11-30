#!/bin/zsh
# blip.sh [green|beige] [n]: clicks the n-th radar blip of that colour as soon as it is found
T=${0:A:h}
case ${1:-green} in green) col="30 160 30 60" ;; beige) col="222 198 156 30" ;; esac
rm -f $T/shots/bl.png; $T/bg.sh cmd shot $T/shots/bl.png
for i in {1..40}; do [ -s $T/shots/bl.png ] && break; sleep 0.1; done; sleep 0.4
read a x y <<< "$(python3 -I $T/tools/blobs.py $T/shots/bl.png ${=col} 470 170 860 590 | awk '$1>60' | sed -n ${2:-1}p)"
echo "blip $x,$y"; [ -n "$x" ] && $T/bg.sh cmd click $x $y
