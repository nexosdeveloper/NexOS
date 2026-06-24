#include "include/vga.h"
#include "include/port.h"
#include "include/multiboot.h"
#include "include/framebuf.h"
#include "include/serial.h"

static const size_t VGA_TEXT_W = 80;
static const size_t VGA_TEXT_H = 25;
static uint16_t *const VGA_MEMORY = (uint16_t *)0xB8000;

#define MAX_SHADOW 16384
static uint16_t shadow[MAX_SHADOW];

static size_t row;
static size_t col;
static uint8_t color;

size_t vga_get_width(void) {
    size_t w, h;
    fb_get_dimensions(&w, &h);
    if (w > 0) return w;
    return VGA_TEXT_W;
}

size_t vga_get_height(void) {
    size_t w, h;
    fb_get_dimensions(&w, &h);
    if (h > 0) return h;
    return VGA_TEXT_H;
}

static size_t scr_w(void) {
    return vga_get_width();
}

static size_t scr_h(void) {
    return vga_get_height();
}

static void shad_set(size_t x, size_t y, uint16_t entry) {
    size_t w = scr_w();
    size_t idx = y * w + x;
    if (idx < MAX_SHADOW) shadow[idx] = entry;
}

static uint16_t shad_get(size_t x, size_t y) {
    size_t w = scr_w();
    size_t idx = y * w + x;
    if (idx < MAX_SHADOW) return shadow[idx];
    return 0;
}

void vga_init(void) {
    row = 0;
    col = 0;
    color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_clear();
    vga_flush();
}

static void parse_mb2_fb(struct multiboot2_info *mbi) {
    uint8_t *ptr = (uint8_t *)mbi + sizeof(struct multiboot2_info);
    uint8_t *end = (uint8_t *)mbi + mbi->total_size;

    while (ptr + 8 <= end) {
        struct multiboot2_tag *tag = (struct multiboot2_tag *)ptr;
        if (tag->type == MULTIBOOT2_TAG_END) break;
        if (tag->type == MULTIBOOT2_TAG_FRAMEBUFFER) {
            struct multiboot2_tag_framebuffer *fb = (struct multiboot2_tag_framebuffer *)ptr;
            if (fb->framebuffer_addr != 0) {
                fb_init(fb->framebuffer_addr,
                        fb->framebuffer_width,
                        fb->framebuffer_height,
                        fb->framebuffer_pitch,
                        fb->framebuffer_bpp,
                        fb->framebuffer_type);
                return;
            }
        }
        ptr += tag->size;
        ptr = (uint8_t *)(((uintptr_t)ptr + 7) & ~7);
    }
}

void vga_init_mbi(uint32_t magic, void *mbi_addr) {
    if (!mbi_addr) { serial_writestring("[MBI] null\n"); vga_init(); return; }

    if (magic == MULTIBOOT2_MAGIC) {
        parse_mb2_fb((struct multiboot2_info *)mbi_addr);
        if (fb_available()) { vga_clear(); vga_flush(); return; }
    } else if (magic == MULTIBOOT_MAGIC) {
        struct multiboot_info *mbi = (struct multiboot_info *)mbi_addr;
        if (mbi->flags & MULTIBOOT_FLAG_FB) {
            fb_init(mbi->framebuffer_addr,
                    mbi->framebuffer_width,
                    mbi->framebuffer_height,
                    mbi->framebuffer_pitch,
                    mbi->framebuffer_bpp,
                    mbi->framebuffer_type);
            if (fb_available()) { vga_clear(); vga_flush(); return; }
        }
    } else {
        serial_writestring("[MBI] unknown magic: ");
        const char *h = "0123456789ABCDEF";
        for (int i = 28; i >= 0; i -= 4)
            serial_putchar(h[(magic >> i) & 0xF]);
        serial_putchar('\n');
    }
    vga_init();
}

void vga_setcolor(uint8_t c) {
    color = c;
}

void vga_clear(void) {
    size_t w = scr_w();
    size_t h = scr_h();
    uint16_t empty = vga_entry(' ', color);
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++)
            shad_set(x, y, empty);
    row = 0;
    col = 0;
}

void vga_scroll(void) {
    size_t w = scr_w();
    size_t h = scr_h();
    for (size_t y = 0; y < h - 1; y++)
        for (size_t x = 0; x < w; x++)
            shad_set(x, y, shad_get(x, y + 1));
    uint16_t empty = vga_entry(' ', color);
    for (size_t x = 0; x < w; x++)
        shad_set(x, h - 1, empty);
}

void vga_putchar(char c) {
    size_t w = scr_w();
    size_t h = scr_h();

    if (c == '\n') {
        col = 0;
        row++;
        if (row >= h) { vga_scroll(); row = h - 1; }
        return;
    }
    if (c == '\r') { col = 0; return; }
    if (c == '\t') {
        col = (col + 8) & ~7;
        if (col >= w) { col = 0; row++; }
        if (row >= h) { vga_scroll(); row = h - 1; }
        return;
    }
    if (c == '\b') {
        if (col > 0) col--;
        shad_set(col, row, vga_entry(' ', color));
        return;
    }

    shad_set(col, row, vga_entry((unsigned char)c, color));
    col++;
    if (col >= w) {
        col = 0;
        row++;
        if (row >= h) { vga_scroll(); row = h - 1; }
    }
}

void vga_write(const char *data, size_t size) {
    for (size_t i = 0; i < size; i++)
        vga_putchar(data[i]);
}

static size_t string_len(const char *s) {
    size_t len = 0;
    while (s[len]) len++;
    return len;
}

void vga_writestring(const char *data) {
    vga_write(data, string_len(data));
}

void vga_putchar_at(size_t x, size_t y, char c, uint8_t fg, uint8_t bg) {
    size_t w = scr_w();
    size_t h = scr_h();
    if (x >= w || y >= h) return;
    shad_set(x, y, vga_entry((unsigned char)c, fg | (bg << 4)));
}

void vga_writeint(int n) {
    char tmp[16];
    int pos = 15;
    tmp[pos] = '\0';
    if (n == 0) { vga_putchar('0'); return; }
    while (n > 0 && pos > 0) {
        tmp[--pos] = '0' + (n % 10);
        n /= 10;
    }
    vga_writestring(tmp + pos);
}

void vga_move_cursor(size_t x, size_t y) {
    if (fb_available()) { fb_move_cursor(x, y); return; }
    uint16_t pos = y * VGA_TEXT_W + x;
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void vga_flush(void) {
    if (fb_available()) {
        fb_render_all(shadow);
    } else {
        for (size_t i = 0; i < VGA_TEXT_W * VGA_TEXT_H; i++)
            VGA_MEMORY[i] = shadow[i];
    }
}
