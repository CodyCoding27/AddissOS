#!/bin/sh
set -eu

PORT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
DOSBOX_X_DIR="$PORT_DIR/../source/dosbox-x-master"
BUILD_DIR="$PORT_DIR/build/upstream"
CXX="${CXX:-g++}"

if [ ! -f "$DOSBOX_X_DIR/src/cpu/core_normal_8086.cpp" ] || [ ! -f "$DOSBOX_X_DIR/config.h.in" ]; then
    echo "DOSBox-X source or generated config.h.in is missing." >&2
    exit 1
fi

mkdir -p "$BUILD_DIR/core_normal"
cp "$DOSBOX_X_DIR/config.h.in" "$BUILD_DIR/config.h"
cp "$DOSBOX_X_DIR/src/cpu/core_normal/prefix_none.h" "$BUILD_DIR/core_normal/prefix_none.h"
sed 's/if (rm<0xc0) GetEAa;/if (rm<0xc0) { GetEAa; }/' \
    "$BUILD_DIR/core_normal/prefix_none.h" > "$BUILD_DIR/core_normal/prefix_none.h.tmp"
mv "$BUILD_DIR/core_normal/prefix_none.h.tmp" "$BUILD_DIR/core_normal/prefix_none.h"
cp "$DOSBOX_X_DIR/src/cpu/core_normal_8086.cpp" "$BUILD_DIR/core_normal_8086.cpp"

COMMON="-m32 -std=gnu++17 -O1 -fexceptions -fno-rtti -fno-pie -fno-pic -fno-stack-protector -ffunction-sections -fdata-sections"
INCLUDES="-I$BUILD_DIR -I$DOSBOX_X_DIR/include -I$DOSBOX_X_DIR/src -I$DOSBOX_X_DIR/src/cpu"

# shellcheck disable=SC2086
(
    cd "$DOSBOX_X_DIR"
    $CXX $COMMON $INCLUDES -c "$BUILD_DIR/core_normal_8086.cpp" -o "$BUILD_DIR/core_normal_8086.o"
    $CXX $COMMON $INCLUDES -c src/cpu/flags.cpp -o "$BUILD_DIR/flags.o"
    $CXX $COMMON $INCLUDES -c src/cpu/modrm.cpp -o "$BUILD_DIR/modrm.o"
)
# shellcheck disable=SC2086
$CXX $COMMON $INCLUDES -c "$PORT_DIR/tests/upstream_8086_harness.cpp" -o "$BUILD_DIR/harness.o"
$CXX -m32 -no-pie -Wl,--gc-sections \
    "$BUILD_DIR/core_normal_8086.o" "$BUILD_DIR/harness.o" \
    "$BUILD_DIR/flags.o" "$BUILD_DIR/modrm.o" \
    -o "$BUILD_DIR/upstream_8086_test"

echo "Upstream decoder object:"
file "$BUILD_DIR/core_normal_8086.o"
echo "Hosted test harness:"
file "$BUILD_DIR/upstream_8086_test"
"$BUILD_DIR/upstream_8086_test"
