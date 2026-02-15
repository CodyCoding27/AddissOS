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

            while(!kbd_ready);
	    char c = kbd_char;
   	    kbd_ready = 0;


            if(c == '\n') {

                vga_put('\n');
                buf[pos] = 0;
                break;
            }

            if(c == '\b') {

                if(pos > 0) {
                    pos--;
                    vga_put('\b');
                    vga_put(' ');
                    vga_put('\b');
                }

                continue;
            }

            if(pos < MAX_CMD-1) {

                buf[pos++] = c;
                vga_put(c);
            }
        }

        shell_exec(buf);
    }
}
