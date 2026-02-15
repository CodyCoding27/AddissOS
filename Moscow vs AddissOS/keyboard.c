#include "keyboard.h"
#include "ports.h"

static char keymap[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=',8,
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',
    0,'*',0,' '
};

volatile char kbd_char = 0;
volatile int kbd_ready = 0;

void keyboard_handler()
{
    uint8_t sc = inb(0x60);

    if(sc & 0x80)
        return;

    char c = keymap[sc];

    if(c){
        kbd_char = c;
        kbd_ready = 1;
    }
}
