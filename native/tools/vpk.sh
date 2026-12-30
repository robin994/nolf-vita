#!/bin/zsh
# Eboot e VPK dai tre moduli collegati (tools/link.py), piattaforma e renderer.
set -e
N=${0:A:h:h}; B=$N/../build/native; V=$B/vpk; mkdir -p $V; ID=NOLF10002
W=(); for f in fopen freopen open stat remove rename mkdir rmdir unlink access opendir chdir getcwd; do W+=-Wl,--wrap=$f; done
for f in Create Malloc Calloc Realloc Memalign Free; do W+=-Wl,--wrap=sceClibMspace$f; done
for f in Read Write Lseek Lseek32; do W+=-Wl,--wrap=sceIo$f; done
W+=(-Wl,--wrap=sceKernelCreateThread -Wl,--wrap=sceGxmBeginScene -Wl,--wrap=sceGxmTransferCopy -Wl,--wrap=sceGxmTransferDownscale)
arm-vita-eabi-g++ -Wl,-q -Wl,--gc-sections -Wl,-Map=$V/nolf.map $W -Wl,--wrap=gpu_alloc_mapped_aligned_for_gpu ${=VPKDEF} -o $V/nolf.elf \
  $B/platform/*.o $B/render/*.o $B/link/engine.o $B/link/object.o $B/link/cshell.o \
  -lvitaGL -lvitashark -lmathneon -lSceShaccCgExt -ltaihen_stub -lSceShaccCg_stub -lSceCommonDialog_stub -lSceGxm_stub -lSceDisplay_stub \
  -lSceAppMgr_stub -lSceKernelDmacMgr_stub -lSceSysmem_stub -lSceRtc_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceIofilemgr_stub \
  -lSceCtrl_stub -lSceProcessmgr_stub -lSceSysmodule_stub -lSceAppUtil_stub -lSceIme_stub -lSceTouch_stub -lSceMotion_stub -lScePower_stub -lSceAudio_stub -lmpg123 \
  -lpthread -lstdc++ -lm -lz -lc
arm-vita-eabi-size $V/nolf.elf
vita-elf-create $V/nolf.elf $V/nolf.velf > $V/velf.log
vita-make-fself -c $V/nolf.velf $V/eboot.bin
vita-mksfoex -s APP_VER=01.00 -s TITLE_ID=$ID -d ATTRIBUTE2=12 "The Operative: No One Lives Forever" $V/param.sfo
python3 -I $N/tools/sfo.py $V/param.sfo STITLE "No One Lives Forever"   # il nome sotto l'icona
A=(-a $N/assets/font.ttf=font.ttf); for f in icon0.png pic0.png livearea/contents/{template.xml,bg0.png,frame1.png}; do A+=(-a $N/assets/sce_sys/$f=sce_sys/$f); done
rm -rf $V/lang; python3 -I $N/tools/lang.py $V/lang; for f in $V/lang/*.txt; do A+=(-a $f=lang/${f:t}); done
rm -rf $V/data; cp -R $N/assets/data $V/data; for f in $V/data/*; do A+=(-a $f=data/${f:t}); done
vita-pack-vpk -s $V/param.sfo -b $V/eboot.bin $A $V/nolf.vpk
# Il pacchetto pubblico: i testi delle edizioni tradotte sono del gioco e restano fuori
P=(); for ((i = 1; i <= $#A; i += 2)); do [[ $A[i+1] == *=lang/* ]] || P+=(-a $A[i+1]); done
for f in $N/assets/lang/*.txt; do P+=(-a $f=port/${f:t}); done
vita-pack-vpk -s $V/param.sfo -b $V/eboot.bin $P $V/nolf-public.vpk
ls -la $V/nolf.vpk
