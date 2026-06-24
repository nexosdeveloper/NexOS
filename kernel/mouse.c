#include "include/mouse.h"
#include "include/isr.h"
#include "include/port.h"
#include "include/vga.h"
#include "include/serial.h"

#define MOUSE_IRQ  44
#define TIMEOUT    100000

static volatile int mouse_avail;
static volatile int mx, my, mbuttons;
static int prev_buttons;

static int ps2_wait_write(void) {
    int t = TIMEOUT;
    while (t-- && (inb(0x64) & 0x02)) asm volatile("pause");
    return t > 0;
}

static int ps2_wait_read(void) {
    int t = TIMEOUT;
    while (t-- && !(inb(0x64) & 0x01)) asm volatile("pause");
    return t > 0;
}

static void mouse_irq_handler(registers_t *r) {
    (void)r;
    static int cycle;
    static uint8_t buf[3];

    if (!(inb(0x64) & 0x01)) return;
    uint8_t data = inb(0x60);

    buf[cycle++] = data;
    if (cycle == 3) {
        cycle = 0;
        int dx = (int)(int8_t)buf[1];
        int dy = -(int)(int8_t)buf[2];
        int b = buf[0] & 7;
        mx += dx;
        my += dy;
        if (mx < 0) mx = 0;
        if (mx > 79) mx = 79;
        if (my < 0) my = 0;
        if (my > 24) my = 24;
        mbuttons = b;
        mouse_avail = 1;
    }
}

void mouse_init(void) {
    mouse_avail = 0;
    mx = 40;
    my = 12;
    mbuttons = 0;
    prev_buttons = 0;

    if (!ps2_wait_write()) { serial_writestring("[WARN] Mouse: PS/2 wait failed\n"); return; }
    outb(0x64, 0xA8);

    if (!ps2_wait_write()) return;
    outb(0x64, 0x20);
    if (!ps2_wait_read()) { serial_writestring("[WARN] Mouse: no response\n"); return; }
    uint8_t config = inb(0x60);

    config |= 0x02;
    config |= 0x20;

    if (!ps2_wait_write()) return;
    outb(0x64, 0x60);
    if (!ps2_wait_write()) return;
    outb(0x60, config);

    isr_register_handler(MOUSE_IRQ, mouse_irq_handler);

    if (!ps2_wait_write()) return;
    outb(0x64, 0xD4);
    if (!ps2_wait_write()) return;
    outb(0x60, 0xF4);

    if (!ps2_wait_read()) return;
    uint8_t ack = inb(0x60);
    if (ack != 0xFA) {
        vga_writestring("[WARN] Mouse ACK failed\n");
        serial_writestring("[WARN] Mouse ACK failed\n");
        return;
    }

    mouse_avail = 1;
    vga_writestring("[OK] Mouse initialized\n");
    serial_writestring("[OK] Mouse initialized\n");
}

void mouse_get_state(mouse_state_t *state) {
    int flags;
    asm volatile("cli");
    state->x = mx;
    state->y = my;
    state->buttons = mbuttons;
    flags = mouse_avail;
    asm volatile("sti");
    (void)flags;
}

int mouse_present(void) {
    return mouse_avail;
}

void mouse_draw_cursor(void) {
    mouse_state_t ms;
    mouse_get_state(&ms);
    if (ms.x < 0 || ms.x > 79 || ms.y < 0 || ms.y > 24) return;

    uint16_t *vga = (uint16_t *)0xB8000;
    int pos = ms.y * 80 + ms.x;
    uint16_t cell = vga[pos];
    uint8_t ch = cell & 0xFF;
    uint8_t attr = (cell >> 8) & 0xFF;
    uint8_t fg = attr & 0x0F;
    uint8_t bg = (attr >> 4) & 0x0F;
    uint8_t new_attr = (fg << 4) | bg;
    vga[pos] = ch | (new_attr << 8);
}
