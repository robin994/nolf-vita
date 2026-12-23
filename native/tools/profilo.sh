#!/bin/zsh
# Build di profilo per funzione in una copia (build/prof): profilo.sh. Poi, dopo una prova sulla console, tools/profilo.py prof.bin
N=${0:A:h:h}; X=$N/../build/prof; mkdir -p $X/build; export NOLF_PROF=1
[[ -d $X/build/native ]] || cp -Rc $N/../build/native $X/build/native
rsync -a --delete --exclude .git $N/ $X/native/ && cd $X/native && B=$X/build/native
python3 -I tools/gen.py > /dev/null; [[ -f $X/ok ]] || { touch tools/nolfcc; rm -f $B/render/*.o $B/platform/*.o }
ninja -C $B -k 0 engine engine.lib object object.lib cshell cshell.lib > $B/go.log 2>&1 || { grep error: $B/go.log | head; exit 1 }
python3 -I tools/link.py engine object cshell | cut -c1-600; zsh tools/plat.sh; zsh tools/vpk.sh > $B/vpk.log 2>&1 || { tail -5 $B/vpk.log; exit 1 }; touch $X/ok; ls -la $B/vpk/eboot.bin
