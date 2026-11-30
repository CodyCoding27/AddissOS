# CPU backend boundary

This stage defines the host-independent boundary required by the DOSBox-X 8086 interpreter:

- Explicit 16-bit real-mode register/segment state and architectural flags.
- Byte I/O callbacks for emulated ports; unimplemented reads return 0xFF.
- Software-interrupt callback with an explicit failure result.
- A 64-bit guest cycle counter and halt/interrupt bookkeeping fields.

This is adapter infrastructure, NOT yet the DOSBox-X instruction engine. The upstream 8086 decoder uses DOSBox-X's CPUBlock, lazy flags, global segment caches, memory accessors, cycle accounting, PIC callbacks, and exception machinery. It cannot be linked safely until those dependencies are mapped to this boundary (or the upstream global model is selectively retained behind adapters).

## Integration sequence

1. Keep guest-memory and CPU-state adapters freestanding.
2. Implement a real-mode physical memory bus and ModR/M accessors.
3. Adapt upstream regs.h, lazyflags.h, instructions.h, and the 8086 decoder as one dependency set, retaining upstream copyright/license headers.
4. Add PIC/PIT and interrupt/IRET semantics.
5. Add BIOS/DOS services and the AddissOS FAT32 drive backend.
6. Link the VM as an isolated AddissOS subsystem only after host regression and freestanding compile pass.

No upstream source has been modified. The original archive and extracted upstream source remain unchanged.
