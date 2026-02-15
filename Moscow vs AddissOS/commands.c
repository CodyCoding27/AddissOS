#include "vga.h"
#include "shell.h"

static int strcmp(const char* a,const char* b) {

    while(*a && *b) {

        if(*a != *b)
            return 1;

        a++; b++;
    }

    return *a || *b;
}

void reboot() {
    asm volatile("int $0x19");
}

void shell_exec(char* cmd) {

    if(!strcmp(cmd,"help")) {

        vga_print("Commands:\n");
        vga_print(" help   cls   about   reboot\n");

    }

    else if(!strcmp(cmd,"cls")) {

        vga_clear();
    }

    else if(!strcmp(cmd,"about")) {

        vga_print("AddissOS DOS v0.1\n");
        vga_print("Written by Wolfenstiny\n");

    }

    else if(!strcmp(cmd,"reboot")) {

        reboot();
    }

    else if(cmd[0]) {

        vga_print("Bad command\n");
    }
}
