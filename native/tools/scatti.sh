#!/bin/zsh
# Scarica gli scatti dalla console e ne fa un foglio: build/vita/scatti.png
N=${0:A:h:h}; O=$N/../build/vita/scatti; mkdir -p $O; rm -f $O/shot*.bmp(N); U=ftp://${VITA:-192.168.1.79}:1337/ux0:/data/nolf
for f in $(curl -s -m 20 $U/ | tr -d '\r' | awk '/shot[0-9]+.bmp/{print $NF}'); do curl -s -m 60 $U/$f -o $O/$f; done
python3 -I $N/tools/sheet.py $N/../build/vita/scatti.png $O/shot*.bmp
