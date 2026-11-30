#!/bin/zsh
# visit.sh <name> <r g b tol>: from the hub, clicks the biggest radar blip of that colour,
# screenshots the activity as shots/<name>.png and goes back to the hub
T=${0:A:h}; n=$1; shift
onhub() {
	$T/do.sh "shot cur"
	read r g b <<< "$(python3 -I -c "from PIL import Image; print(*Image.open('$T/shots/cur.png').convert('RGB').getpixel((362,604)))")"
	(( r > 150 && g < 80 ))
}
$T/bg.sh cmd clickcolor $* 470 170 860 590; sleep 10
$T/do.sh "shot $n"
for i in 1 2 3 4; do onhub && break; $T/bg.sh cmd click 362 604; sleep 6; done
onhub && echo "$n: back on the hub" || echo "$n: could not get back"
