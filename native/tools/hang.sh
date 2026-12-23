#!/bin/zsh
# Traduce le righe PILA di un registro (hang.txt nella cartella dei dati): hang.sh REGISTRO
# Dall'esterno (main) verso il punto fermo; le righe vecchie della pila possono intrufolarsi.
N=${0:A:h:h}
for a in $(grep -a '^PILA' $1 | cut -c5-); do printf "0x%x\n" $((0x$a - ${BASE:-0x1000} - 3)); done | arm-vita-eabi-addr2line -fse $N/../build/native/vpk/nolf.elf | paste - - | uniq
