#include "include/framebuf.h"
#include "include/vga.h"
#include "include/multiboot.h"
#include "include/serial.h"
#include <stdint.h>
#include <stddef.h>

/* Font data from Terminus 8x16 */
static const unsigned char font8x16[256][16] = {
#include "font.inc"
};

/* VGA 16-color to 24-bit RGB lookup */
static const uint32_t vga_palette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA,
    0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF,
    0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

static uint8_t *fb_ptr;
static uint32_t fb_w, fb_h, fb_pitch;
static uint8_t  fb_bpp;
static int      fb_active;

static int fb_cursor_col;
static int fb_cursor_row;
static int fb_cols;
static int fb_rows;
static uint8_t fb_fg_color; /* VGA color index */
static uint8_t fb_bg_color;

#define CHAR_W 8
#define CHAR_H 16

static void putpixel(int x, int y, uint32_t rgb) {
    if (x < 0 || x >= (int)fb_w || y < 0 || y >= (int)fb_h) return;
    uint8_t *p = fb_ptr + y * fb_pitch + x * (fb_bpp / 8);
    if (fb_bpp == 32) {
        p[0] = rgb & 0xFF;            /* B */
        p[1] = (rgb >> 8) & 0xFF;     /* G */
        p[2] = (rgb >> 16) & 0xFF;    /* R */
        p[3] = 0;                     /* A (reserved) */
    } else if (fb_bpp == 24) {
        p[0] = rgb & 0xFF;            /* B */
        p[1] = (rgb >> 8) & 0xFF;     /* G */
        p[2] = (rgb >> 16) & 0xFF;    /* R */
    }
}

static void draw_char(int x, int y, unsigned char c, uint32_t fg_rgb, uint32_t bg_rgb) {
    for (int row = 0; row < CHAR_H; row++) {
        unsigned char bits = font8x16[c][row];
        for (int col = 0; col < CHAR_W; col++) {
            uint32_t color = (bits & (1 << (7 - col))) ? fg_rgb : bg_rgb;
            putpixel(x + col, y + row, color);
        }
    }
}

int fb_init(uint64_t addr, uint32_t width, uint32_t height,
            uint32_t pitch, uint8_t bpp, uint8_t type) {
    if (addr == 0 || type == MULTIBOOT_FB_TYPE_TEXT) {
        fb_active = 0;
        return 0;
    }
    fb_ptr   = (uint8_t *)(uintptr_t)addr;
    fb_w     = width;
    fb_h     = height;
    fb_pitch = pitch;
    fb_bpp   = bpp;
    fb_active = 1;

    fb_cols = fb_w / CHAR_W;
    fb_rows = fb_h / CHAR_H;

    fb_cursor_col = 0;
    fb_cursor_row = 0;
    fb_fg_color = VGA_COLOR_LIGHT_GREY;
    fb_bg_color = VGA_COLOR_BLACK;

    fb_clear();
    return 1;
}

int fb_available(void) {
    return fb_active;
}

void fb_setcolor(uint8_t color) {
    fb_fg_color = color & 0x0F;
    fb_bg_color = (color >> 4) & 0x0F;
}

void fb_clear(void) {
    uint32_t bg = vga_palette[fb_bg_color];
    for (int y = 0; y < (int)fb_h; y++) {
        for (int x = 0; x < (int)fb_w; x++) {
            putpixel(x, y, bg);
        }
    }
    fb_cursor_col = 0;
    fb_cursor_row = 0;
}

void fb_scroll(void) {
    int total_h = (fb_rows - 1) * CHAR_H;
    for (int y = 0; y < total_h; y++) {
        uint8_t *src = fb_ptr + (y + CHAR_H) * fb_pitch;
        uint8_t *dst = fb_ptr + y * fb_pitch;
        for (int x = 0; x < (int)fb_pitch; x++) {
            dst[x] = src[x];
        }
    }
    uint32_t bg = vga_palette[fb_bg_color];
    for (int y = total_h; y < total_h + CHAR_H; y++) {
        for (int x = 0; x < (int)fb_w; x++) {
            putpixel(x, y, bg);
        }
    }
}

static void fb_newline(void) {
    fb_cursor_col = 0;
    fb_cursor_row++;
    if (fb_cursor_row >= fb_rows) {
        fb_scroll();
        fb_cursor_row = fb_rows - 1;
    }
}

void fb_putchar(char c) {
    if (c == '\n') {
        fb_newline();
        return;
    }
    if (c == '\r') {
        fb_cursor_col = 0;
        return;
    }
    if (c == '\t') {
        fb_cursor_col = (fb_cursor_col + 8) & ~7;
        if (fb_cursor_col >= fb_cols) {
            fb_cursor_col = 0;
            fb_cursor_row++;
            if (fb_cursor_row >= fb_rows) { fb_scroll(); fb_cursor_row = fb_rows - 1; }
        }
        return;
    }
    if (c == '\b') {
        if (fb_cursor_col > 0) fb_cursor_col--;
        int x = fb_cursor_col * CHAR_W;
        int y = fb_cursor_row * CHAR_H;
        uint32_t bg = vga_palette[fb_bg_color];
        for (int row = 0; row < CHAR_H; row++)
            for (int col = 0; col < CHAR_W; col++)
                putpixel(x + col, y + row, bg);
        return;
    }

    int x = fb_cursor_col * CHAR_W;
    int y = fb_cursor_row * CHAR_H;
    uint32_t fg_rgb = vga_palette[fb_fg_color];
    uint32_t bg_rgb = vga_palette[fb_bg_color];
    draw_char(x, y, (unsigned char)c, fg_rgb, bg_rgb);

    fb_cursor_col++;
    if (fb_cursor_col >= fb_cols) {
        fb_newline();
    }
}

void fb_write(const char *data, size_t size) {
    for (size_t i = 0; i < size; i++) fb_putchar(data[i]);
}

void fb_writestring(const char *data) {
    while (*data) fb_putchar(*data++);
}

void fb_putchar_at(size_t x, size_t y, char c, uint8_t fg, uint8_t bg) {
    if (x >= (size_t)fb_cols || y >= (size_t)fb_rows) return;
    uint32_t fg_rgb = vga_palette[fg & 0x0F];
    uint32_t bg_rgb = vga_palette[bg & 0x0F];
    draw_char(x * CHAR_W, y * CHAR_H, (unsigned char)c, fg_rgb, bg_rgb);
}

void fb_writeint(int n) {
    char tmp[16];
    int pos = 15;
    tmp[pos] = '\0';
    if (n == 0) { fb_putchar('0'); return; }
    while (n > 0 && pos > 0) {
        tmp[--pos] = '0' + (n % 10);
        n /= 10;
    }
    fb_writestring(tmp + pos);
}

void fb_move_cursor(size_t x, size_t y) {
    fb_cursor_col = (int)x;
    fb_cursor_row = (int)y;
}

void fb_get_dimensions(size_t *w, size_t *h) {
    *w = (size_t)fb_cols;
    *h = (size_t)fb_rows;
}

void fb_render_all(const uint16_t *shadow) {
    for (int y = 0; y < fb_rows; y++) {
        for (int x = 0; x < fb_cols; x++) {
            uint16_t entry = shadow[y * fb_cols + x];
            unsigned char c = entry & 0xFF;
            uint8_t color = (entry >> 8) & 0xFF;
            uint8_t fg = color & 0x0F;
            uint8_t bg = (color >> 4) & 0x0F;
            draw_char(x * CHAR_W, y * CHAR_H, c, vga_palette[fg], vga_palette[bg]);
        }
    }
}
