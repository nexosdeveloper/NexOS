#include "include/keyboard.h"
#include "include/isr.h"
#include "include/port.h"
#include "include/serial.h"
#include "include/vga.h"

#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_STATUS_PORT 0x64

#define BUFFER_SIZE 256
#define TIMEOUT     100000

static volatile char key_buffer[BUFFER_SIZE];
static volatile int buffer_head = 0;
static volatile int buffer_tail = 0;

static const char scancode_ascii[] = {
    0, KEY_ESC, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    0, 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,
    '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0,
    ' ', 0,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10
};

static const char shift_scancode_ascii[] = {
    0, KEY_ESC, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    0, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0,
    '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0, '*', 0,
    ' ', 0,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10
};

static volatile int shift_pressed = 0;
static volatile int ctrl_pressed = 0;
static volatile int e0_prefix = 0;

static void push_key(char c) {
    int next = (buffer_head + 1) % BUFFER_SIZE;
    if (next != buffer_tail) {
        key_buffer[buffer_head] = c;
        buffer_head = next;
    }
}

static void process_scancode(uint8_t scancode) {
    if (scancode == 0xE0) {
        e0_prefix = 1;
        return;
    }

    if (e0_prefix) {
        e0_prefix = 0;
        if ((scancode & 0x80) == 0) {
            switch (scancode) {
                case 0x48: push_key(KEY_UP); return;
                case 0x50: push_key(KEY_DOWN); return;
                case 0x4B: push_key(KEY_LEFT); return;
                case 0x4D: push_key(KEY_RIGHT); return;
                case 0x47: push_key(KEY_HOME); return;
                case 0x4F: push_key(KEY_END); return;
            }
        }
        return;
    }

    if (scancode & 0x80) {
        uint8_t released = scancode & 0x7F;
        if (released == 0x2A || released == 0x36) {
            shift_pressed = 0;
        }
        if (released == 0x1D) {
            ctrl_pressed = 0;
        }
        return;
    }

    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
        return;
    }

    if (scancode == 0x1D) {
        ctrl_pressed = 1;
        return;
    }

    char c;
    if (ctrl_pressed) {
        if (shift_pressed) {
            if (scancode < sizeof(shift_scancode_ascii)) {
                c = shift_scancode_ascii[scancode];
            } else { return; }
        } else {
            if (scancode < sizeof(scancode_ascii)) {
                c = scancode_ascii[scancode];
            } else { return; }
        }
        if (c >= 'a' && c <= 'z') {
            c = c - 'a' + 1;
        } else if (c >= 'A' && c <= 'Z') {
            c = c - 'A' + 1;
        } else {
            return;
        }
    } else if (shift_pressed) {
        if (scancode < sizeof(shift_scancode_ascii)) {
            c = shift_scancode_ascii[scancode];
        } else {
            return;
        }
    } else {
        if (scancode < sizeof(scancode_ascii)) {
            c = scancode_ascii[scancode];
        } else {
            return;
        }
    }

    if (c == 0) return;

    push_key(c);
}

static void keyboard_callback(registers_t *r) {
    (void)r;
    if (inb(KEYBOARD_STATUS_PORT) & 0x01) {
        uint8_t scancode = inb(KEYBOARD_DATA_PORT);
        process_scancode(scancode);
    }
}

int keyboard_poll(void) {
    if (buffer_head != buffer_tail) {
        char c = key_buffer[buffer_tail];
        buffer_tail = (buffer_tail + 1) % BUFFER_SIZE;
        return (int)(unsigned char)c;
    }

    asm volatile("cli");
    while (inb(KEYBOARD_STATUS_PORT) & 0x01) {
        uint8_t scancode = inb(KEYBOARD_DATA_PORT);
        outb(0x20, 0x20);
        process_scancode(scancode);
    }
    asm volatile("sti");

    if (buffer_head != buffer_tail) {
        char c = key_buffer[buffer_tail];
        buffer_tail = (buffer_tail + 1) % BUFFER_SIZE;
        return (int)(unsigned char)c;
    }
    return -1;
}

static int wait_write(void) {
    int t = TIMEOUT;
    while (t-- && (inb(KEYBOARD_STATUS_PORT) & 0x02)) {
        asm volatile("pause");
    }
    return t > 0;
}

static int wait_read(void) {
    int t = TIMEOUT;
    while (t-- && !(inb(KEYBOARD_STATUS_PORT) & 0x01)) {
        asm volatile("pause");
    }
    return t > 0;
}

static void flush_buffer(void) {
    while (inb(KEYBOARD_STATUS_PORT) & 0x01) {
        inb(KEYBOARD_DATA_PORT);
    }
}

void keyboard_init(void) {
    flush_buffer();

    if (!wait_write()) return;
    outb(KEYBOARD_STATUS_PORT, 0xAD);
    flush_buffer();

    if (!wait_write()) return;
    outb(KEYBOARD_STATUS_PORT, 0x20);
    if (!wait_read()) return;
    uint8_t status = inb(KEYBOARD_DATA_PORT) | 0x01;

    if (!wait_write()) return;
    outb(KEYBOARD_STATUS_PORT, 0x60);
    if (!wait_write()) return;
    outb(KEYBOARD_DATA_PORT, status);

    if (!wait_write()) return;
    outb(KEYBOARD_STATUS_PORT, 0xAE);

    if (!wait_write()) return;
    outb(KEYBOARD_DATA_PORT, 0xF4);

    if (wait_read()) {
        inb(KEYBOARD_DATA_PORT);
    }

    flush_buffer();

    isr_register_handler(33, keyboard_callback);
}

void keyboard_reset_modifiers(void) {
    shift_pressed = 0;
    ctrl_pressed = 0;
    e0_prefix = 0;
}

void keyboard_flush_buffer(void) {
    asm volatile("cli");
    buffer_head = 0;
    buffer_tail = 0;
    while (inb(KEYBOARD_STATUS_PORT) & 0x01) {
        inb(KEYBOARD_DATA_PORT);
        outb(0x20, 0x20);
    }
    shift_pressed = 0;
    ctrl_pressed = 0;
    e0_prefix = 0;
    asm volatile("sti");
}

char keyboard_getchar(void) {
    int c;
    while ((c = keyboard_poll()) < 0) {
        asm volatile("hlt");
    }
    return (char)c;
}

int keyboard_readkey(void) {
    for (;;) {
        int c = serial_readchar();
        if (c > 0) return c;
        c = keyboard_poll();
        if (c >= 0) return c;
        vga_flush();
        asm volatile("hlt");
    }
}
