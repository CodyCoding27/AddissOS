#include <stdint.h>
#include "vga.h"
#include "idt.h"
#include "tss.h"
#include "multiboot.h"
#include "initrd.h"
#include "fat32.h"
#include "paging.h"
#include "elf.h"
#include "memory.h"
#include "framebuffer.h"
#include "mouse.h"
extern void enter_user_mode(uint32_t entry,uint32_t user_stack);
typedef void (*kernel_init_fn)(void);
extern kernel_init_fn __init_array_start[];
extern kernel_init_fn __init_array_end[];
static void run_global_constructors(void){
 for(kernel_init_fn *fn=__init_array_start;fn<__init_array_end;++fn) (*fn)();
}
static void stop(const char *s){vga_setcolor(0x4F);vga_print(s);for(;;)__asm__ volatile("cli; hlt");}
void kernel_main(uint32_t magic,uint32_t address){
 run_global_constructors();
 vga_clear();vga_setcolor(0x0F);
 if(magic!=MULTIBOOT_BOOTLOADER_MAGIC)stop("AddissOS: invalid Multiboot handoff.\n");
 vga_print("AddissOS v0.7\n");
 tss_init();idt_init();mouse_init();vga_print("CPU tables and interrupt handling: online\n");
 const struct multiboot_info *m=(const struct multiboot_info *)address;
 if(!(m->flags&MULTIBOOT_INFO_MODULES)||!m->mods_count)stop("AddissOS: initrd module missing.\n");
 const struct multiboot_module *mods=(const struct multiboot_module *)m->mods_addr;
 if(mods[0].mod_end<=mods[0].mod_start)stop("AddissOS: invalid initrd module range.\n");
 initrd_init(mods[0].mod_start,mods[0].mod_end);
 if(!fat32_init())stop("AddissOS: FAT32 mount failed; attach a FAT32 IDE disk.\n");
 uint32_t size=0;const void *shell=initrd_find("bin/shell.elf",&size);
 if(!shell)stop("AddissOS: command interpreter missing from initrd.\n");
 struct elf_info info;
 if(elf_inspect(shell,size,&info)||info.elf_class!=1u||info.data_encoding!=1u||info.kind!=ELF_KIND_EXECUTABLE||info.machine!=3u)
  stop("AddissOS: command interpreter is not a supported i386 ELF.\n");
 paging_init();
 int has_fb=framebuffer_init(m);
 uint32_t entry=0;if(elf_load(shell,size,&entry))stop("AddissOS: could not load command interpreter.\n");
 for(uint32_t p=0x00800000u;p<0x00810000u;p+=4096u){if(!paging_map_user_page(p,1))stop("AddissOS: could not map user stack.\n");memset((void *)p,0,4096u);}
 vga_print("FAT32 volume mounted.\n");
 vga_print(has_fb?"VBE framebuffer available (800x600 requested).\n":"VBE framebuffer unavailable; graphical server disabled.\n");
 vga_print("Starting command interpreter...\n\n");
 paging_enable();enter_user_mode(entry,paging_user_stack_top());
 stop("AddissOS: returned unexpectedly from user mode.\n");
}
