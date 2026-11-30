#ifndef ADDISSOS_INITRD_H
#define ADDISSOS_INITRD_H
#include <stdint.h>
void initrd_init(uint32_t start, uint32_t end);
const void *initrd_find(const char *name, uint32_t *size);
void initrd_list(void);
int initrd_print_file(const char *name);
#endif
