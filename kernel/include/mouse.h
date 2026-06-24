#ifndef NEXOS_MOUSE_H
#define NEXOS_MOUSE_H

#include <stdint.h>

typedef struct {
    int x, y;
    int buttons;
} mouse_state_t;

void mouse_init(void);
void mouse_get_state(mouse_state_t *state);
int  mouse_present(void);
void mouse_draw_cursor(void);

#endif
