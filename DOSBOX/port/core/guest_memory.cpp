/* AddissOS DOSBox-X port foundation; newly written adapter code. */
#include "guest_memory.h"
#include <string.h>

static uint32_t wrap_addr(const dbx_guest_memory *mem, uint32_t address) {
    if (!mem || !mem->bytes || mem->size == 0) return 0;
    if (!mem->a20_enabled) address &= 0xFFFFFu;
    return (uint32_t)(address % mem->size);
}

int dbx_guest_memory_init(dbx_guest_memory *mem, uint8_t *backing, size_t size) {
    if (!mem || !backing || size < DBX_GUEST_RAM_SIZE) return -1;
    mem->bytes = backing;
    mem->size = size;
    mem->a20_enabled = 0;
    memset(backing, 0, size);
    return 0;
}

void dbx_guest_memory_set_a20(dbx_guest_memory *mem, int enabled) {
    if (mem) mem->a20_enabled = enabled ? 1 : 0;
}

uint32_t dbx_guest_phys_addr(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset) {
    return wrap_addr(mem, ((uint32_t)segment << 4) + (uint32_t)offset);
}

uint8_t dbx_guest_read8(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset) {
    return mem && mem->bytes ? mem->bytes[dbx_guest_phys_addr(mem, segment, offset)] : 0xFF;
}

uint16_t dbx_guest_read16(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset) {
    uint16_t lo = dbx_guest_read8(mem, segment, offset);
    uint16_t hi = dbx_guest_read8(mem, segment, (uint16_t)(offset + 1u));
    return (uint16_t)(lo | (hi << 8));
}

uint32_t dbx_guest_read32(const dbx_guest_memory *mem, uint16_t segment, uint16_t offset) {
    uint32_t lo = dbx_guest_read16(mem, segment, offset);
    uint32_t hi = dbx_guest_read16(mem, segment, (uint16_t)(offset + 2u));
    return lo | (hi << 16);
}

void dbx_guest_write8(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint8_t value) {
    if (mem && mem->bytes) mem->bytes[dbx_guest_phys_addr(mem, segment, offset)] = value;
}

void dbx_guest_write16(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint16_t value) {
    dbx_guest_write8(mem, segment, offset, (uint8_t)value);
    dbx_guest_write8(mem, segment, (uint16_t)(offset + 1u), (uint8_t)(value >> 8));
}

void dbx_guest_write32(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, uint32_t value) {
    dbx_guest_write16(mem, segment, offset, (uint16_t)value);
    dbx_guest_write16(mem, segment, (uint16_t)(offset + 2u), (uint16_t)(value >> 16));
}

int dbx_guest_copy_from(dbx_guest_memory *mem, uint16_t segment, uint16_t offset, const void *src, size_t length) {
    if (!mem || !mem->bytes || (!src && length)) return -1;
    const uint8_t *in = (const uint8_t *)src;
    for (size_t i = 0; i < length; ++i) dbx_guest_write8(mem, segment, (uint16_t)(offset + i), in[i]);
    return 0;
}

int dbx_guest_copy_to(const dbx_guest_memory *mem, void *dst, uint16_t segment, uint16_t offset, size_t length) {
    if (!mem || !mem->bytes || (!dst && length)) return -1;
    uint8_t *out = (uint8_t *)dst;
    for (size_t i = 0; i < length; ++i) out[i] = dbx_guest_read8(mem, segment, (uint16_t)(offset + i));
    return 0;
}
