# AddissOS

AddissOS is a small 32-bit x86 hobby operating system with a DOS-like command interpreter, native ELF32/i386 applications, and an optional pink-and-gold desktop.

## Build and run

Requirements on a Debian/Kali-like host: GCC with 32-bit freestanding support, NASM, Python 3, GNU binutils, GRUB tools, xorriso, tar, QEMU, dosfstools, mtools, and xxd.

    ./build.sh

The default build updates the main release files: `addissos.iso` and `build-dirs/disk.img`. QEMU attaches the disk as primary-master IDE. Existing files and folders on `build-dirs/disk.img` are preserved across rebuilds; the build refreshes the OS-managed root files while leaving other disk contents intact. The OS boots to the text command prompt; the graphical server is not launched automatically.

## Command interpreter

The system starts at:

    A:\>

Commands: HELP, DIR, TYPE FILE.TXT, CD PATH, CD .., CD \, CLS, VER, REBOOT, EXIT.

Launch ELF applications by typing their filename or using RUN:

    HELLO.ELF
    RUN GUI.ELF

## Optional graphical server

GUI.ELF is a separate ELF32/i386 application copied onto the FAT32 disk. It is deliberately not included in the initrd and is not referenced by the boot path. It starts only when the user launches it from the command prompt:

    A:\>GUI.ELF

The kernel asks GRUB for an 800x600x32 VBE linear framebuffer. When the bootloader supplies a compatible RGB framebuffer, the kernel maps it and exposes a small drawing syscall interface to user applications. GUI.ELF uses those calls to draw a desktop background, top panel, taskbar, welcome window, and file/system information windows.

Controls:
- Mouse: move the pointer; click the File Manager or System Info tile; click the lower back area to return
- Keyboard 1: open the file manager
- Keyboard 2: open system information
- Q: close the current window or leave the desktop and return to the command prompt

The desktop uses a restrained pink, cream, and gold palette with a few Spamton-inspired shop/deal references. It remains an optional user application and is not started during boot. The File Explorer now reads the current FAT32 working directory rather than always showing the root. It displays folder/file type and file size, supports selecting rows with the mouse, and opens selected directories with Enter. Use J/K or W/S to move selection, Backspace for the parent directory, H for the root, and Q to return to the desktop.

The kernel initializes a PS/2 auxiliary mouse on IRQ12 and exposes position/button state to ring-3 applications. GUI.ELF draws a pointer and supports clicking the File Manager and System Info tiles, selecting file-list rows, and returning to the desktop. This is still an initial standalone desktop application, not a persistent multi-client graphical server or an XFCE port: there is no window dragging, multitasking, compositing, general widget toolkit, or file-opening action yet.

If no compatible framebuffer is provided, GUI.ELF does not draw; press Q to return to the shell.

## FAT32 filesystem

The kernel includes a native read-only FAT32 path:
1. ATA PIO reads sectors from the primary-master IDE disk using LBA28.
2. The FAT32 driver detects a superfloppy volume or a FAT32 MBR partition.
3. It validates the BPB, follows FAT cluster chains, and traverses nested directory clusters.
4. The shell and ELF loader access files through kernel syscalls using relative or absolute paths.

The build copies README.TXT, MOTD.TXT, HELLO.ELF, GUI.ELF, and the DOSDEMO.COM smoke test to the disk image. Supported: nested directories, 8.3 filenames, files spanning multiple clusters, and `.` / `..` navigation. Limitations: read-only, no VFAT long names, primary-master ATA PIO only, LBA28, 512-byte sectors.

## DOS compatibility layer (experimental)

Use `DOS PROGRAM` or `DOS PROGRAM.COM` / `DOS PROGRAM.EXE`. When no extension is supplied, AddissOS tries `.COM` and then `.EXE`. The shell passes the remaining text as the DOS PSP command tail. COM files are loaded at offset `0100h`; MZ EXE files have their headers checked, relocation entries applied, and CS:IP / SS:SP initialized. The loader accepts COM images up to `FF00h` bytes and MZ files up to 512 KiB. The real-mode memory model is 1 MiB with 20-bit segment:offset wraparound.

The interpreter now covers a much wider 8086/80186-style subset, including register and memory moves, all basic ADD/ADC/SUB/SBB/CMP and logical register/memory forms, INC/DEC, stack operations, near/far calls and returns, conditional branches, LOOP variants, segment overrides, string operations with REP/REPE/REPNE, shifts and rotates, MUL/IMUL/DIV/IDIV, PUSHA/POPA, immediate IMUL, decimal-adjust instructions, PSP CALL 5 / INT 21h entry points, and software interrupt vectors installed through DOS AH=25h/AH=35h. Unsupported or malformed instructions stop execution rather than being silently treated as NOPs.

Implemented DOS/BIOS services currently include:

- `INT 20h`, `INT 21h/AH=4Ch`: process termination; `AH=4Dh`: retrieve exit code
- `INT 21h/AH=01h,06h,07h,08h,0Ah,0Bh,0Ch`: basic console input/status and buffered line input
- `INT 21h/AH=02h,09h,40h`: console character, `$`-terminated string, and standard-output writes
- `INT 21h/AH=0Eh,19h,30h`: drive selection, current drive, and DOS version reporting
- `INT 21h/AH=1Ah,2Fh`: set/get the Disk Transfer Area pointer
- `INT 21h/AH=25h,35h`: set/get real-mode interrupt vectors
- `INT 21h/AH=3Dh,3Eh,3Fh,42h`: open, close, read, and seek read-only FAT32 files
- `INT 21h/AH=48h,49h,4Ah`: conventional-memory allocate, free, and resize operations
- `INT 10h`: basic teletype output and text-mode query; `INT 16h`: basic keyboard input
- `INT 11h` and `INT 12h`: basic equipment and conventional-memory reports
- AddissOS extension `INT 21h/AH=F0h`: PC speaker tone, BX=frequency Hz and CX=duration ms

This is **not full MS-DOS compatibility**. The FAT32 volume is read-only; file creation/writes, FCB services, directory search, environment blocks, child-process execution, timers/RTC, full BIOS video modes, CGA/EGA/VGA hardware emulation, mouse services, EMS/XMS, DOS extenders, and 286/386 protected-mode execution are not implemented. DOS memory allocation is a basic conventional-memory block manager, not a complete DOS MCB/UMB implementation. The PSP advertises the standard 20-entry handle table (five standard handles plus fifteen file handles); opened DOS files are currently capped at 512 KiB each. File handles support read-only access and DOS seek origins (start/current/end), including seeking beyond EOF; reads beyond EOF return zero bytes. The 1 MiB real-mode memory map is not a complete PC/BIOS hardware model. Some legal DOS programs will therefore still fail, especially programs requiring unsupported APIs, hardware, or CPU extensions.

A native regression harness is part of the build. It tests COM and MZ loading (including relocations), CPU flags/arithmetic, PUSHA/POPA and IMUL, PSP command tails and CALL 5, REP MOVSB, software interrupt vectors, DOS memory allocation, and read-only file open/read/close. These tests are useful coverage, not proof that arbitrary third-party binaries work. Run them independently with `tests/dos/run.sh`; the normal build runs them automatically before creating the ISO.

## ELF support

The inspector recognizes ELF32/ELF64 identity, little-endian encoding, and common ELF types. The loader executes only 32-bit little-endian Intel 80386 ET_EXEC images with loadable segments in the fixed user address range. Other formats are identified and rejected.

The command interpreter is loaded from the RAM initrd at boot. GUI.ELF and other applications are loaded from FAT32 only when launched. Returning from an application reloads the shell from the initrd.

## Current architecture and limitations

- Multiboot 1 boot through GRUB
- GDT, TSS, IDT, CPU exceptions, remapped PIC, keyboard IRQ1
- VBE framebuffer request (800x600x32) and kernel drawing primitives
- ATA PIO and native read-only FAT32
- RAM USTAR initrd for the command interpreter
- ELF32/i386 executable loader, ring-3 execution, int 0x80 syscall ABI
- One user process at a time; no scheduler or process table
- Applications share a fixed user address range and stack
- No general libc/POSIX environment, timer, preemptive multitasking, or process crash recovery
