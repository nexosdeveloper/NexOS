#include "include/serial.h"
#include "include/port.h"
#include "include/isr.h"

#define SERIAL_PORT 0x3F8
#define SERIAL_BUF_SIZE 256

static volatile unsigned char serial_buf[SERIAL_BUF_SIZE];
static volatile int serial_buf_head = 0;
static volatile int serial_buf_tail = 0;

static void serial_irq_handler(registers_t *r) {
    (void)r;
    while (inb(SERIAL_PORT + 5) & 1) {
        unsigned char c = inb(SERIAL_PORT);
        int next = (serial_buf_head + 1) % SERIAL_BUF_SIZE;
        if (next != serial_buf_tail) {
            serial_buf[serial_buf_head] = c;
            serial_buf_head = next;
        }
    }
}

void serial_flush(void) {
    while (inb(SERIAL_PORT + 5) & 1) {
        inb(SERIAL_PORT);
    }
}

void serial_init(void) {
    outb(SERIAL_PORT + 1, 0x00);
    outb(SERIAL_PORT + 3, 0x80);
    outb(SERIAL_PORT + 0, 0x03);
    outb(SERIAL_PORT + 1, 0x00);
    outb(SERIAL_PORT + 3, 0x03);
    outb(SERIAL_PORT + 2, 0xC7);
    outb(SERIAL_PORT + 4, 0x0B);
    outb(SERIAL_PORT + 4, 0x0E);
    serial_flush();
}

void serial_enable_irq(void) {
    serial_buf_head = 0;
    serial_buf_tail = 0;
    isr_register_handler(32 + 4, serial_irq_handler);
    outb(SERIAL_PORT + 1, 0x01);
}

static int serial_is_transmit_empty(void) {
    return inb(SERIAL_PORT + 5) & 0x20;
}

int serial_readchar(void) {
    if (serial_buf_head != serial_buf_tail) {
        unsigned char c = serial_buf[serial_buf_tail];
        serial_buf_tail = (serial_buf_tail + 1) % SERIAL_BUF_SIZE;
        return (int)c;
    }
    asm volatile("cli");
    if (inb(SERIAL_PORT + 5) & 1) {
        unsigned char c = inb(SERIAL_PORT);
        asm volatile("sti");
        return (int)c;
    }
    asm volatile("sti");
    return 0;
}

void serial_flush_buffers(void) {
    asm volatile("cli");
    serial_buf_head = 0;
    serial_buf_tail = 0;
    asm volatile("sti");
}

void serial_putchar(char c) {
    while (!serial_is_transmit_empty());
    outb(SERIAL_PORT, c);
}

void serial_writestring(const char *str) {
    for (int i = 0; str[i]; i++) {
        if (str[i] == '\n') {
            serial_putchar('\r');
        }
        serial_putchar(str[i]);
    }
}
