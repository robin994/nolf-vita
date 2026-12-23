#!/bin/zsh
# Compila, installa sulla console, avvia e sorveglia: giro.sh MINUTI [argomenti del gioco]
N=${0:A:h:h}; cd $N; B=$N/../build
zsh tools/go.sh 1 2>&1 | grep -E " error:|FAIL|undefined" && exit 1
cp $B/native/vpk/nolf.elf $B/vita/nolf.elf; t=$1; shift
python3 tools/vita.py chiudi; sleep 2; python3 tools/vita.py eboot && python3 tools/vita.py avvia $@ && python3 tools/vita.py segui $t
