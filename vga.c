#include <stdint.h>
#include "vga.h"

#define VGA_WIDTH 80
#define VGA_HEIGHT 25

static uint16_t* vga = (uint16_t*)0xB8000;

static int cursor_x = 0;
static int cursor_y = 0;

static uint8_t color = 0x0F;


/* Clear screen */
void vga_clear() {

    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        vga[i] = (color << 8) | ' ';
    }

    cursor_x = 0;
    cursor_y = 0;
}


/* Put single character */
void vga_put(char c) {

    if (c == '\n') {
        cursor_x = 0;
        cursor_y++;

        if (cursor_y >= VGA_HEIGHT)
            cursor_y = 0;

        return;
    }

    vga[cursor_y * VGA_WIDTH + cursor_x] =
        (color << 8) | c;

    cursor_x++;

    if (cursor_x >= VGA_WIDTH) {
        cursor_x = 0;
        cursor_y++;

        if (cursor_y >= VGA_HEIGHT)
            cursor_y = 0;
    }
}


/* Print string */
void vga_print(const char* s) {

    while (*s) {
        vga_put(*s++);
    }
}


/* Set color */
void vga_setcolor(uint8_t c) {
    color = c;
}
