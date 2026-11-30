#include "elf.h"
#include "paging.h"
#include "memory.h"

#define ELF_ET_REL 1u
#define ELF_ET_EXEC 2u
#define ELF_ET_DYN 3u
#define ELF_ET_CORE 4u
#define ELF_PT_LOAD 1u
#define ELF_PF_W 2u
#define ELF_CLASS_32 1u
#define ELF_CLASS_64 2u
#define ELF_DATA_LSB 1u
#define ELF_MACHINE_386 3u
#define USER_BASE 0x00400000u
#define USER_LIMIT 0x00800000u
#define PAGE_SIZE 4096u

struct elf_common_header {
    unsigned char ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
} __attribute__((packed));

struct elf32_header {
    unsigned char ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t phoff;
    uint32_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} __attribute__((packed));

struct elf32_program {
    uint32_t type;
    uint32_t offset;
    uint32_t vaddr;
    uint32_t paddr;
    uint32_t filesz;
    uint32_t memsz;
    uint32_t flags;
    uint32_t align;
} __attribute__((packed));

static int range_inside(uint32_t start, uint32_t length,
                        uint32_t low, uint32_t high)
{
    return start >= low && start < high && length <= high - start;
}

static int classify_type(uint16_t type, enum elf_kind *kind)
{
    switch (type) {
    case ELF_ET_REL: *kind = ELF_KIND_RELOCATABLE; return 1;
    case ELF_ET_EXEC: *kind = ELF_KIND_EXECUTABLE; return 1;
    case ELF_ET_DYN: *kind = ELF_KIND_SHARED; return 1;
    case ELF_ET_CORE: *kind = ELF_KIND_CORE; return 1;
    default: return 0;
    }
}

const char *elf_kind_name(enum elf_kind kind)
{
    switch (kind) {
    case ELF_KIND_RELOCATABLE: return "relocatable (ET_REL)";
    case ELF_KIND_EXECUTABLE: return "executable (ET_EXEC)";
    case ELF_KIND_SHARED: return "shared object (ET_DYN)";
    case ELF_KIND_CORE: return "core dump (ET_CORE)";
    default: return "unknown";
    }
}

const char *elf_machine_name(uint16_t machine)
{
    switch (machine) {
    case 3: return "Intel 80386";
    case 62: return "x86-64";
    case 40: return "ARM";
    case 183: return "AArch64";
    default: return "unknown architecture";
    }
}

/*
 * Identify an ELF image without loading or executing it.
 * ELF64 files can be classified, but are not loadable by this 32-bit kernel.
 *
 * Returns: 0 success, 1 too small, 2 bad magic, 3 unsupported class/encoding,
 * 4 unsupported identification version, 5 malformed header, 6 unknown type.
 */
int elf_inspect(const void *image, uint32_t image_size, struct elf_info *out)
{
    if (!image || !out || image_size < sizeof(struct elf_common_header))
        return 1;

    const unsigned char *bytes = (const unsigned char *)image;
    if (bytes[0] != 0x7F || bytes[1] != 'E' ||
        bytes[2] != 'L' || bytes[3] != 'F')
        return 2;

    if ((bytes[4] != ELF_CLASS_32 && bytes[4] != ELF_CLASS_64) ||
        bytes[5] != ELF_DATA_LSB)
        return 3;
    if (bytes[6] != 1u)
        return 4;

    const struct elf_common_header *common =
        (const struct elf_common_header *)image;
    if (common->version != 1u)
        return 5;

    enum elf_kind kind;
    if (!classify_type(common->type, &kind))
        return 6;

    out->elf_class = bytes[4];
    out->data_encoding = bytes[5];
    out->type = common->type;
    out->machine = common->machine;
    out->entry = 0;
    out->program_header_count = 0;
    out->kind = kind;

    /* The common ELF header prefix is enough to classify an ELF64 file. */
    if (bytes[4] == ELF_CLASS_64)
        return 0;

    if (image_size < sizeof(struct elf32_header))
        return 1;

    const struct elf32_header *h = (const struct elf32_header *)image;
    if (h->ehsize != sizeof(*h))
        return 5;

    out->entry = h->entry;
    out->program_header_count = h->phnum;
    return 0;
}

/* Load a supported ELF32/i386 ET_EXEC image into the user address space. */
int elf_load(const void *image, uint32_t image_size, uint32_t *entry_out)
{
    struct elf_info info;
    if (!entry_out || elf_inspect(image, image_size, &info) != 0)
        return 1;
    if (info.elf_class != ELF_CLASS_32 ||
        info.kind != ELF_KIND_EXECUTABLE ||
        info.machine != ELF_MACHINE_386)
        return 2;

    const unsigned char *bytes = (const unsigned char *)image;
    const struct elf32_header *header = (const struct elf32_header *)image;

    if (header->phentsize != sizeof(struct elf32_program) ||
        header->phnum == 0 || header->phnum > 16)
        return 3;

    uint32_t phbytes = (uint32_t)header->phnum * header->phentsize;
    if (header->phoff > image_size || phbytes > image_size - header->phoff)
        return 4;

    int loaded = 0;
    const struct elf32_program *programs =
        (const struct elf32_program *)(bytes + header->phoff);

    for (uint32_t i = 0; i < header->phnum; ++i) {
        const struct elf32_program *p = &programs[i];
        if (p->type != ELF_PT_LOAD || p->memsz == 0)
            continue;
        if (p->filesz > p->memsz ||
            p->offset > image_size ||
            p->filesz > image_size - p->offset ||
            !range_inside(p->vaddr, p->memsz, USER_BASE, USER_LIMIT))
            return 5;

        uint32_t first = p->vaddr & ~(PAGE_SIZE - 1u);
        uint32_t last = (p->vaddr + p->memsz - 1u) & ~(PAGE_SIZE - 1u);
        /* Map writable while the kernel copies segment contents. */
        for (uint32_t page = first;; page += PAGE_SIZE) {
            if (!paging_map_user_page(page, 1))
                return 6;
            memset((void *)page, 0, PAGE_SIZE);
            if (page == last)
                break;
            if (page > 0xFFFFFFFFu - PAGE_SIZE)
                return 5;
        }

        memcpy((void *)p->vaddr, bytes + p->offset, p->filesz);

        /* Apply the ELF segment's final user permissions after loading. */
        for (uint32_t page = first;; page += PAGE_SIZE) {
            if (!paging_map_user_page(page, (p->flags & ELF_PF_W) != 0))
                return 6;
            if (page == last)
                break;
        }
        loaded = 1;
    }

    if (!loaded || header->entry < USER_BASE || header->entry >= USER_LIMIT)
        return 7;

    *entry_out = header->entry;
    return 0;
}
