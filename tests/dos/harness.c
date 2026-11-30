#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "dos.h"
#include "fat32.h"
#include "keyboard.h"

static char output[8192];
static unsigned used;
static uint8_t cursor_row, cursor_column;
static uint32_t mock_bios_ticks;
static uint32_t mock_pit_ticks;
uint32_t timer_get_ticks(void) { return mock_pit_ticks; }
uint32_t timer_get_bios_ticks(void) { return mock_bios_ticks; }
void timer_set_bios_ticks(uint32_t value) { mock_bios_ticks = value; }

void vga_clear(void) { cursor_row = 0; cursor_column = 0; }
void vga_get_cursor(uint8_t *row, uint8_t *column) {
    if (row) *row = cursor_row;
    if (column) *column = cursor_column;
}
void vga_set_cursor(uint8_t row, uint8_t column) {
    cursor_row = row; cursor_column = column;
}
void vga_scroll_region(uint8_t top, uint8_t left, uint8_t bottom, uint8_t right, uint8_t lines, uint8_t fill) {
    (void)top; (void)left; (void)bottom; (void)right; (void)lines; (void)fill;
}
void vga_dos_graphics_begin(uint8_t mode,uint8_t palette) { (void)mode; (void)palette; }
void vga_dos_graphics_render(const uint8_t *memory,uint8_t mode,uint8_t palette) { (void)memory; (void)mode; (void)palette; }
void vga_dos_text_mode(void) {}

void vga_put(char c) {
    if (used + 1 < sizeof(output)) { output[used++] = c; output[used] = 0; }
}
void vga_print(const char *s) { while (*s) vga_put(*s++); }
char keyboard_getchar(void) { return '\r'; }
int keyboard_try_getchar(char *out) { (void)out; return 0; }
int keyboard_try_get_scancode(uint8_t *out) { (void)out; return 0; }
int keyboard_scancode_available(void) { return 0; }

static int mock_find_pending;
int fat32_find_first(const char *pattern, struct fat32_user_entry *out) {
    if (strcmp(pattern, "*.TXT") && strcmp(pattern, "*.*") && strcmp(pattern, "*")) return 0;
    strcpy(out->name, "TESTDATA.TXT"); out->size = 5; out->attributes = 0;
    mock_find_pending = 1; return 1;
}
int fat32_find_next(struct fat32_user_entry *out) {
    (void)out; mock_find_pending = 0; return 0;
}

int fat32_read_file(const char *name, void *buffer, uint32_t cap, uint32_t *size) {
    const char *root = getenv("DOS_TEST_FIXTURE_DIR");
    char path[512];
    if (!root) return 0;
    if (snprintf(path, sizeof(path), "%s/%s", root, name) >= (int)sizeof(path)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buffer, 1, cap, f);
    int extra = fgetc(f);
    fclose(f);
    if (extra != EOF) return 0;
    if (size) *size = (uint32_t)n;
    return 1;
}

static int test_args(const char *name, const char *args, const char *expected) {
    used = 0; output[0] = 0;
    int ok = dos_run_file_args(name, args);
    if (ok && strstr(output, expected)) {
        printf("PASS %-12s %s\n", name, expected);
        return 0;
    }
    printf("FAIL %-12s run=%d output=[%s] expected=[%s]\n", name, ok, output, expected);
    return 1;
}
static int test(const char *name, const char *expected) { return test_args(name, "", expected); }
static int test_upstream_args(const char *name, const char *args, const char *expected) {
    used = 0; output[0] = 0;
    int ok = dos_run_file_upstream_args(name, args);
    if (ok && strstr(output, expected)) {
        printf("PASS UPSTREAM %-12s %s\n", name, expected);
        return 0;
    }
    printf("FAIL UPSTREAM %-12s run=%d output=[%s] expected=[%s]\n", name, ok, output, expected);
    return 1;
}
static int test_upstream(const char *name, const char *expected) { return test_upstream_args(name, "", expected); }

int main(void) {
    int failures = 0;
    failures += test("DOSDEMO.COM", "HELLO FROM DOS COM!");
    failures += test("DOSDEMO.EXE", "HELLO FROM DOS MZ EXE!");
    failures += test("MZONLY", "HELLO FROM DOS MZ EXE!");
    failures += test("RELOC.EXE", "MZ RELOCATION PASS");
    failures += test("CPU.COM", "CPU FLAGS/ALU PASS");
    failures += test("VECTORS.COM", "INT VECTOR PASS");
    failures += test("MEMORY.COM", "DOS MEMORY API PASS");
    failures += test("HANDLES.COM", "MULTI-HANDLE PASS");
    failures += test("SEEK.COM", "EOF SEEK PASS");
    failures += test("VIDEO.COM", "BIOS VIDEO CURSOR PASS");
    failures += test("FIND.COM", "DOS FIND FIRST/NEXT PASS");
    failures += test("TIMER.COM", "BIOS TIMER PASS");
    failures += test("BDA.COM", "BIOS DATA AREA CLOCK PASS");
    failures += test_args("ARGS.COM", "alpha beta", "PSP COMMAND TAIL PASS");
    failures += test("STRINGS.COM", "hello");
    failures += test("STRINGS.COM", "REP MOVSB PASS");
    failures += test("FILE.COM", "hello");
    failures += test("FILE.COM", "DOS FILE API PASS");
    failures += test_upstream("DOSDEMO.COM", "HELLO FROM DOS COM!");
    failures += test_upstream("DOSDEMO.EXE", "HELLO FROM DOS MZ EXE!");
    failures += test_upstream("MZONLY", "HELLO FROM DOS MZ EXE!");
    failures += test_upstream("RELOC.EXE", "MZ RELOCATION PASS");
    failures += test_upstream("CPU.COM", "CPU FLAGS/ALU PASS");
    failures += test_upstream("VECTORS.COM", "INT VECTOR PASS");
    failures += test_upstream("MEMORY.COM", "DOS MEMORY API PASS");
    failures += test_upstream("HANDLES.COM", "MULTI-HANDLE PASS");
    failures += test_upstream("SEEK.COM", "EOF SEEK PASS");
    failures += test_upstream("VIDEO.COM", "BIOS VIDEO CURSOR PASS");
    failures += test_upstream("FIND.COM", "DOS FIND FIRST/NEXT PASS");
    failures += test_upstream("TIMER.COM", "BIOS TIMER PASS");
    failures += test_upstream("BDA.COM", "BIOS DATA AREA CLOCK PASS");
    failures += test_upstream("CGA.COM", "CGA BIOS PIXEL PASS");
    failures += test_upstream_args("ARGS.COM", "alpha beta", "PSP COMMAND TAIL PASS");
    failures += test_upstream("STRINGS.COM", "REP MOVSB PASS");
    failures += test_upstream("FILE.COM", "DOS FILE API PASS");
    printf("DOS regression tests: %s (%d failure(s))\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
