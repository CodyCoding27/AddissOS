#include "initrd.h"
#include "vga.h"
#include <stddef.h>

#define TAR_BLOCK 512u

struct tar_header {
    char name[100]; char mode[8]; char uid[8]; char gid[8];
    char size[12]; char mtime[12]; char checksum[8]; char typeflag;
    char linkname[100]; char magic[6]; char version[2];
    char uname[32]; char gname[32]; char devmajor[8]; char devminor[8];
    char prefix[155]; char padding[12];
} __attribute__((packed));

static uint32_t archive_start;
static uint32_t archive_end;

static uint32_t tar_octal(const char *field, size_t length)
{
    uint32_t value = 0;
    for (size_t i = 0; i < length; ++i) {
        if (field[i] < '0' || field[i] > '7') break;
        value = (value << 3) + (uint32_t)(field[i] - '0');
    }
    return value;
}

static int same_name(const char *a, const char *b)
{
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == *b;
}

void initrd_init(uint32_t start, uint32_t end)
{
    archive_start = start;
    archive_end = end;
}

const void *initrd_find(const char *name, uint32_t *size)
{
    if (!archive_start || archive_end <= archive_start || !name ||
        archive_end - archive_start < TAR_BLOCK)
        return 0;

    uint32_t cursor = archive_start;
    while (cursor <= archive_end - TAR_BLOCK) {
        const struct tar_header *header = (const struct tar_header *)cursor;
        if (header->name[0] == '\0') break;

        uint32_t file_size = tar_octal(header->size, sizeof(header->size));
        uint32_t data = cursor + TAR_BLOCK;
        if (data > archive_end || file_size > archive_end - data) return 0;

        if ((header->typeflag == '0' || header->typeflag == '\0') &&
            same_name(header->name, name)) {
            if (size) *size = file_size;
            return (const void *)data;
        }

        uint32_t blocks = (file_size + TAR_BLOCK - 1u) / TAR_BLOCK;
        if (blocks > (archive_end - data) / TAR_BLOCK) return 0;
        cursor = data + blocks * TAR_BLOCK;
    }
    return 0;
}

void initrd_list(void)
{
    if (!archive_start || archive_end <= archive_start) return;
    uint32_t cursor = archive_start;

    while (cursor <= archive_end - TAR_BLOCK) {
        const struct tar_header *header = (const struct tar_header *)cursor;
        if (header->name[0] == '\0') break;

        uint32_t file_size = tar_octal(header->size, sizeof(header->size));
        uint32_t data = cursor + TAR_BLOCK;
        if (data > archive_end || file_size > archive_end - data) break;

        if (header->typeflag == '0' || header->typeflag == '\0') {
            char name[101];
            uint32_t i = 0;
            while (i < 100 && header->name[i]) {
                name[i] = header->name[i];
                ++i;
            }
            name[i] = '\0';
            vga_print(name);
            vga_put('\n');
        }

        uint32_t blocks = (file_size + TAR_BLOCK - 1u) / TAR_BLOCK;
        if (blocks > (archive_end - data) / TAR_BLOCK) break;
        cursor = data + blocks * TAR_BLOCK;
    }
}

int initrd_print_file(const char *name)
{
    uint32_t size = 0;
    const unsigned char *data = (const unsigned char *)initrd_find(name, &size);
    if (!data) {
        vga_print("cat: file not found\n");
        return 0;
    }

    for (uint32_t i = 0; i < size; ++i) vga_put((char)data[i]);
    if (size && data[size - 1] != '\n') vga_put('\n');
    return 1;
}
