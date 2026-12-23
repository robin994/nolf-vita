#!/bin/zsh
# Esegue l'eboot in Vita3K sotto gdb: gdb.sh SECONDI_MAX 'comando gdb' ...
N=${0:A:h:h}; B=${N:h}/build; E=$B/emu006; T=$1; shift
sed 's/gdbstub: false/gdbstub: true/; s/wait-for-debugger: false/wait-for-debugger: true/' $E/config.yml > $E/gdb.yml
/Applications/Vita3K.app/Contents/MacOS/Vita3K --frontend sdl -c $E/gdb.yml -r NOLF10002 > $E/gdb-run.log 2>&1 &
P=$!; for i in {1..20}; do grep -qa "listening" $E/gdb-run.log && break; sleep 0.5; done
PORT=$(grep -ao "listening on port [0-9]*" $E/gdb-run.log | grep -oE "[0-9]+$")
a=(-batch -nx -ex "set confirm off" -ex "maintenance set target-async off" -ex "set pagination off" -ex "set architecture armv7" -ex "add-symbol-file $B/native/vpk/nolf.elf -o 0x1000" -ex "target remote :${PORT:-2159}")
for c in "$@"; do a+=(-ex "$c"); done
timeout $T arm-vita-eabi-gdb $a 2>&1 | tail -${TAIL:-60}; kill -9 $P 2>/dev/null
