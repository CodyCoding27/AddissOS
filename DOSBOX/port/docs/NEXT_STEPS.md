# Next steps for the DOSBox-X port

## Current integration

The AddissOS kernel links the upstream DOSBox-X normal CPU core, flags, ModR/M tables, and AddissOS runtime. The core is configured for a 16-bit real-mode 80186-class target. Kernel startup runs the required C++ global constructors.

The DOSBOX shell command loads COM/MZ EXE files through AddissOS's existing loader, shares the same 1 MiB DOS memory buffer with the upstream CPU, and routes supported software interrupts into the existing DOS service layer. The original DOS command remains available as a fallback.

The runtime has a sandboxed virtual I/O callback interface. Guest port writes are not passed to physical host hardware. The initial model includes CRTC cursor registers and a simple retrace toggle; the rest of the virtual port bank is deliberately minimal.

QEMU verified both DOSBOX DOSDEMO.COM and DOSBOX DOSDEMO.EXE from the shell. The temporary kernel ISO passed the Multiboot check and booted successfully.

## Automated coverage

The original 17 DOS regression expectations pass through the original interpreter. The upstream core passes 15 distinct DOS fixtures: DOSDEMO.COM, DOSDEMO.EXE, MZONLY, RELOC.EXE, CPU.COM, VECTORS.COM, MEMORY.COM, HANDLES.COM, SEEK.COM, VIDEO.COM, FIND.COM, TIMER.COM, ARGS.COM, STRINGS.COM, and FILE.COM.

Runtime tests cover MOV/ADD, ModR/M writes, REP MOVSB, conditional branches, 20-bit wrap, software interrupt callbacks, HLT, and sandboxed IN/OUT callbacks.

## Remaining work

- Expand virtual keyboard-controller, PIT, PIC, speaker, and video-device behavior.
- Add video-memory mapping and improve BIOS video/keyboard services.
- Improve DOS process state, PSP/FCB/environment behavior, file writes, and termination/error reporting.
- Add more benign DOS compatibility fixtures and test programs.
- Consider protected-mode 286/386, DOS extenders, XMS/EMS, and other DOSBox-X components only after the real-mode foundation is stable.

This is not yet full DOSBox-X compatibility. The 80186 CPU engine is a working first port target, not a universal DOS emulator.
