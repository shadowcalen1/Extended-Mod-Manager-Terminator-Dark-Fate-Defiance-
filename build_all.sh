#!/bin/sh
# build_all.sh: builds every part and runs the offline tests. Needs Python 3, gcc/g++ (for the Linux test builds)
# and zig through pip:  pip install ziglang==0.17.1
# The Windows files land in <part>/build/; installer/make_release.py packs them.
set -e
cd "$(dirname "$0")"
echo "== loader";    sh loader/build.sh
mkdir -p loader/build
gcc -O2 -Wall -Wextra -o loader/build/test_modslist loader/tests/test_modslist.c
loader/build/test_modslist
echo "== engine";    sh engine/build.sh linux; python3 engine/tests/run_tests.py engine/build/tdfmm_merge
echo "== core";      sh core/build.sh
mkdir -p core/build
g++ -std=c++17 -O2 -o core/build/test_layouts core/tests/test_layouts.cpp core/ui_layouts.cpp
(cd core && ./build/test_layouts)
g++ -std=c++17 -O2 -Wall -Wextra -o core/build/test_types_json core/tests/test_types_json.cpp core/types_json.cpp engine/src/json.cpp engine/src/util.cpp engine/src/classes.cpp \
  engine/src/slotmap.cpp engine/src/stack.cpp engine/src/table.cpp engine/src/xml.cpp engine/src/pak.cpp engine/build/tinfl.o
core/build/test_types_json
echo "== installer"; sh installer/build.sh
mkdir -p installer/build
gcc -O2 -o installer/build/test_modsjson installer/tests/test_modsjson.c
installer/build/test_modsjson > /dev/null
gcc -O2 -Wall -Wextra -o installer/build/test_redact installer/tests/test_redact.c
installer/build/test_redact
echo "== built:"
sha256sum loader/build/dbghelp.dll loader/build/tdfmm_crash.exe core/build/tdfmm_core.dll installer/build/tdfmm_setup.exe
