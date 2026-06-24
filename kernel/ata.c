#include "include/ata.h"
#include "include/port.h"

#define ATA_DATA     0x1F0
#define ATA_ERROR    0x1F1
#define ATA_SEC_CNT  0x1F2
#define ATA_LBA_LO   0x1F3
#define ATA_LBA_MID  0x1F4
#define ATA_LBA_HI   0x1F5
#define ATA_DRIVE    0x1F6
#define ATA_STATUS   0x1F7
#define ATA_COMMAND  0x1F7
#define ATA_CONTROL  0x3F6

#define ATA_BSY  0x80
#define ATA_DRQ  0x08
#define ATA_ERR  0x01

static void ata_delay(void) {
    for (volatile int i = 0; i < 20; i++) outb(0x80, 0);
}

static int wait_bsy(void) {
    for (int i = 0; i < 100000; i++) {
        uint8_t st = inb(ATA_STATUS);
        if (st == 0xFF) return -1;
        if (!(st & ATA_BSY)) return 0;
        for (volatile int _w = 0; _w < 50; _w++);
    }
    return -1;
}

uint32_t ata_total_sectors;

int ata_init(void) {
    uint8_t st = inb(ATA_STATUS);
    if (st == 0xFF) return -1;

    outb(ATA_CONTROL, 0x04);
    ata_delay();
    outb(ATA_CONTROL, 0x00);
    ata_delay();

    outb(ATA_DRIVE, 0xE0);
    if (wait_bsy() < 0) return -1;

    outb(ATA_SEC_CNT, 0);
    outb(ATA_LBA_LO, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HI, 0);

    uint8_t mid = inb(ATA_LBA_MID);
    uint8_t hi  = inb(ATA_LBA_HI);

    if (mid == 0x14 && hi == 0xEB) return 0;
    if (mid == 0x00 && hi == 0x00) return 0;
    return -1;
}

int ata_read_sectors(uint32_t lba, uint8_t count, void *buf) {
    uint16_t *ptr = (uint16_t *)buf;

    uint8_t st = inb(ATA_STATUS);
    if (st == 0xFF) return -1;

    if (wait_bsy() < 0) return -1;

    outb(ATA_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));
    ata_delay();

    outb(ATA_SEC_CNT, count);
    outb(ATA_LBA_LO,  (uint8_t)(lba));
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HI,  (uint8_t)(lba >> 16));
    ata_delay();

    outb(ATA_COMMAND, 0x20);
    ata_delay();

    for (int s = 0; s < count; s++) {
        int got_drq = 0;
        for (int i = 0; i < 10000; i++) {
            st = inb(ATA_STATUS);
            if (st == 0xFF) return -1;
            if (st & ATA_ERR) return -1;
            if (st & ATA_DRQ) { got_drq = 1; break; }
            for (volatile int _w = 0; _w < 200; _w++);
        }
        if (!got_drq) return -1;
        for (int i = 0; i < 256; i++) {
            ptr[s * 256 + i] = inw(ATA_DATA);
        }
    }
    if (wait_bsy() < 0) return -1;

    return 0;
}


