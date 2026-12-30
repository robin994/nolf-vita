#!/bin/zsh
# Installa l'ultimo eboot nel profilo isolato build/emu006 e lo esegue per N secondi.
#   emu.sh SECONDI [argomenti di gioco]
N=${0:A:h:h}; B=$N/../build; E=${B:A}/${EMU:-emu006}; A=$E/fs/ux0/app/NOLF10002; D=$E/fs/ux0/data/nolf; T=${1:-20}; shift
mkdir -p $A/sce_sys; cp $B/native/vpk/eboot.bin $N/assets/font.ttf $A/; cp $B/native/vpk/param.sfo $A/sce_sys/; mkdir -p $A/lang; cp $B/native/vpk/lang/*.txt $A/lang/; mkdir -p $A/data; cp $B/native/vpk/data/* $A/data/
rm -f $D/log.txt $D/shot*.bmp(N); echo ${SHOTS:-5} > $D/shots.txt; echo "$*" > $D/args.txt
rm -f $D/pad.txt; [[ -n $PAD ]] && print -l ${(s:;:)PAD} > $D/pad.txt  # PAD="da_ms a_ms hex lx ly rx ry;..."
cd $B/..; /Applications/Vita3K.app/Contents/MacOS/Vita3K --frontend sdl -c $E/config.yml -r NOLF10002 > $E/run.log 2>&1 &
P=$!; for i in {1..$T}; do sleep 1; kill -0 $P 2>/dev/null || break; done
kill -9 $P 2>/dev/null; echo "--- log.txt"; tail -${LINES_LOG:-60} $D/log.txt; echo "--- emulatore"; grep -aE "\|(E|C)\||error|critical" $E/run.log | grep -av "stub\|Missing" | cut -c1-260 | sort | uniq -c | sort -rn | head -${ELINES:-15}
for a in $({ grep -a "Invalid read\|Invalid write" $E/run.log | sort -u -t'(' -k2 | tee /dev/stderr | grep -oE 'pc 0x[0-9a-f]+'; grep -a -A8 ExceptionRaised $E/run.log | tee /dev/stderr | grep -aoE '(PC|LR|r[0-9]+ ?): 0x81[0-3][0-9a-f]+'; } 2>&1 | grep -aoE '(pc |PC: |LR: |r[0-9]+ ?: )0x81[0-3][0-9a-f]+' | grep -oE '0x[0-9a-f]+' | sort -u | head -12); do
  a=$(printf "0x%x" $((a-0x1000))); echo "$a $(arm-vita-eabi-addr2line -fie $B/native/vpk/nolf.elf $a | tr '\n' ' ' | sed "s#$N/##g")"; done
f=($D/shot*.bmp(N)); [[ -n $f ]] && python3 -I $N/tools/sheet.py ${SHEET:-$E/sheet.png} $f
