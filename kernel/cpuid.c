#include "include/cpuid.h"

int cpuid_supported(void) {
    int supported = 0;
    asm volatile(
        "pushfl\n"
        "popl %%eax\n"
        "movl %%eax, %%ecx\n"
        "xorl $0x200000, %%eax\n"
        "pushl %%eax\n"
        "popfl\n"
        "pushfl\n"
        "popl %%eax\n"
        "xorl %%ecx, %%eax\n"
        "movl %%eax, %0\n"
        : "=r"(supported) : : "eax", "ecx");
    return supported != 0;
}

void cpuid_get_vendor(char *buf, size_t size) {
    if (!buf || size < 13) return;

    unsigned int eax, ebx, ecx, edx;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));

    buf[0] = ebx & 0xFF;
    buf[1] = (ebx >> 8) & 0xFF;
    buf[2] = (ebx >> 16) & 0xFF;
    buf[3] = (ebx >> 24) & 0xFF;
    buf[4] = edx & 0xFF;
    buf[5] = (edx >> 8) & 0xFF;
    buf[6] = (edx >> 16) & 0xFF;
    buf[7] = (edx >> 24) & 0xFF;
    buf[8] = ecx & 0xFF;
    buf[9] = (ecx >> 8) & 0xFF;
    buf[10] = (ecx >> 16) & 0xFF;
    buf[11] = (ecx >> 24) & 0xFF;
    buf[12] = '\0';
}

void cpuid_get_brand(char *buf, size_t size) {
    if (!buf || size < 48) return;

    unsigned int eax, ebx, ecx, edx;

    eax = 0x80000000;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(eax));
    if (eax < 0x80000004) {
        buf[0] = '\0';
        return;
    }

    unsigned int *data = (unsigned int *)buf;
    for (int i = 0; i < 3; i++) {
        asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0x80000002 + i));
        data[i * 4 + 0] = eax;
        data[i * 4 + 1] = ebx;
        data[i * 4 + 2] = ecx;
        data[i * 4 + 3] = edx;
    }
    buf[47] = '\0';
}
