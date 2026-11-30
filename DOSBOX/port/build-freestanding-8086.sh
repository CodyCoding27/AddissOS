#!/bin/sh
# Build the upstream DOSBox-X 8086 decoder and its CPU helpers as freestanding
# i386 objects. All compatibility edits are made to staged copies under build/.
set -eu
PORT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT_DIR="$(CDPATH= cd -- "$PORT_DIR/../.." && pwd)"
UP="$PORT_DIR/../source/dosbox-x-master"
B="$PORT_DIR/build/freestanding-8086"
mkdir -p "$B/include" "$B/core_normal"
[ -f "$UP/src/cpu/core_normal_8086.cpp" ] || { echo "DOSBox-X source missing" >&2; exit 1; }

# Stage only the upstream files needed by the 8086 decoder.
cp "$UP/config.h.in" "$B/config.h"
for f in cpu.h regs.h mem.h paging.h pic.h callback.h; do cp "$UP/include/$f" "$B/include/$f"; done
# The 8086 real-mode bus needs only pages 0..271 (0x00000..0x10FFFF).
# Shrink DOSBox-X's 1M-entry general-purpose TLB for this first port target.
python3 - "$B/include/paging.h" <<'PYTLB'
import re,sys
p=sys.argv[1]
s=open(p).read()
s,n=re.subn(r'#define TLB_SIZE\s+\(1024\*1024\)', '#define TLB_SIZE (272)', s, count=1)
if n != 1: raise SystemExit('could not specialize 8086 TLB size')
open(p,'w').write(s)
PYTLB
cp "$UP/src/cpu/modrm.h" "$B/modrm.h"
for f in core_normal_8086.cpp; do cp "$UP/src/cpu/$f" "$B/$f"; done
for f in prefix_none.h support.h helpers.h table_ea_8086.h table_ea.h string.h; do
    cp "$UP/src/cpu/core_normal/$f" "$B/core_normal/$f"
done
cp "$UP/src/cpu/flags.cpp" "$B/flags.cpp"

# Minimal replacement for DOSBox-X's hosted global header. The CPU core only
# needs the fixed-width base types supplied by config.h.
cat > "$B/include/dosbox.h" <<'EOF'
#ifndef ADDISSOS_DOSBOX_FREESTANDING_H
#define ADDISSOS_DOSBOX_FREESTANDING_H
#include <stdint.h>
#include <stddef.h>
#include "config.h"
namespace std { class ostream; class istream; }
typedef Bits cpu_cycles_count_t;
typedef Bitu cpu_cycles_countu_t;
#endif
EOF

# Remove exception-only declarations from the staged paging header. The
# AddissOS real-mode bus is a bounded 1 MiB memory image with 20-bit wrap.
python3 - "$B/include/paging.h" "$B/core_normal/string.h" "$B/core_normal/prefix_none.h" "$B/flags.cpp" <<'PY'
import re, sys
paging, *rest = sys.argv[1:]
s = open(paging).read().replace('#include <exception>', '')
a = s.find('class GuestPageFaultException')
if a >= 0:
    b = s.find('uint8_t PageHandler_HostPtReadB', a)
    if b < 0: raise SystemExit('paging exception block boundary not found')
    s = s[:a] + s[b:]
open(paging, 'w').write(s)
for p in rest[:2]:
    s = open(p).read()
    s = re.sub(r'\btry\s*\{', '{', s)
    while True:
        m = re.search(r'\bcatch\s*\([^)]*\)\s*\{', s)
        if not m: break
        op = s.find('{', m.start())
        depth = 0
        end = None
        for i in range(op, len(s)):
            if s[i] == '{': depth += 1
            elif s[i] == '}':
                depth -= 1
                if depth == 0:
                    end = i + 1
                    break
        if end is None: raise SystemExit('unclosed catch block in ' + p)
        s = s[:m.start()] + s[end:]
    s = re.sub(r'\bthrow\s+Guest(?:Page|Gen)FaultException\s*\([^;]*\)\s*;',
               '/* bounded AddissOS real-mode bus: no host exception path */', s)
    s = re.sub(r'\bthrow\s*;', '/* fault path handled by the AddissOS bus */', s)
    s = s.replace('if (rm<0xc0) GetEAa;', 'if (rm<0xc0) { GetEAa; }')
    open(p, 'w').write(s)
# The 8086 build has no FPU or SSE state. Avoid importing fpu_state.h and its
# hosted C++ string/array dependencies.
core = open(sys.argv[0] if False else rest[0]).read() if False else None
flags = rest[2]
s = open(flags).read()
marker = '// save state support'
if marker in s: s = s[:s.index(marker)]
open(flags, 'w').write(s)
PY

# Core-specific staged edits: no FPU in this 80186 real-mode configuration.
sed -i 's/#include "fpu.h"/bool FPU_WaitException(void); bool FPU_CoprocessorException(void);/' "$B/core_normal_8086.cpp"
sed -i 's/#define CPU_CORE CPU_ARCHTYPE_8086/#define CPU_CORE CPU_ARCHTYPE_80186/' "$B/core_normal_8086.cpp"
sed -i '/#define CPU_CORE CPU_ARCHTYPE_80186/a #define CPU_ARCHTYPE_80386 CPU_ARCHTYPE_386' "$B/core_normal_8086.cpp"
python3 - "$B/core_normal/table_ea.h" <<'PYREAL'
import sys
p=sys.argv[1]
s=open(p).read().replace('goto gp_fault;', '/* protected-mode segment faults are outside this real-mode core */')
open(p,'w').write(s)
PYREAL
sed -i '/#include <math.h>/d' "$B/core_normal/support.h"

COMMON="-m32 -std=gnu++17 -O2 -ffreestanding -fno-exceptions -fno-rtti -fno-pie -fno-pic -fno-stack-protector -fno-use-cxa-atexit -fno-builtin -fno-asynchronous-unwind-tables -fno-unwind-tables -DC_DEBUG=0 -DC_FPU=0"
INCLUDES="-I$B -I$B/include -I$UP/include -I$UP/src -I$UP/src/cpu"
# shellcheck disable=SC2086
(
  cd "$UP"
  g++ $COMMON $INCLUDES -c "$B/core_normal_8086.cpp" -o "$B/core_normal_8086.o"
  g++ $COMMON $INCLUDES -c "$B/flags.cpp" -o "$B/flags.o"
  g++ $COMMON $INCLUDES -c src/cpu/modrm.cpp -o "$B/modrm.o"
  g++ $COMMON $INCLUDES -I"$PORT_DIR/include" -c "$PORT_DIR/core/upstream_runtime.cpp" -o "$B/upstream_runtime.o"
)
file "$B/core_normal_8086.o" "$B/flags.o" "$B/modrm.o" "$B/upstream_runtime.o"
if nm -u "$B/core_normal_8086.o" "$B/flags.o" "$B/modrm.o" "$B/upstream_runtime.o" | c++filt | grep -E '(__cxa|std::|operator new|operator delete)'; then
    echo "Unexpected hosted C++ runtime dependency in freestanding CPU objects." >&2
    exit 1
fi
echo "PASS: upstream DOSBox-X 80186 real-mode core and CPU helpers compile as freestanding i386 objects with no hosted C++ runtime references."
