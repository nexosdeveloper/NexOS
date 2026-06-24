#ifndef NEXOS_FAT32_H
#define NEXOS_FAT32_H

#include <stdint.h>

#define FAT32_MAX_FILES 128
#define FAT32_NAME_LEN  13

#define ATTR_DIRECTORY 0x10
#define ATTR_LFN       0x0F

typedef struct {
    uint8_t  name[11];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t cluster_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t cluster_lo;
    uint32_t size;
} __attribute__((packed)) fat32_dir_t;

typedef struct {
    char name[FAT32_NAME_LEN];
    uint8_t attr;
    uint32_t cluster;
    uint32_t size;
} fat32_file_t;

typedef struct {
    int mounted;
    uint32_t fat_start;
    uint32_t data_start;
    uint32_t root_cluster;
    uint32_t sectors_per_cluster;
    uint32_t bytes_per_sector;
    uint32_t fat_size;
    uint32_t total_sectors;
    fat32_file_t files[FAT32_MAX_FILES];
    int file_count;
} fat32_t;

int fat32_mount(fat32_t *fs, uint32_t partition_lba);
int fat32_read_dir(fat32_t *fs, fat32_file_t *files, int *count);
int fat32_read_file(fat32_t *fs, fat32_file_t *file, void *buf, uint32_t max_size);

#endif
