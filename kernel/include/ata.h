#ifndef NEXOS_ATA_H
#define NEXOS_ATA_H

#include <stdint.h>

#define ATA_SECTOR_SIZE 512

extern uint32_t ata_total_sectors;

int ata_init(void);
int ata_read_sectors(uint32_t lba, uint8_t count, void *buf);

#endif
