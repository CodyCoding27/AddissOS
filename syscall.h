#ifndef ADDISSOS_SYSCALL_H
#define ADDISSOS_SYSCALL_H

#include <stdint.h>

uint32_t syscall_handler(uint32_t number, uint32_t arg1,
                         uint32_t arg2, uint32_t arg3);

#endif
