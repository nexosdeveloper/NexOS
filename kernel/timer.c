#include "include/timer.h"
#include "include/isr.h"
#include "include/port.h"

volatile uint32_t tick_count = 0;

static void timer_callback(registers_t *r) {
    (void)r;
    tick_count++;
}

void timer_init(uint32_t frequency) {
    isr_register_handler(32, timer_callback);

    uint32_t divisor = 1193180 / frequency;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
}

void timer_sleep(uint32_t ticks) {
    uint32_t target = tick_count + ticks;
    while (tick_count < target) {
        asm volatile("hlt");
    }
}
