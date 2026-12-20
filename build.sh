#!/bin/sh
set -eu
cd "$(dirname "$0")"
case ${1:-release} in
  profile) mode=ON ;;
  release|verify) mode=OFF ;;
  *) exit 2 ;;
esac
out=build/${1:-release}
python3 port/prepare.py
python3 port/model.py
verify=OFF
set --
if [ "$out" = build/verify ]; then
  verify=ON
  set -- "-DNOLF_VERIFY_STEPS=${NOLF_VERIFY_STEPS:-1}"
fi
cmake -S . -B "$out" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" -DPROFILE="$mode" -DNOLF_VERIFY="$verify" "$@"
cmake --build "$out"
cd "$out"
unzip -t *.vpk
python3 -B ../../tests/sfo.py NOLF10001.vpk
unzip -p *.vpk eboot.bin | cmp - eboot.bin
if [ "$mode" = ON ]; then
  arm-vita-eabi-readelf -SW probe | grep .debug_info
  arm-vita-eabi-readelf -SW probe | grep -E '\.(debug|eh)_frame '
fi
shasum -a 256 probe eboot.bin *.vpk > SHA256SUMS
