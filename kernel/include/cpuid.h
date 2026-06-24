#ifndef NEXOS_CPUID_H
#define NEXOS_CPUID_H

#include <stdint.h>
#include <stddef.h>

int cpuid_supported(void);
void cpuid_get_vendor(char *buf, size_t size);
void cpuid_get_brand(char *buf, size_t size);

#endif
