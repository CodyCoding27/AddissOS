# DOSBox-X CPU core isolation audit

## Finding
The CPU implementation cannot be ported by compiling `src/cpu/core_normal_8086.cpp` alone. That file is one interpreter implementation, but it depends on the DOSBox-X global CPU register/segment model, paging/memory accessors, PIC cycle accounting, callback/exception handling, FPU helpers, and a large macro-generated instruction implementation (`instructions.h`, `core_normal/support.h`, `core_normal/string.h`).

`src/cpu/core_simple.cpp` is not a clean small-core alternative: it directly fetches instructions through `MemBase`, assumes the DOSBox-X memory layout, and falls back to the normal core when paging is enabled. Its comments explicitly note that it cannot execute directly from adapter-provided ROM because it bypasses memory I/O callbacks.

The 8086 core is the better initial reference for a real-mode-only port, but its dependencies still need deliberate adaptation. DOSBox-X's standard core supports much more than a strict 8086; its 8086 variant disables 32-bit address-size prefixes and applies 8086 segment-wrap behavior.

## Minimum dependency families to isolate
1. CPU state and register model: `include/regs.h`, CPU state definitions and segment caches.
2. Instruction decode/execute: `src/cpu/core_normal_8086.cpp`, `src/cpu/instructions.h`, `src/cpu/core_normal/support.h`, `src/cpu/core_normal/string.h`, `src/cpu/modrm.*`, `src/cpu/flags.cpp`, `src/cpu/lazyflags.h`.
3. Guest memory: DOSBox-X `mem.h`/`paging.h` accessors must route through the AddissOS guest-memory adapter, not host pointers into the kernel address space.
4. Interrupts and exceptions: software INT, divide/invalid-opcode faults, IRQ delivery, IRET, CLI/STI and flag state.
5. Timing: instruction cycle accounting must use a deterministic VM tick/cycle budget; do not call host sleep or busy-wait.
6. Optional FPU: initially compile out or trap unsupported x87 instructions cleanly; do not silently corrupt guest state.

## Port decision
Do not import the existing CPU core as a single unit yet. First establish a narrow CPU backend contract and map each of the above dependency families to it. The new `guest_memory` module is the first tested adapter. Next code should introduce CPU state and I/O/interrupt callback contracts, then prove a tiny instruction runner before attempting the full upstream decoder.
