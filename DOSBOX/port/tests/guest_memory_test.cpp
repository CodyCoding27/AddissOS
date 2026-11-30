#include "guest_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    uint8_t *ram = (uint8_t *)malloc(DBX_GUEST_RAM_SIZE + 0x20000u);
    CHECK(ram != NULL);
    dbx_guest_memory m;
    CHECK(dbx_guest_memory_init(&m, ram, DBX_GUEST_RAM_SIZE + 0x20000u) == 0);
    CHECK(dbx_guest_phys_addr(&m, 0x1234, 0x5678) == 0x179B8u);
    dbx_guest_write8(&m, 0x1000, 0x0010, 0xA5);
    CHECK(ram[0x10010] == 0xA5);
    dbx_guest_write16(&m, 0x2000, 0x0010, 0xBEEF);
    CHECK(dbx_guest_read16(&m, 0x2000, 0x0010) == 0xBEEF);
    dbx_guest_write32(&m, 0x3000, 0x0020, 0x12345678u);
    CHECK(dbx_guest_read32(&m, 0x3000, 0x0020) == 0x12345678u);
    dbx_guest_write8(&m, 0xFFFF, 0x0010, 0x5A); /* 0x100000 wraps with A20 off */
    CHECK(ram[0] == 0x5A);
    dbx_guest_memory_set_a20(&m, 1);
    dbx_guest_write8(&m, 0xFFFF, 0x0010, 0xC3);
    CHECK(ram[0x100000] == 0xC3);
    const char sample[] = "DOSBOX";
    char result[sizeof(sample)];
    CHECK(dbx_guest_copy_from(&m, 0x4000, 0x0100, sample, sizeof(sample)) == 0);
    CHECK(dbx_guest_copy_to(&m, result, 0x4000, 0x0100, sizeof(result)) == 0);
    CHECK(memcmp(sample, result, sizeof(sample)) == 0);
    free(ram);
    puts("PASS guest memory: segmentation, little-endian access, A20 wrap, block copy");
    return 0;
}
