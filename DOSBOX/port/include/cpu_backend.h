/*
 * AddissOS DOSBox-X adapter boundary.
 * New interface code; upstream DOSBox-X sources remain under ../source.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef ADDISSOS_DBX_CPU_BACKEND_H
#define ADDISSOS_DBX_CPU_BACKEND_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
 DBX_FLAG_CF=0x0001, DBX_FLAG_PF=0x0004, DBX_FLAG_AF=0x0010,
 DBX_FLAG_ZF=0x0040, DBX_FLAG_SF=0x0080, DBX_FLAG_TF=0x0100,
 DBX_FLAG_IF=0x0200, DBX_FLAG_DF=0x0400, DBX_FLAG_OF=0x0800,
 DBX_FLAG_FIXED=0x0002
};
typedef struct dbx_cpu_state {
 uint16_t ax,bx,cx,dx,si,di,bp,sp;
 uint16_t cs,ds,es,ss,ip,flags;
 uint8_t halted,interrupt_shadow,pending_irq;
 uint64_t cycles;
} dbx_cpu_state;
typedef uint8_t (*dbx_io_read8_fn)(void *opaque,uint16_t port);
typedef void (*dbx_io_write8_fn)(void *opaque,uint16_t port,uint8_t value);
typedef int (*dbx_interrupt_fn)(void *opaque,dbx_cpu_state *cpu,uint8_t vector);
typedef struct dbx_machine_bus {
 void *opaque;
 dbx_io_read8_fn in8;
 dbx_io_write8_fn out8;
 dbx_interrupt_fn interrupt;
} dbx_machine_bus;
void dbx_cpu_reset(dbx_cpu_state *cpu);
uint8_t dbx_bus_in8(const dbx_machine_bus *bus,uint16_t port);
void dbx_bus_out8(const dbx_machine_bus *bus,uint16_t port,uint8_t value);
int dbx_bus_interrupt(const dbx_machine_bus *bus,dbx_cpu_state *cpu,uint8_t vector);
#ifdef __cplusplus
}
#endif
#endif
