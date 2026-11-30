#include <stdint.h>

static inline int32_t sys_write(const char *text, uint32_t length)
{
    int32_t result;
    __asm__ volatile ("int $0x80"
        : "=a"(result)
        : "a"(1u), "b"(text), "c"(length), "d"(0u)
        : "memory");
    return result;
}

void user_main(void)
{
    static const char message[] =
        "Hello from AddissOS ring 3!\n"
        "This program is running with user-mode page protection.\n";
    sys_write(message, sizeof(message) - 1u);
}
