# DOSBox-X → AddissOS port assessment

## Source snapshot
- Archive: `dosbox-x-master.zip`
- Extracted source: `source/dosbox-x-master/`
- Extraction and all inspection artifacts are confined to this `DOSBOX/` directory.
- Extracted source tree size at inspection: approximately 366 MiB.
- Upstream top-level `COPYING` is GNU GPL version 2; many source files state GPL version 2 or (at the recipient's option) any later version. Bundled libraries and assets may have separate licenses; audit those individually before redistribution.

## Architecture found
- `src/cpu/`: multiple CPU engines (simple, normal, 8086, 286, full, dynamic/recompiler), paging, flags, ModR/M, callbacks, FPU integration.
- `src/dos/`: substantial DOS kernel implementation, DOS memory/MCB, file and device APIs, drive abstractions, execution/loading, built-in utilities.
- `src/ints/`: BIOS services including INT 10h video, INT 13h disk, keyboard, mouse, EMS/XMS and related services.
- `src/hardware/`: PIT/PIC, memory and I/O mapping, VGA/CGA/SVGA, disk controllers, keyboard, audio devices and more.
- `src/shell/`: COMMAND.COM-like shell and batch handling.
- `src/gui/`: SDL frontend, host input/event processing, rendering/output integration, menus and audio/MIDI host backends.
- Main entry point is in `src/gui/sdlmain.cpp`; initialization is coordinated from there and uses global configuration/control state.

## Portability assessment
This is a complete hosted emulator application, not a drop-in freestanding library. The normal build expects a C++11-capable compiler and SDL 1.x/2.x/3.x. The code also assumes a hosted C/C++ runtime, filesystem and OS services, and uses POSIX/Windows interfaces in platform-specific code. DOS file drives include host filesystem and PhysicsFS backends. CPU, DOS, BIOS and hardware modules have cross-dependencies on global state, configuration, logging, callbacks, timers, memory mapping and frontend APIs.

The source tree is large (roughly 52k lines CPU, 80k DOS, 54k BIOS/interrupts, 139k hardware, 10k shell, 45k GUI, counting C++ headers and implementation files). Porting the whole application by adding its files to AddissOS would not work.

## Recommended AddissOS integration
1. Keep this upstream tree intact as the reference and maintain all port-specific files under `DOSBOX/port/` until a deliberate integration decision is made.
2. Build a small host-abstraction layer for allocation, memory mapping, file/drive access, clock/ticks, keyboard input, framebuffer output, and audio. AddissOS services should be adapters, not scattered edits throughout upstream code.
3. Start with a **single-threaded, interpreter-only, real-mode DOS VM**. Do not initially include dynamic recompilers, SDL, OpenGL, networking, MIDI, PC-98, Voodoo, or optional device families.
4. Preserve a separation between guest memory/CPU and AddissOS kernel memory. Prefer a ring-3 DOS VM process once the user ABI/runtime can support the required C++ runtime; a kernel-resident port is not the default recommendation.
5. Port and test the smallest dependency-closed slice first: CPU interpreter + memory/real-mode callbacks + PIC/PIT + BIOS text/video + keyboard + minimal DOS kernel + read-only AddissOS FAT32 drive adapter.
6. Keep the current AddissOS DOS emulator available as a fallback until the new VM passes benign COM/EXE, CPU, BIOS, file, directory, timer and text-video regression tests.

## Known blockers to resolve before code porting
- AddissOS currently has a minimal C/freestanding environment and no general C++ runtime/libstdc++/exceptions/RTTI/new-delete support established.
- DOSBox-X assumes a flat hosted process address space and uses runtime allocation and standard-library containers/strings/streams.
- Its memory/paging model cannot be mapped directly onto the existing 16 MiB identity-mapped kernel design without a dedicated guest-memory implementation.
- The upstream DOS kernel and CPU core rely on broad global initialization and cross-module callbacks; isolating the minimal build requires dependency analysis and a purpose-built platform backend.
- AddissOS's current FAT32 implementation is read-only and 8.3-only; DOSBox-X expects richer drive semantics. Initial adapter must explicitly report unsupported write operations.
- GPL compliance must be handled before distributing any derivative binary/source. Retain copyright/license headers, mark modified files with change dates, provide the applicable license and corresponding source, and audit bundled components for their own licenses.

## Scope of this pass
Source extraction, architecture review and planning only. No AddissOS source, build directory, or ISO has been changed. No DOSBox-X code has yet been copied into AddissOS or modified.
