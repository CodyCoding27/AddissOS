#ifndef ADDISSOS_PAGING_H
#define ADDISSOS_PAGING_H
#include <stdint.h>
void paging_init(void);
int paging_map_user_page(uint32_t address,int writable);
int paging_map_framebuffer(uint32_t physical,uint32_t size);
void paging_enable(void);
uint32_t paging_user_stack_top(void);
#endif
