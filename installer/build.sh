#!/bin/sh
# build.sh - tdfmm_setup.exe, the installer (📄5.3k), with zig (as the loader and the core)
set -e
cd "$(dirname "$0")"
mkdir -p build
python3 -m ziglang cc -target x86_64-windows-gnu -O2 -Wall -Wextra -municode -Wl,--subsystem,windows -s -o build/tdfmm_setup.exe setup.c setup.rc \
  -luser32 -lshell32 -lole32 -ladvapi32 -lgdi32 -lcomctl32
rm -f build/*.pdb build/*.lib
