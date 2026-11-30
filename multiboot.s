.section .multiboot,"a",@progbits
.align 4
.set MAGIC, 0x1BADB002
.set FLAGS, 0x00000007
.set CHECKSUM, -(MAGIC + FLAGS)
.long MAGIC
.long FLAGS
.long CHECKSUM
/* Address fields occupy their fixed header slots even when flag 16 is clear. */
.long 0
.long 0
.long 0
.long 0
.long 0
/* Request a 800x600x32 linear framebuffer. */
.long 0
.long 800
.long 600
.long 32
