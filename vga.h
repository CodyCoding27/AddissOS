#pragma once
#include <stdint.h>

void vga_clear(void);
void vga_put(char c);
void vga_print(const char* s);
void vga_setcolor(uint8_t c);
void vga_get_cursor(uint8_t *row, uint8_t *column);
void vga_set_cursor(uint8_t row, uint8_t column);
void vga_scroll_region(uint8_t top, uint8_t left, uint8_t bottom, uint8_t right, uint8_t lines, uint8_t fill);
void vga_dos_graphics_begin(uint8_t mode,uint8_t palette);
void vga_dos_graphics_render(const uint8_t *memory,uint8_t mode,uint8_t palette);
void vga_dos_text_mode(void);
