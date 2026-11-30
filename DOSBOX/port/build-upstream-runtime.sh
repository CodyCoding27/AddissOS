#!/bin/sh
set -eu
PORT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT_DIR="$(CDPATH= cd -- "$PORT_DIR/../.." && pwd)"
B="$PORT_DIR/build/freestanding-8086"
H="$PORT_DIR/build/upstream-runtime"
UP="$PORT_DIR/../source/dosbox-x-master"
cd "$ROOT_DIR"
"$PORT_DIR/build-freestanding-8086.sh"
mkdir -p "$H"
COMMON="-m32 -std=gnu++17 -O1 -fexceptions -fno-rtti -fno-pie -fno-pic -fno-stack-protector -ffunction-sections -fdata-sections"
INCLUDES="-I$B -I$B/include -I$UP/include -I$UP/src -I$UP/src/cpu -I$PORT_DIR/include"
# shellcheck disable=SC2086
g++ $COMMON $INCLUDES -c "$PORT_DIR/core/upstream_runtime.cpp" -o "$H/runtime.o"
# shellcheck disable=SC2086
g++ $COMMON $INCLUDES -c "$PORT_DIR/tests/upstream_runtime_test.cpp" -o "$H/test.o"
g++ -m32 -no-pie -Wl,--gc-sections \
 "$B/core_normal_8086.o" "$B/flags.o" "$B/modrm.o" \
 "$H/runtime.o" "$H/test.o" -o "$H/upstream_runtime_test"
file "$H/upstream_runtime_test"
"$H/upstream_runtime_test"
