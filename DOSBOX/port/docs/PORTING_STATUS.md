# DOSBox-X port status

## Implemented and verified

- The upstream DOSBox-X normal CPU core is built for a 16-bit real-mode 80186-class target. It retains the upstream 8086 normal-core implementation while enabling the 80186 instruction set used by the expanded tests.
- Upstream CPU flags and ModR/M support compile as freestanding 32-bit i386 objects. Compatibility edits are applied only to staged copies under DOSBOX/port/build/freestanding-8086/; the upstream source tree remains untouched.
- core/upstream_runtime.cpp binds the decoder to AddissOS's existing 1 MiB DOS memory buffer. It supplies register/segment state, 20-bit address wrap, stack operations, bounded execution, software-interrupt callbacks, IVT chaining, and real-mode control-transfer helpers.
- The runtime has no hosted C++ runtime dependencies. The combined decoder, flags, ModR/M, and runtime relocatable object links without unresolved symbols.
- The TLB is specialized to 272 pages, covering the real-mode linear range through 0x10FFFF. Kernel startup executes C++ .init_array constructors required by the CPU descriptor-table globals.
- DOSBOX is a shell command that invokes the upstream engine through the existing DOS COM/MZ loader and DOS interrupt services. The original DOS command remains available as the older interpreter/fallback.
- The DOS service bridge handles INT 10h, 11h, 12h, 16h, 1Ah, 20h, and 21h. Other software interrupts chain through the real-mode IVT. Far control transfers, IRET, ENTER, PUSHA/POPA, and segment pops have runtime implementations.
- IN/OUT now use a sandboxed AddissOS virtual I/O bus. It does not forward guest port writes to physical host hardware. The initial model includes VGA CRTC cursor registers and a simple retrace-status toggle; other ports use a virtual register bank or open/default behavior.
- The automated suite passes all 17 existing DOS test expectations on the original interpreter and 15 distinct DOS fixtures on the upstream engine, including COM, MZ EXE, relocations, CPU/80186 instructions, IVT handlers, memory, files, DTA search, BIOS video, timer, command-tail, and REP string operations.
- Runtime tests verify MOV/ADD, ModR/M writes, REP MOVSB, conditional branches, 20-bit wrap, software interrupt callbacks, HLT, and sandboxed IN/OUT callbacks.
- The latest temporary kernel ISO passed the Multiboot check and QEMU booted it. QEMU successfully ran DOSBOX DOSDEMO.COM and DOSBOX DOSDEMO.EXE from the shell.

## Remaining limitations

This is an early 80186-class real-mode CPU port, not the complete DOSBox-X machine. The virtual I/O model is rudimentary; keyboard-controller scancodes, PIT/PIC behavior, sound-card emulation, and broad device compatibility are not implemented. There is no VGA graphics memory model, mouse BIOS, XMS/EMS, protected-mode 286/386, DOS extenders, or complete BIOS/DOS API coverage. DOS file creation and general write support are not implemented. Unsupported instructions or interrupts stop the program rather than being silently treated as supported.

The upstream engine is the implementation behind DOSBOX, but DOS remains the older bounded interpreter. Do not claim universal DOS compatibility.

## Next work

1. Expand the virtual I/O bus with keyboard-controller, PIT, PIC, speaker, and video-device behavior, without exposing arbitrary physical host ports.
2. Add an emulated video-memory model and improve BIOS video/keyboard services.
3. Improve DOS process/PSP behavior, handle inheritance, FCB support, file write/create, environment blocks, and termination/error codes.
4. Add more compatibility fixtures and real-world benign DOS programs; use failures to prioritize instruction and API coverage.
5. Only then consider 286/386 protected-mode support, DOS extenders, XMS/EMS, and broader DOSBox-X subsystems.

The canonical addissos.iso and root-owned build-dirs were not overwritten by the temporary verification build.


### Virtual keyboard-controller input (incremental)

The DOS guest now receives an independent raw PS/2 set-1 scancode stream through virtual ports 0x60/0x64. The native shell's translated ASCII queue remains separate, so guest polling does not consume native text input. Port 0x64 reports output-buffer-full while raw bytes are queued; reads from 0x60 dequeue one byte and retain the last data byte when empty. Guest writes to the controller are sandboxed; the common 0xAA self-test command is acknowledged locally and never resets or reconfigures the host keyboard. This is an initial 8042-compatible input path, not a complete keyboard controller (no command-byte model, scan-set switching, typematic, AUX device, or IRQ injection yet).


### Virtual PIT and PIC devices (initial models)

Added isolated 8253/8254-style PIT programming and counter reads on ports 0x40-0x43, including latch, low/high-byte access, reload values, and a coarse count derived from the OS 100 Hz tick. Added virtual dual-8259 PIC mask registers, IRR/ISR read selection, and non-specific EOI handling on 0x20/0x21 and 0xA0/0xA1. Port 0x61 exposes a bounded virtual speaker-control latch. These models never access host I/O ports. They are compatibility foundations rather than cycle-accurate hardware: PIT resolution is limited by the kernel's 100 Hz scheduler, PIC request delivery/priority/ICW sequencing and speaker audio generation remain future work.


## 2026-11-30 — CGA graphics baseline for DOS games

- Added BIOS video modes 04h/05h (320x200, 2 bits per pixel) with CGA odd/even scanline banking at guest B800:0000.
- Added INT 10h pixel read/write (AH=0Ch/0Dh), mode query (AH=0Fh), palette selection (AH=0Bh), and virtual palette register 3D9h.
- Added CGA rendering to the Multiboot framebuffer, with a native B8000 mirror fallback when no Multiboot framebuffer is available. Guest video writes remain in guest RAM and never map arbitrary guest pointers to host memory.
- Text mode is restored when the DOS program exits.
- Added a CGA pixel read/write regression fixture; the full DOS regression suite and upstream runtime tests pass.
- Scope: this is a CGA 4-colour baseline. The Tetris archive's `CTETRIS.EXE` is the CGA build. `ETETRIS.EXE` still needs EGA planar graphics; `TTETRIS.EXE` still needs Tandy 16-colour video support. Do not describe those variants as supported yet.


## 2026-11-30 — BIOS Data Area clock synchronization

- The guest BIOS Data Area clock at physical 0040:006C (32-bit tick count) is now synchronized from AddissOS's BIOS tick source before and between upstream CPU execution slices.
- INT 1Ah get/set tick services also synchronize the BDA, so programs reading the conventional memory clock directly see the same value as the BIOS timer API.
- Added BDA.COM regression coverage for the low and high words through ES=0040h. Both legacy and upstream DOS paths pass.
- This addresses a concrete failure mode in CTETRIS's timing routine, which reads the BDA clock directly. Real-game behavior still needs a boot-and-run test.
