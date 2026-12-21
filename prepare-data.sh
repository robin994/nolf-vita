#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then echo "Usage: ./prepare-data.sh DIRECTORY" >&2; exit 2; fi
root=$(cd "$1" && pwd)
cd "$(dirname "$0")"
python3 -B port/check_data.py "$root"
out=build/data/NOLF10001
mkdir -p "$out"
python3 -B port/world.py --all "$root" "$out"
for name in NOLF.REZ NOLF2.REZ; do
    if ! cmp -s "$root/$name" "$out/$name"; then
        cp "$root/$name" "$out/$name.tmp"
        mv "$out/$name.tmp" "$out/$name"
    fi
done
python3 -B port/dialogue.py "$root" "$out"
python3 -B port/mission_data.py "$root" "$out"
python3 -B port/lighting.py "$root" "$out"
python3 -B port/navigation.py "$root" "$out"
python3 -B port/campaign.py "$root" "$out"
