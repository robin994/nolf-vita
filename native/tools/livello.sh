#!/bin/zsh
# Misura un solo livello sulla console: avvia la missione, aspetta il livello, raccoglie SECONDI di statistiche e chiude. livello.sh NOME MISSIONE LIVELLO [SECONDI] ; NOLF_VPK build (vuoto con NOINST=1: quella installata), PASSO secondi sui livelli prima
N=${0:A:h:h}; cd $N; export NOLF_VPK=${NOLF_VPK:-$N/../build/native/vpk}; O=../build/vita/$1.log; T=${4:-26}
python3 tools/vita.py chiudi > /dev/null; sleep 2; [[ -n $NOINST ]] || python3 tools/vita.py eboot || exit 1
SHOTS="4 0" python3 tools/vita.py avvia +LoadScreenWait 0 +VSync 0 ${=EXTRA} +AutoPlay ${PASSO:-8} +AutoStart $2 > /dev/null || exit 1
sleep 45; t=0; while (( t++ < 45 )); do python3 tools/vita.py log > $O 2>/dev/null; grep -aq "auto: livello $3" $O && break; sleep 4; done
n=$(grep -ac "auto: livello" $O); [[ ${PASSO:-8} -ge $T ]] || T=${PASSO:-8}
sleep $T; python3 tools/vita.py log > $O; python3 tools/vita.py chiudi > /dev/null; printf 'screen off\n' | nc -w 3 192.168.1.79 1338 > /dev/null
python3 tools/tempi.py $O | grep -E "livello|^$3 "; awk "/auto: livello $3/{f=1;next} /auto: livello/{f=0} f" $O | grep -aE "^(tempi|scena|renderer|client|oggetti)" | tail -${5:-10} | cut -c1-255
