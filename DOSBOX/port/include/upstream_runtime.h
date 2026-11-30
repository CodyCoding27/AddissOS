/* AddissOS runtime boundary for the upstream DOSBox-X 8086 core.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef ADDISSOS_DBX_UPSTREAM_RUNTIME_H
#define ADDISSOS_DBX_UPSTREAM_RUNTIME_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct dbx8086_state {
 uint16_t ax,cx,dx,bx,sp,bp,si,di;
 uint16_t es,cs,ss,ds,ip,flags;
 uint32_t instructions;
 uint8_t halted,faulted;
 uint8_t last_interrupt,last_exception;
} dbx8086_state;
typedef int (*dbx8086_interrupt_fn)(void *opaque,uint8_t vector,dbx8086_state *state);
typedef uint32_t (*dbx8086_io_read_fn)(void *opaque,uint16_t port,uint8_t width);
typedef void (*dbx8086_io_write_fn)(void *opaque,uint16_t port,uint32_t value,uint8_t width);
int dbx8086_init(uint8_t *memory,uint32_t memory_size);
void dbx8086_set_interrupt_handler(dbx8086_interrupt_fn fn,void *opaque);
void dbx8086_set_io_handlers(dbx8086_io_read_fn read_fn,dbx8086_io_write_fn write_fn,void *opaque);
int dbx8086_set_state(const dbx8086_state *state);
int dbx8086_get_state(dbx8086_state *state);
int dbx8086_run(uint32_t instruction_budget);
#ifdef __cplusplus
}
#endif
#endif
