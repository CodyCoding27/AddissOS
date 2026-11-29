#ifndef KEYBOARD_H
#define KEYBOARD_H

extern volatile char kbd_char;
extern volatile int kbd_ready;

void keyboard_handler(void);

#endif
