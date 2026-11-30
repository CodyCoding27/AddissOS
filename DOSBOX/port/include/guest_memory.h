/*
 * AddissOS DOSBox-X port foundation.
 * Copyright (C) 2026 AddissOS contributors.
 * Derived design target: DOSBox-X, GNU GPL v2 or later; see ../source/dosbox-x-master/COPYING.
 * This file is newly written for the AddissOS port and is not copied upstream code.
 */
#ifndef ADDISSOS_DOSBOX_GUEST_MEMORY_H
#define ADDISSOS_DOSBOX_GUEST_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 1 MiB real-mode address space. A20 is disabled initially, matching an
 * original PC's 20-bit wraparound. The storage itself is separately owned. */
#define DBX_GUEST_RAM_SIZE (1024u * 1024u)

typedef struct dbx_guest_memory {
    uint8_t *bytes;
    size_t size;
    int a20_enabled;
} dbx_guest_memory;

int dbx_guest_memory_init(dbx_guest_memory *mem, uint8_t *backing, size_t size);
void dbx_guest_memory_set_a20(dbx_guest_memory *mem, int enabled);
uint32_t dbx_guest_phys_addr(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset);
uint8_t dbx_guest_read8(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset);
uint16_t dbx_guest_read16(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset);
uint32_t dbx_guest_read32(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset);
void dbx_guest_write8(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint8_t value);
void dbx_guest_write16(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint16_t value);
void dbx_guest_write32(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint32_t value);
int dbx_guest_copy_from(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, const void *src, size_t length);
int dbx_guest_copy_to(const dbx_guest_memory *mem, void *dst, uint16_t segment, uint16_t offset, size_t length);

#ifdef __cplusplus
}
#endif
#endif
