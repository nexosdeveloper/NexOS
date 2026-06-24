#ifndef NEXOS_KEYBOARD_H
#define NEXOS_KEYBOARD_H

#include <stdint.h>

#define KEY_UP    0xE0
#define KEY_DOWN  0xE1
#define KEY_LEFT  0xE2
#define KEY_RIGHT 0xE3
#define KEY_HOME  0xE4
#define KEY_END   0xE5
#define KEY_ESC   0x1B
#define KEY_F1    0xF1
#define KEY_F2    0xF2
#define KEY_F3    0xF3
#define KEY_F4    0xF4
#define KEY_F5    0xF5
#define KEY_F6    0xF6
#define KEY_F7    0xF7
#define KEY_F8    0xF8
#define KEY_F9    0xF9
#define KEY_F10   0xFA

void keyboard_init(void);
char keyboard_getchar(void);
int keyboard_poll(void);
int keyboard_readkey(void);
void keyboard_reset_modifiers(void);
void keyboard_flush_buffer(void);

#endif
