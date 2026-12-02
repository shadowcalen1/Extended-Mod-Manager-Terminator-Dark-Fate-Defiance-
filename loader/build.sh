#!/bin/sh
# builds the mod manager loader v1 (📄5.3d) and T2's test files with zig's C compiler: pip install ziglang
set -e; cd "$(dirname "$0")"
ZIG="python3 -m ziglang cc -target x86_64-windows-gnu -O2 -s -Wall -Wno-unused-function"
DEFS=$(python3 -c "import ziglang,os;print(os.path.dirname(ziglang.__file__))")/lib/libc/mingw/lib-common
mkdir -p build/gen
python3 gen_proxy.py "$DEFS/dbghelp.def" dbghelp build/gen
$ZIG -shared -DPROXY_NAMES_H='"build/gen/dbghelp_names.h"' -o build/dbghelp.dll loader.c build/gen/dbghelp_stubs.S build/gen/dbghelp_exports.def -lbcrypt -lshell32 -lole32 -luuid -luser32
$ZIG -municode -Wl,--subsystem,windows -o build/tdfmm_crash.exe crash.c -lshell32 -lole32 -luuid -luser32
$ZIG -shared -o build/t2_hello.dll t2_hello.c
$ZIG -shared -o build/t2_crashload.dll t2_crashload.c
rm -f build/*.lib build/*.pdb
