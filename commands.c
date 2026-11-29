#include "vga.h"
#include "shell.h"
#include "ports.h"

/* returns 0 when equal (like the standard strcmp) */
static int strcmp(const char* a,const char* b) {

    while(*a && *b) {

        if(*a != *b)
            return 1;

        a++; b++;
    }

    return *a || *b;
}

/* returns 1 if s starts with prefix */
static int starts_with(const char* s, const char* prefix) {

    while(*prefix) {
        if(*s++ != *prefix++)
            return 0;
    }

    return 1;
}

static void reboot(void) {

    /* ask the keyboard controller to pulse the CPU reset line */
    uint8_t status;
    do {
        status = inb(0x64);
    } while(status & 0x02);

    outb(0x64, 0xFE);

    /* if that did not work, stop here */
    for(;;)
        asm volatile("cli; hlt");
}

void shell_exec(char* cmd) {

    if(!strcmp(cmd,"help")) {

        vga_print("Commands:\n");
        vga_print(" help   cls   about   echo   reboot\n");

    }

    else if(!strcmp(cmd,"cls")) {

        vga_clear();
    }

    else if(!strcmp(cmd,"about")) {

        vga_print("AddissOS DOS v0.1\n");
        vga_print("Written by Wolfenstiny\n");

    }

    else if(!strcmp(cmd,"echo") || starts_with(cmd,"echo ")) {

        if(cmd[4] == ' ')
            vga_print(cmd + 5);

        vga_put('\n');
    }

    else if(!strcmp(cmd,"reboot")) {

        reboot();
    }

    else if(cmd[0]) {

        vga_print("Bad command\n");
    }
}
