#!/bin/sh
# builds tdfmm_core.dll (📄5.3g) with zig: the merge engine (../engine/src) plus core.cpp; pip install ziglang
set -e; cd "$(dirname "$0")"
E=../engine
Z="python3 -m ziglang"
mkdir -p build
$Z cc -target x86_64-windows-gnu -O2 -c $E/third_party/miniz/miniz_tinfl.c -o build/tinfl.o
# the drop-downs (📄5.3j): ui.c and resolve.c (sigs.h from tools/make_sigs.py)
$Z cc -target x86_64-windows-gnu -O2 -Wall -c ui.c -o build/ui.o
$Z cc -target x86_64-windows-gnu -O2 -Wall -c resolve.c -o build/resolve.o
$Z c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -shared -o build/tdfmm_core.dll core.cpp ui_layouts.cpp types_json.cpp build/ui.o build/resolve.o \
  $E/src/util.cpp $E/src/pak.cpp $E/src/json.cpp $E/src/xml.cpp $E/src/stack.cpp $E/src/table.cpp \
  $E/src/swt.cpp $E/src/classes.cpp $E/src/combine.cpp $E/src/slotmap.cpp $E/src/text.cpp $E/src/engine.cpp build/tinfl.o
rm -f build/*.lib build/*.pdb build/tinfl.o build/ui.o build/resolve.o
