#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-build-dirs}"
FIXTURES="$(mktemp -d /tmp/addissos-dos-tests.XXXXXX)"
trap 'rm -rf -- "$FIXTURES"' EXIT
NASM="${NASM:-nasm}"
CC="${HOST_CC:-gcc}"
"$NASM" -f bin "$ROOT/tests/dos/cpu.asm" -o "$FIXTURES/CPU.COM"
"$NASM" -f bin "$ROOT/tests/dos/strings.asm" -o "$FIXTURES/STRINGS.COM"
"$NASM" -f bin "$ROOT/tests/dos/file.asm" -o "$FIXTURES/FILE.COM"
"$NASM" -f bin "$ROOT/tests/dos/args.asm" -o "$FIXTURES/ARGS.COM"
"$NASM" -f bin "$ROOT/tests/dos/vectors.asm" -o "$FIXTURES/VECTORS.COM"
"$NASM" -f bin "$ROOT/tests/dos/memory.asm" -o "$FIXTURES/MEMORY.COM"
"$NASM" -f bin "$ROOT/tests/dos/handles.asm" -o "$FIXTURES/HANDLES.COM"
"$NASM" -f bin "$ROOT/tests/dos/seek.asm" -o "$FIXTURES/SEEK.COM"
"$NASM" -f bin "$ROOT/tests/dos/video.asm" -o "$FIXTURES/VIDEO.COM"
"$NASM" -f bin "$ROOT/tests/dos/find.asm" -o "$FIXTURES/FIND.COM"
"$NASM" -f bin "$ROOT/tests/dos/timer.asm" -o "$FIXTURES/TIMER.COM"
"$NASM" -f bin "$ROOT/tests/dos/bda.asm" -o "$FIXTURES/BDA.COM"
"$NASM" -f bin "$ROOT/tests/dos/cga.asm" -o "$FIXTURES/CGA.COM"
"$NASM" -f bin "$ROOT/tests/dos/reloc.asm" -o "$FIXTURES/RELOC.BIN"
python3 - "$FIXTURES/RELOC.BIN" "$FIXTURES/RELOC.EXE" <<'PYMZ'
import struct,sys
code=open(sys.argv[1],'rb').read()
reloc=code.index(b'\x00\x00', 0)  # first zero word in the assembled image
# Find the relocation target from the CS-relative MOV AX,[imm16] instruction.
if code[:2] != b'\x2e\xa1': raise SystemExit('unexpected relocation test encoding')
reloc=struct.unpack_from('<H',code,2)[0]
total=32+len(code);pages=(total+511)//512;last=total%512
h=bytearray(32);struct.pack_into('<14H',h,0,0x5a4d,last,pages,1,2,0,0xffff,0,0xfffe,0,0,0,28,0)
h[28:32]=struct.pack('<HH',reloc,0)
open(sys.argv[2],'wb').write(h+code)
PYMZ
cp "$ROOT/$BUILD_DIR/DOSDEMO.COM" "$ROOT/$BUILD_DIR/DOSDEMO.EXE" "$FIXTURES/"
cp "$ROOT/$BUILD_DIR/DOSDEMO.EXE" "$FIXTURES/MZONLY.EXE"
printf 'hello' > "$FIXTURES/TESTDATA.TXT"
CXX="${HOST_CXX:-g++}"
"$CC" -m32 -std=gnu11 -O0 -fno-builtin -I"$ROOT" -c "$ROOT/tests/dos/harness.c" -o "$FIXTURES/harness.o"
"$CC" -m32 -std=gnu11 -O0 -fno-builtin -I"$ROOT" -c "$ROOT/dos.c" -o "$FIXTURES/dos.o"
"$CXX" -m32 -std=c++11 -O0 -fno-builtin -ffreestanding -I"$ROOT/DOSBOX/port/include" -c "$ROOT/DOSBOX/port/core/guest_memory.cpp" -o "$FIXTURES/guest_memory.o"
make -C "$ROOT/DOSBOX/port" upstream-freestanding >/dev/null
DBX="$ROOT/DOSBOX/port/build/freestanding-8086"
"$CXX" -m32 -no-pie "$FIXTURES/harness.o" "$FIXTURES/dos.o" "$FIXTURES/guest_memory.o" \
    "$DBX/core_normal_8086.o" "$DBX/flags.o" "$DBX/modrm.o" "$DBX/upstream_runtime.o" \
    -o "$FIXTURES/harness"
DOS_TEST_FIXTURE_DIR="$FIXTURES" "$FIXTURES/harness"
