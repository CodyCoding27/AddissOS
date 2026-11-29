#!/bin/bash
set -e

rm -rf build *.o
mkdir build

echo "[*] Assembling boot, multiboot, ISR..."
as --32 multiboot.s -o multiboot.o
as --32 boot.s -o boot.o
as --32 isr.s -o isr.o

echo "[*] Compiling C..."
gcc -m32 \
-ffreestanding \
-fno-pie \
-fno-stack-protector \
-nostdlib \
-Wall \
-O2 \
-c *.c

echo "[*] Linking..."
ld -m elf_i386 \
-T linker.ld \
*.o \
-o build/kernel.elf

echo "[*] Verifying multiboot..."
if ! grub-file --is-x86-multiboot build/kernel.elf; then
    echo "ERROR: Multiboot header not found!"
    exit 1
fi

echo "[*] Making ISO..."
mkdir -p build/isodir/boot/grub

cp build/kernel.elf build/isodir/boot/kernel.elf
cp grub.cfg build/isodir/boot/grub/

grub-mkrescue -o addissos.iso build/isodir >/dev/null 2>&1

echo "[OK] Built addissos.iso"

# set NOQEMU=1 to build without launching the emulator
if [ -z "$NOQEMU" ]; then
    qemu-system-i386 -cdrom addissos.iso
fi
