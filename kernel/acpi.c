#include "include/acpi.h"
#include "include/port.h"

void acpi_reboot(void) {
    uint8_t good = 0x02;
    while (good & 0x02) good = inb(0x64);
    outb(0x64, 0xFE);

    outb(0xB004, 0x02);
    outw(0x604, 0x2000);

    asm volatile("hlt");
}
