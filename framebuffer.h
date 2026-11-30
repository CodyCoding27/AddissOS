#ifndef ADDISSOS_FRAMEBUFFER_H
#define ADDISSOS_FRAMEBUFFER_H
#include <stdint.h>
struct multiboot_info;
int framebuffer_init(const struct multiboot_info *info);
int framebuffer_available(void);
void framebuffer_rect(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t rgb);
void framebuffer_text(uint32_t x,uint32_t y,const char *s,uint32_t rgb);
void framebuffer_console_clear(void);
void framebuffer_console_put(char c);
void framebuffer_dos_cga(const uint8_t *memory,uint8_t palette,uint8_t mode);
#endif
