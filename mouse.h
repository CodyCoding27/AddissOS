#ifndef ADDISSOS_MOUSE_H
#define ADDISSOS_MOUSE_H
#include <stdint.h>
struct mouse_state { int32_t x,y; uint32_t buttons; };
void mouse_init(void);
void mouse_handler(void);
void mouse_get_state(struct mouse_state *out);
#endif
