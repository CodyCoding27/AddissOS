#ifndef ADDISSOS_ELF_H
#define ADDISSOS_ELF_H

#include <stdint.h>

enum elf_kind {
    ELF_KIND_UNKNOWN = 0,
    ELF_KIND_RELOCATABLE,
    ELF_KIND_EXECUTABLE,
    ELF_KIND_SHARED,
    ELF_KIND_CORE
};

struct elf_info {
    uint8_t elf_class;
    uint8_t data_encoding;
    uint16_t type;
    uint16_t machine;
    uint32_t entry;
    uint16_t program_header_count;
    enum elf_kind kind;
};

/* Identify an ELF image without loading or executing it. */
int elf_inspect(const void *image, uint32_t image_size, struct elf_info *out);

/* Load a supported ELF32/i386 ET_EXEC image into the user address space. */
int elf_load(const void *image, uint32_t image_size, uint32_t *entry_out);

const char *elf_kind_name(enum elf_kind kind);
const char *elf_machine_name(uint16_t machine);

#endif
