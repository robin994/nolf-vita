#!/bin/zsh
# Misura sulla console: installa l'ultima build e mostra i tempi dei livelli di una missione. misura.sh MISSIONE [SECONDI per livello] [SECONDI in tutto]
N=${0:A:h:h}; cd $N; export NOLF_VPK=${NOLF_VPK:-$N/../build/native/vpk}; cp $NOLF_VPK/nolf.elf ../build/vita/nolf.elf; python3 tools/vita.py chiudi > /dev/null; sleep 2
python3 tools/vita.py eboot && SHOTS="4 0" python3 tools/vita.py avvia +LoadScreenWait 0 +VSync 0 ${=EXTRA} +AutoPlay ${2:-20} +AutoStart $1 || exit 1
sleep ${3:-85}; python3 tools/vita.py log > ../build/vita/misura.log; grep -aE "^(shot|tempi|scena|client|oggetti|aggior|auto: liv|PILA)" ../build/vita/misura.log | tail -${4:-18} | cut -c1-290
