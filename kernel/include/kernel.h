#ifndef NEXOS_KERNEL_H
#define NEXOS_KERNEL_H

#define PANIC(msg) \
    do { \
        vga_writestring("PANIC: "); \
        vga_writestring(msg); \
        vga_writestring(" at "); \
        vga_writestring(__FILE__); \
        vga_writestring(":"); \
        char line[12]; \
        int n = __LINE__; \
        char *p = line + 11; \
        *p = 0; \
        do { *--p = '0' + (n % 10); n /= 10; } while (n); \
        vga_writestring(p); \
        vga_putchar('\n'); \
        asm volatile("cli; hlt"); \
    } while (0)

#endif
