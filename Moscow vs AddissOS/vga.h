#pragma once
#include <stdint.h>

void vga_clear(void);
void vga_put(char c);
void vga_print(const char* s);
void vga_setcolor(uint8_t c);
