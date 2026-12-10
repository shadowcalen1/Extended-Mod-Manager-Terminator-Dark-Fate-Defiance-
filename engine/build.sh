#!/bin/sh
# build tdfmm_merge: Linux (for tests in the device shell) and/or Windows (zig cc, as the loader)
set -e
cd "$(dirname "$0")"
SRC="src/util.cpp src/pak.cpp src/json.cpp src/xml.cpp src/stack.cpp src/table.cpp src/swt.cpp src/classes.cpp src/combine.cpp src/slotmap.cpp src/text.cpp src/engine.cpp src/cli.cpp"
mkdir -p build
case "${1:-linux}" in
  linux)
    gcc -O2 -c third_party/miniz/miniz_tinfl.c -o build/tinfl.o
    g++ -std=c++17 -O2 -Wall -Wextra -o build/tdfmm_merge $SRC build/tinfl.o
    ;;
  windows)
    Z="python3 -m ziglang"
    $Z cc -target x86_64-windows-gnu -O2 -c third_party/miniz/miniz_tinfl.c -o build/tinfl_win.o
    $Z c++ -target x86_64-windows-gnu -std=c++17 -O2 -o build/tdfmm_merge.exe $SRC build/tinfl_win.o
    ;;
esac
