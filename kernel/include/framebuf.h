#ifndef NEXOS_FRAMEBUF_H
#define NEXOS_FRAMEBUF_H

#include <stdint.h>
#include <stddef.h>

int fb_init(uint64_t addr, uint32_t width, uint32_t height,
            uint32_t pitch, uint8_t bpp, uint8_t type);
int fb_available(void);
void fb_putchar(char c);
void fb_write(const char *data, size_t size);
void fb_writestring(const char *data);
void fb_setcolor(uint8_t color);
void fb_clear(void);
void fb_scroll(void);
void fb_putchar_at(size_t x, size_t y, char c, uint8_t fg, uint8_t bg);
void fb_writeint(int n);
void fb_move_cursor(size_t x, size_t y);
void fb_get_dimensions(size_t *w, size_t *h);
void fb_render_all(const uint16_t *shadow);

#endif
