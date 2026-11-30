#ifndef ADDISSOS_FAT32_H
#define ADDISSOS_FAT32_H
#include <stdint.h>
int fat32_init(void);
int fat32_is_mounted(void);
void fat32_list_root(void);
int fat32_cat(const char *name);
int fat32_read_file(const char *name, void *buffer, uint32_t capacity, uint32_t *size_out);
struct fat32_user_entry { char name[13]; uint32_t size; uint32_t attributes; };
uint32_t fat32_list_root_entries(struct fat32_user_entry *out, uint32_t capacity);
uint32_t fat32_list_entries(struct fat32_user_entry *out, uint32_t capacity);
int fat32_find_first(const char *pattern, struct fat32_user_entry *out);
int fat32_find_next(struct fat32_user_entry *out);
int fat32_change_dir(const char *path);
int fat32_get_cwd(char *out, uint32_t capacity);
#endif
