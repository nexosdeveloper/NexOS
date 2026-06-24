#ifndef NEXOS_SERIAL_H
#define NEXOS_SERIAL_H

void serial_init(void);
void serial_enable_irq(void);
void serial_flush(void);
void serial_flush_buffers(void);
void serial_putchar(char c);
void serial_writestring(const char *str);
int serial_readchar(void);

#endif
