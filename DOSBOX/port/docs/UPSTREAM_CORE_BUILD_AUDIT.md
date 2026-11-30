# Upstream DOSBox-X CPU core integration audit

## Target

The first upstream execution target is the DOSBox-X normal CPU core in src/cpu/core_normal_8086.cpp, configured as a 16-bit real-mode 80186-class CPU. The staged build includes upstream flags.cpp and ModR/M support.

## Verified milestones

- The upstream core, flags, ModR/M, and AddissOS runtime adapter compile as freestanding i386 objects.
- The runtime binds to the same 1 MiB memory buffer used by the AddissOS DOS loader, maps the 20-bit real-mode address space, and exposes bounded register-state execution.
- Real-mode software interrupts can be serviced by AddissOS callbacks or chained through the IVT. Far CALL/JMP/RET, IRET, ENTER, PUSHA/POPA, and segment pops have real-mode helpers.
- IN/OUT operations call a sandboxed virtual I/O bus; arbitrary guest port writes are never forwarded to physical host hardware. The initial AddissOS model handles VGA CRTC cursor registers and retrace status, with a minimal virtual register bank for other ports.
- The combined CPU/runtime relocatable object links without unresolved symbols or hosted C++ runtime dependencies.
- Kernel startup runs .init_array constructors for the upstream CPU descriptor-table objects.
- The TLB is reduced to 272 entries for the maximum 0x10FFFF linear address in 20-bit real mode.
- DOSBOX shell command uses the upstream core; DOS remains the old interpreter.
- 15 distinct DOS fixtures pass through the upstream engine, including COM, MZ EXE, relocation, CPU/80186 instructions, IVT, memory, file, search, video, timer, command-tail, and string operations.
- Runtime tests exercise the IN/OUT callbacks as well as CPU, memory, interrupt, and halt behavior.
- A temporary kernel ISO passed the Multiboot check, booted in QEMU, and successfully executed DOSBOX DOSDEMO.COM and DOSBOX DOSDEMO.EXE from the shell.

## Current limitations

The virtual I/O model is incomplete. Keyboard-controller scancodes, accurate PIT/PIC, speaker/audio, VGA graphics memory, mouse BIOS, XMS/EMS, protected-mode 286/386, DOS extenders, FCB, and broad DOS filesystem write support remain unported. Unsupported instructions and interrupts terminate execution.

## Truthful status

This is a functioning first integration of the upstream 80186-class real-mode CPU engine into AddissOS, not the entirety of DOSBox-X. It runs the tested DOS fixture set through the new DOSBOX command, but it cannot run every DOS application or game.
