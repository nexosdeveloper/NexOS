#include "include/rtc.h"
#include "include/port.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

#define CMOS_SECOND  0x00
#define CMOS_MINUTE  0x02
#define CMOS_HOUR    0x04
#define CMOS_DAY     0x07
#define CMOS_MONTH   0x08
#define CMOS_YEAR    0x09
#define CMOS_STATUS_A 0x0A
#define CMOS_STATUS_B 0x0B

static inline int is_update_in_progress(void) {
    outb(CMOS_ADDR, CMOS_STATUS_A);
    return inb(CMOS_DATA) & 0x80;
}

static inline unsigned char cmos_read(unsigned char reg) {
    outb(CMOS_ADDR, reg);
    return inb(CMOS_DATA);
}

static int bcd_to_bin(int bcd) {
    return (bcd & 0x0F) + ((bcd >> 4) * 10);
}

void rtc_read(rtc_time_t *t) {
    if (!t) return;

    int second, minute, hour, day, month, year;
    int status_b;

    while (is_update_in_progress());

    second = cmos_read(CMOS_SECOND);
    minute = cmos_read(CMOS_MINUTE);
    hour   = cmos_read(CMOS_HOUR);
    day    = cmos_read(CMOS_DAY);
    month  = cmos_read(CMOS_MONTH);
    year   = cmos_read(CMOS_YEAR);
    status_b = cmos_read(CMOS_STATUS_B);

    while (is_update_in_progress());
    second = cmos_read(CMOS_SECOND);
    minute = cmos_read(CMOS_MINUTE);
    hour   = cmos_read(CMOS_HOUR);
    day    = cmos_read(CMOS_DAY);
    month  = cmos_read(CMOS_MONTH);
    year   = cmos_read(CMOS_YEAR);

    if (!(status_b & 0x04)) {
        second = bcd_to_bin(second);
        minute = bcd_to_bin(minute);
        hour   = bcd_to_bin(hour);
        day    = bcd_to_bin(day);
        month  = bcd_to_bin(month);
        year   = bcd_to_bin(year);
    }

    if (!(status_b & 0x02) && (hour & 0x80)) {
        hour = ((hour & 0x7F) + 12) % 24;
    }

    year += 2000;

    t->second = second;
    t->minute = minute;
    t->hour   = hour;
    t->day    = day;
    t->month  = month;
    t->year   = year;
}
