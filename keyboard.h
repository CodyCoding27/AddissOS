#ifndef KEYBOARD_H
#define KEYBOARD_H
#include <stdint.h>

void keyboard_handler(void);   /* called from the IRQ1 stub */
char keyboard_getchar(void);   /* blocks until a key is available */
int keyboard_try_getchar(char *out);
/* Raw set-1 bytes for the isolated DOS keyboard-controller model. */
int keyboard_try_get_scancode(uint8_t *out);
int keyboard_scancode_available(void);

#endif
