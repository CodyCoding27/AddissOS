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
#define KBD_RAW_BUF 128

static volatile char buf[KBD_BUF];
static volatile int head = 0;   /* written by the IRQ handler */
static volatile int tail = 0;   /* read by keyboard_getchar   */
static int shift = 0;
static volatile uint8_t raw_buf[KBD_RAW_BUF];
static volatile unsigned raw_head = 0, raw_tail = 0;

void keyboard_handler(void)
{
    uint8_t sc = inb(0x60);

    /* Keep an independent raw stream: DOS IN 60h must not steal the
       translated keystrokes used by the native shell. */
    unsigned raw_next = (raw_head + 1u) % KBD_RAW_BUF;
    if (raw_next != raw_tail) {
        raw_buf[raw_head] = sc;
        raw_head = raw_next;
    }

    if (sc == 0x2A || sc == 0x36) { shift = 1; return; }   /* shift down */
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }   /* shift up   */
    if (sc & 0x80) return;                                 /* other key releases */

    char c = shift ? keymap_shift[sc] : keymap[sc];
    /* The DOS title says the game is controlled with the numeric keypad.
       Preserve keypad digits as ASCII while retaining their raw scan codes. */
    switch (sc) {
        case 0x47: c='7'; break; case 0x48: c='8'; break; case 0x49: c='9'; break;
        case 0x4B: c='4'; break; case 0x4C: c='5'; break; case 0x4D: c='6'; break;
        case 0x4F: c='1'; break; case 0x50: c='2'; break; case 0x51: c='3'; break;
        case 0x52: c='0'; break; case 0x53: c='.'; break;
        default: break;
    }
    if (!c) return;

    int next = (head + 1) % KBD_BUF;
    if (next != tail) {          /* drop the key only if the buffer is full */
        buf[head] = c;
        head = next;
    }
}

int keyboard_try_getchar(char *out)
{
    int have=0;
    asm volatile("cli");
    if(head!=tail){*out=buf[tail];tail=(tail+1)%KBD_BUF;have=1;}
    asm volatile("sti");
    return have;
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

int keyboard_try_get_scancode(uint8_t *out)
{
    int have = 0;
    asm volatile("cli");
    if (raw_head != raw_tail) {
        if (out) *out = raw_buf[raw_tail];
        raw_tail = (raw_tail + 1u) % KBD_RAW_BUF;
        have = 1;
    }
    asm volatile("sti");
    return have;
}

int keyboard_scancode_available(void)
{
    int have;
    asm volatile("cli");
    have = (raw_head != raw_tail);
    asm volatile("sti");
    return have;
}
