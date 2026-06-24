#ifndef NEXOS_IDT_H
#define NEXOS_IDT_H

#include <stdint.h>

void idt_init(void);
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);
void idt_load(uint32_t);

#endif
