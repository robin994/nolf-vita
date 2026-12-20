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
