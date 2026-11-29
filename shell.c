#include <stdint.h>
#include "vga.h"
#include "keyboard.h"
#include "shell.h"
#define MAX_CMD 128

void shell_run() {

    char buf[MAX_CMD];
    int pos;

    while(1) {

        vga_print("A:\\> ");

        pos = 0;

        while(1) {

            char c = keyboard_getchar();

            if(c == '\n') {

                vga_put('\n');
                buf[pos] = 0;
                break;
            }

            if(c == '\b') {

                if(pos > 0) {
                    pos--;
                    vga_put('\b');   /* vga_put erases the cell itself */
                }

                continue;
            }

            if(c < 32)   /* ignore tab, esc and other control keys */
                continue;

            if(pos < MAX_CMD-1) {

                buf[pos++] = c;
                vga_put(c);
            }
        }

        shell_exec(buf);
    }
}
