#ifndef NEXOS_RTC_H
#define NEXOS_RTC_H

#include <stdint.h>

typedef struct {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
} rtc_time_t;

void rtc_read(rtc_time_t *t);

#endif
