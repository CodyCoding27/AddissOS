#ifndef KEYBOARD_H
#define KEYBOARD_H

void keyboard_handler(void);   /* called from the IRQ1 stub */
char keyboard_getchar(void);   /* blocks (halts the CPU) until a key is available */

#endif
