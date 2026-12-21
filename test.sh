#!/bin/sh
set -eu
cd "$(dirname "$0")"
python3 -B -m unittest -v
python3 -B tests/run.py
python3 -B port/prepare.py
for unit in doors physics navigation weapon combat; do
    c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iupstream/nolf/src/LT2/sdk/inc \
        -Ibuild/generated -D__int64="long long" -DNOLFSRC_MODERN -c "port/$unit.cpp" -o "build/tests/$unit.o"
done
for t in walk spawn; do
    c++ -std=c++17 -O1 -Wall -Wextra -Werror -Iport -fsanitize=address,undefined "tests/$t.cpp" build/tests/doors.o build/tests/physics.o -o "build/tests/$t"
done
build/tests/walk build/data/NOLF10001/M01S01.col
build/tests/spawn build/data/NOLF10001/*.col
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wno-write-strings \
    -Iport -Ibuild/generated -Iupstream/nolf/src/game/ObjectDLL \
    build/tests/weapon.o build/tests/doors.o build/tests/physics.o build/tests/navigation.o port/commands.cpp port/game.cpp port/replication.cpp port/local.cpp build/tests/combat.o tests/mission.cpp -o build/tests/mission
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iport tests/engine.cpp build/tests/physics.o build/tests/weapon.o -o build/tests/engine
build/tests/engine
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iport tests/navigation.cpp build/tests/navigation.o -o build/tests/navigation
build/tests/navigation
build/tests/mission
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wno-write-strings \
    -Iport -Ibuild/generated -Iupstream/nolf/src/game/ObjectDLL \
    build/tests/weapon.o build/tests/doors.o build/tests/physics.o build/tests/navigation.o port/commands.cpp port/game.cpp port/replication.cpp port/local.cpp build/tests/combat.o tests/campaign.cpp -o build/tests/campaign
build/tests/campaign
python3 -B tests/test_placement.py
python3 -B tests/assets.py
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iport -Ibuild/generated \
    port/controls.cpp port/replication.cpp port/local.cpp tests/client.cpp -o build/tests/client
build/tests/client
