#!/bin/sh
set -eu
cd "$(dirname "$0")"
python3 -B -m unittest -v
python3 -B tests/run.py
for t in walk spawn; do
    c++ -std=c++17 -O1 -Wall -Wextra -Werror -Iport -fsanitize=address,undefined "tests/$t.cpp" -o "build/tests/$t"
done
build/tests/walk build/data/NOLF10001/M01S01.col
build/tests/spawn build/data/NOLF10001/*.col
python3 -B port/prepare.py
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iupstream/nolf/src/LT2/sdk/inc \
    -Ibuild/generated -D__int64="long long" -DNOLFSRC_MODERN -c port/weapon.cpp -o build/tests/weapon.o
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wno-write-strings \
    -Iport -Ibuild/generated -Iupstream/nolf/src/game/ObjectDLL \
    build/tests/weapon.o port/commands.cpp port/game.cpp tests/mission.cpp -o build/tests/mission
build/tests/mission
python3 -B tests/assets.py
