#!/bin/zsh
# Compila platform/ con il GCC di VitaSDK (stessi tipi C del motore).
N=${0:A:h:h}; O=$N/../build/native/platform; mkdir -p $O; cd $N/platform
F=(-std=gnu++17 -O2 -g -w -DNOLF_PLATFORM -DNOLFSRC_VITA -DNOLF2SRC_VITA -I../compat -Iwin32 -I. -include ../compat/vita_compat.h)
python3 $N/tools/cres.py win32/cres.inc > /dev/null; [[ win32/cres.inc -nt $O/win32_module.o ]] && rm -f $O/win32_module.o
for f in vita_main.cpp vita_path.cpp win32/*.cpp(N) miles/*.cpp(N) music/*.cpp(N); do
  o=$O/${f:t:r}.o; [[ $o -nt $f && -z $FORCE ]] && continue
  (arm-vita-eabi-g++ $F -c $f -o $o > $o.log 2>&1 || { echo FAIL $f; grep -m8 error: $o.log; rm -f $o }) &
done
for f in vita_memory vita_wrap vita_miles_stub align sprof; do arm-vita-eabi-gcc -O2 ${NOLF_PROF:+-DNOLF_PROF} ${NOLF_CORSE:+-DNOLF_CORSE} ${NOLF_CORSE_SCENA:+-DNOLF_CORSE_SCENA} ${NOLF_PROF_TLS:+-DNOLF_PROF_TLS=$NOLF_PROF_TLS} ${=WRAPDEF} -c $f.c -o $O/$f.o & done
wait
# Il renderer: il nucleo moderno e il backend vitaGL del prototipo
R=$N/src/modern/render; G=$N/../build/native/render; mkdir -p $G; [[ -n $NOLF_PROF ]] && P=(-finstrument-functions -finstrument-functions-exclude-function-list=rd_Vertex,rd_Color,rd_TexCoord,rd_MultiTex,Unit,cvi,Flush,Apply,Top,MatI,mr_ToLocal,rd_MatrixMode,SetCap)
D=($N/render/vitagl_device.cpp $N/render/jobs.cpp $N/render/rdqueue.cpp)
for f in $R/mr_*.cpp $D; do
  [[ ${f:t} == mr_window.cpp ]] && continue
  o=$G/${f:t:r}.o; [[ $o -nt $f && -z $FORCE ]] && continue
  (arm-vita-eabi-g++ -std=gnu++17 -O2 -g -w $P ${NOLF_CORSE:+-DNOLF_CORSE} -DNOLFSRC_VITA -include $N/render/platform.hpp -I$R -I$N/render -c $f -o $o > $o.log 2>&1 || { echo FAIL $f; grep -m8 error: $o.log; rm -f $o }) &
done
wait
