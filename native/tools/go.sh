#!/bin/zsh
# Compila quel che è cambiato, collega ed esegue: go.sh SECONDI [argomenti]
N=${0:A:h:h}; cd $N; B=$N/../build/native; L=$B/go.log
python3 -I tools/gen.py > /dev/null; ninja -C $B -k 0 engine engine.lib object object.lib cshell cshell.lib > $L 2>&1 || { grep -E "error:" $L | head -20; exit 1 }
m=(); for x in engine object cshell; do [[ -n $(find $B/$x $B/$x.lib link platform/crt_module.cpp tools/link.py tools/aliases.py -newer $B/link/$x.o -type f 2>/dev/null | head -1) || ! -f $B/link/$x.o ]] && m+=$x; done
[[ -n $m ]] && { python3 -I tools/link.py $m | cut -c1-600 || exit 1 }
P=$(zsh tools/plat.sh); [[ $P == *FAIL* ]] && { echo "error: $P"; exit 1 }; zsh tools/vpk.sh > $B/vpk.log 2>&1 || { grep -v "in function\|warning" $B/vpk.log | cut -c1-300 | head -20; exit 1 }
[[ $1 == 0 ]] || zsh tools/emu.sh $@
