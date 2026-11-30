#!/bin/bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

BUILD_DIR="${BUILD_DIR:-build-dirs}"
OUTPUT_ISO="${OUTPUT_ISO:-addissos.iso}"
EXTERNAL_ELF="${EXTERNAL_ELF:-}"
DISK_SIZE="${DISK_SIZE:-64M}"
OBJ_DIR="$BUILD_DIR/obj"
ISO_DIR="$BUILD_DIR/isodir"
USER_DIR="$BUILD_DIR/user"
INITRD_DIR="$BUILD_DIR/initrd"
ROOTFS_DIR="$ROOT/rootfs"
DISK_IMAGE="$BUILD_DIR/disk.img"
PRESERVED_DISK=""
if [[ -f "$DISK_IMAGE" ]]; then
    PRESERVED_DISK="$(mktemp /tmp/addissos-disk-preserve.XXXXXX.img)"
    cp -- "$DISK_IMAGE" "$PRESERVED_DISK"
fi
cleanup_preserved_disk() { [[ -z "$PRESERVED_DISK" ]] || rm -f -- "$PRESERVED_DISK"; }
trap cleanup_preserved_disk EXIT

case "$BUILD_DIR" in
    ""|"/"|"." ) echo "Refusing unsafe BUILD_DIR: '$BUILD_DIR'"; exit 1 ;;
esac

for tool in gcc nasm as ld grub-file grub-mkrescue xorriso tar qemu-system-i386 mkfs.fat mcopy xxd; do
    command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done

rm -rf -- "$BUILD_DIR"
mkdir -p "$OBJ_DIR" "$USER_DIR" "$INITRD_DIR/bin" "$INITRD_DIR/etc" "$ISO_DIR/boot/grub"
cp -R "$ROOTFS_DIR/." "$INITRD_DIR/"

CFLAGS=(
    -m32 -std=gnu11 -O2
    -ffreestanding -fno-pie -fno-pic
    -fno-stack-protector -fno-builtin
    -fno-omit-frame-pointer
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -nostdlib -Wall -Wextra
)

echo "[*] Assembling kernel..."
for src in boot multiboot isr user_entry; do
    as --32 "$src.s" -o "$OBJ_DIR/$src.o"
done
as --32 syscall.s -o "$OBJ_DIR/syscall_stub.o"

echo "[*] Compiling kernel sources..."
for src in *.c; do
    gcc "${CFLAGS[@]}" -c "$src" -o "$OBJ_DIR/${src%.c}.o"
done

# DOSBox-X port foundation: freestanding C++ adapters, with no hosted runtime.
CXXFLAGS=(
    -m32 -std=c++11 -O2
    -ffreestanding -fno-exceptions -fno-rtti -fno-use-cxa-atexit
    -fno-pie -fno-pic -fno-stack-protector -fno-builtin
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -nostdlib -Wall -Wextra -I"$ROOT/DOSBOX/port/include"
)
for src in DOSBOX/port/core/guest_memory.cpp DOSBOX/port/core/cpu_backend.cpp; do
    obj="$OBJ_DIR/dosbox_$(basename "${src%.cpp}").o"
    g++ "${CXXFLAGS[@]}" -c "$src" -o "$obj"
done
echo "[*] Building freestanding DOSBox-X 80186 real-mode runtime..."
make -C DOSBOX/port upstream-freestanding
DBX_OBJ="$ROOT/DOSBOX/port/build/freestanding-8086"
cp "$DBX_OBJ/core_normal_8086.o" "$OBJ_DIR/dosbox_upstream_core.o"
cp "$DBX_OBJ/flags.o" "$OBJ_DIR/dosbox_upstream_flags.o"
cp "$DBX_OBJ/modrm.o" "$OBJ_DIR/dosbox_upstream_modrm.o"
cp "$DBX_OBJ/upstream_runtime.o" "$OBJ_DIR/dosbox_upstream_runtime.o"

echo "[*] Building ring-3 shell..."
as --32 user/start.s -o "$USER_DIR/start.o"
gcc "${CFLAGS[@]}" -c user/shell.c -o "$USER_DIR/shell.o"
ld -m elf_i386 -T user.ld "$USER_DIR/start.o" "$USER_DIR/shell.o" -o "$INITRD_DIR/bin/shell.elf"

if [[ -n "$EXTERNAL_ELF" ]]; then
    if [[ ! -f "$EXTERNAL_ELF" ]]; then
        echo "External ELF not found: $EXTERNAL_ELF" >&2
        exit 1
    fi
    echo "[*] Using external ELF: $EXTERNAL_ELF"
    cp -- "$EXTERNAL_ELF" "$ISO_DIR/boot/hello.elf"
else
    echo "[*] Building external ELF test program..."
    gcc "${CFLAGS[@]}" -c user/hello.c -o "$USER_DIR/hello.o"
    ld -m elf_i386 -T user.ld "$USER_DIR/start.o" "$USER_DIR/hello.o" -o "$ISO_DIR/boot/hello.elf"
fi

echo "[*] Building optional graphical server..."
gcc "${CFLAGS[@]}" -c user/gui.c -o "$USER_DIR/gui.o"
ld -m elf_i386 -T user.ld "$USER_DIR/start.o" "$USER_DIR/gui.o" -o "$USER_DIR/gui.elf"

echo "[*] Packing initrd..."
tar --format=ustar -cf "$BUILD_DIR/initrd.tar" -C "$INITRD_DIR" bin/shell.elf etc/motd

echo "[*] Creating FAT32 disk image ($DISK_SIZE)..."
truncate -s "$DISK_SIZE" "$DISK_IMAGE"
mkfs.fat -F 32 -S 512 -n ADDISSOS "$DISK_IMAGE" >/dev/null
mcopy -i "$DISK_IMAGE" "$ROOTFS_DIR/README.TXT" ::README.TXT
mcopy -i "$DISK_IMAGE" "$ROOTFS_DIR/MOTD.TXT" ::MOTD.TXT
mcopy -i "$DISK_IMAGE" "$ISO_DIR/boot/hello.elf" ::HELLO.ELF
mcopy -i "$DISK_IMAGE" "$USER_DIR/gui.elf" ::GUI.ELF
# Tiny DOS .COM smoke-test program: prints a string via INT 21h/AH=09 and exits via AH=4Ch.
printf 'ba0c01b409cd21b8004ccd2148454c4c4f2046524f4d20444f5320434f4d2124' | xxd -r -p > "$BUILD_DIR/DOSDEMO.COM"
mcopy -i "$DISK_IMAGE" "$BUILD_DIR/DOSDEMO.COM" ::DOSDEMO.COM
# Minimal MZ DOS EXE smoke test: PUSH CS / POP DS, print string, exit.
python3 - "$BUILD_DIR/DOSDEMO.EXE" <<'PYEXE'
import struct,sys
code=bytes.fromhex('0e1fba0e00b409cd21b8004ccd21')+b'HELLO FROM DOS MZ EXE!$'
total=32+len(code); pages=(total+511)//512; last=total%512
h=bytearray(32);struct.pack_into('<14H',h,0,0x5a4d,last,pages,0,2,0,0xffff,0,0xfe00,0,0,0,0x1c,0)
open(sys.argv[1],'wb').write(h+code)
PYEXE
mcopy -i "$DISK_IMAGE" "$BUILD_DIR/DOSDEMO.EXE" ::DOSDEMO.EXE

echo "[*] Running DOS CPU/API regression tests..."
BUILD_DIR="$BUILD_DIR" ./tests/dos/run.sh

# Keep the user's existing FAT32 volume (including custom folders/files) across rebuilds.
if [[ -n "$PRESERVED_DISK" ]]; then
    echo "[*] Preserving existing FAT32 volume contents..."
    cp -- "$PRESERVED_DISK" "$DISK_IMAGE"
    mcopy -o -i "$DISK_IMAGE" "$ROOTFS_DIR/README.TXT" ::README.TXT
    mcopy -o -i "$DISK_IMAGE" "$ROOTFS_DIR/MOTD.TXT" ::MOTD.TXT
    mcopy -o -i "$DISK_IMAGE" "$ISO_DIR/boot/hello.elf" ::HELLO.ELF
    mcopy -o -i "$DISK_IMAGE" "$USER_DIR/gui.elf" ::GUI.ELF
    mcopy -o -i "$DISK_IMAGE" "$BUILD_DIR/DOSDEMO.COM" ::DOSDEMO.COM
    mcopy -o -i "$DISK_IMAGE" "$BUILD_DIR/DOSDEMO.EXE" ::DOSDEMO.EXE
fi
echo "[OK] FAT32 disk image: $DISK_IMAGE (existing user files are preserved)"

echo "[*] Linking kernel..."
ld -m elf_i386 -T linker.ld "$OBJ_DIR"/*.o -o "$BUILD_DIR/kernel.elf"
echo "[*] Checking Multiboot header..."
grub-file --is-x86-multiboot "$BUILD_DIR/kernel.elf"

echo "[*] Creating bootable ISO..."
cp "$BUILD_DIR/kernel.elf" "$ISO_DIR/boot/kernel.elf"
cp "$BUILD_DIR/initrd.tar" "$ISO_DIR/boot/initrd.tar"
cp grub.cfg "$ISO_DIR/boot/grub/grub.cfg"
grub-mkrescue -o "$OUTPUT_ISO" "$ISO_DIR" >/dev/null

echo "[OK] Built $OUTPUT_ISO"
echo "QEMU attaches $DISK_IMAGE as primary-master IDE and the ISO as CD-ROM."

if [[ "${NOQEMU:-0}" != "1" ]]; then
    qemu-system-i386 -boot order=d -cdrom "$OUTPUT_ISO" -drive "file=$DISK_IMAGE,format=raw,if=ide,index=0"
fi
