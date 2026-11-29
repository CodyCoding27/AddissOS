#include <stdint.h>
#include "keyboard.h"
#include "ports.h"

/* scancode set 1 -> ASCII */
static const char keymap[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=',8,
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',
    0,'*',0,' '
};

static const char keymap_shift[128] = {
    0,27,'!','@','#','$','%','^','&','*','(',')','_','+',8,
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',
    0,'*',0,' '
};

#define KBD_BUF 64

static volatile char buf[KBD_BUF];
static volatile int head = 0;   /* written by the IRQ handler */
static volatile int tail = 0;   /* read by keyboard_getchar   */
static int shift = 0;

void keyboard_handler(void)
{
    uint8_t sc = inb(0x60);

    if (sc == 0x2A || sc == 0x36) { shift = 1; return; }   /* shift down */
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }   /* shift up   */
    if (sc & 0x80) return;                                 /* other key releases */

    char c = shift ? keymap_shift[sc] : keymap[sc];
    if (!c) return;

    int next = (head + 1) % KBD_BUF;
    if (next != tail) {          /* drop the key only if the buffer is full */
        buf[head] = c;
        head = next;
    }
}

char keyboard_getchar(void)
{
    for (;;) {
        asm volatile("cli");
        if (head != tail) break;
        /* sti takes effect after the next instruction, so no key can slip
           in between sti and hlt and be missed */
        asm volatile("sti; hlt");
    }

    char c = buf[tail];
    tail = (tail + 1) % KBD_BUF;
    asm volatile("sti");
    return c;
}
