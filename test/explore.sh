#!/bin/zsh
# explore.sh <round>: from the hub, enter the activity under a blip, poke at it, return to the hub
T=${0:A:h}; r=$1
c() { $T/bg.sh cmd "$@"; }
c shot $T/shots/h$r.png; sleep 1
read n x y <<< "$(python3 -I $T/tools/blobs.py $T/shots/h$r.png 30 160 30 60 470 170 860 590 | head -1)"
echo "round $r: blip at $x,$y"
c click $x $y; sleep 10
c shot $T/shots/a${r}a.png
for p in "500 300" "760 300" "640 420" "662 552" "420 420" "860 420"; do c click ${=p}; sleep 3; done
c shot $T/shots/a${r}b.png
c click 362 602; sleep 8
c shot $T/shots/a${r}c.png; sleep 1
for f in a${r}a a${r}b a${r}c; do sips -Z 480 $T/shots/$f.png --out $T/shots/${f}s.png >/dev/null; done
