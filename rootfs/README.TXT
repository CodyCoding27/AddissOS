AddissOS FAT32 volume
=====================

This file is stored on the virtual FAT32 disk, not in the initrd.

Try:
  DIR
  CD DOCS
  DIR
  CD ..
  TYPE README.TXT
  TYPE MOTD.TXT
  DOS DOSDEMO.COM
  DOS DOSDEMO.EXE
  BEEP
  GUI.ELF

CD accepts relative paths, absolute paths, and .. to move to the
parent directory. TYPE and ELF loading accept paths from the current
directory. FAT32 directory and file names currently use classic 8.3
format; VFAT long filenames are not supported.

GUI.ELF starts the optional desktop. It is not started at boot.
Press 1 for the live FAT32 root file list, 2 for system information,
and Q to leave the desktop.

The desktop uses pink, cream and gold with a few Spamton-inspired
shop/deal details.

The FAT32 driver is read-only. It supports nested directories,
multi-cluster files, and 8.3 names.

Compatibility status:
- AddissOS ELF32/i386 applications: supported
- Experimental DOS .COM and MZ .EXE interpreter; see project README for exact CPU/API coverage and limits
- PC speaker: BEEP command or DOS INT 21h/AH=F0h extension
- DOS file API: read-only FAT32 open/read/seek/close subset
- Windows x86 PE32 programs: not supported yet
- Linux x86 binaries: not supported yet
