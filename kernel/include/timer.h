#ifndef NEXOS_TIMER_H
#define NEXOS_TIMER_H

#include <stdint.h>

void timer_init(uint32_t frequency);
void timer_sleep(uint32_t ticks);

#endif
