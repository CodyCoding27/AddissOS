#ifndef ADDISSOS_MULTIBOOT_H
#define ADDISSOS_MULTIBOOT_H
#include <stdint.h>
#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002u
#define MULTIBOOT_INFO_MODULES (1u << 3)
#define MULTIBOOT_INFO_FRAMEBUFFER (1u << 12)
struct multiboot_module { uint32_t mod_start,mod_end,string,reserved; };
struct multiboot_info {
    uint32_t flags,mem_lower,mem_upper,boot_device,cmdline,mods_count,mods_addr;
    uint8_t syms[16];
    uint32_t mmap_length,mmap_addr,drives_length,drives_addr,config_table,boot_loader_name,apm_table,vbe_control_info,vbe_mode_info;
    uint16_t vbe_mode,vbe_interface_seg,vbe_interface_off,vbe_interface_len;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch,framebuffer_width,framebuffer_height;
    uint8_t framebuffer_bpp,framebuffer_type;
    uint8_t color_info[6];
} __attribute__((packed));
#endif
