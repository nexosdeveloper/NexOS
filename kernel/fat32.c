#include "include/fat32.h"
#include "include/ata.h"
#include "include/vga.h"
#include "include/serial.h"

static uint32_t fat_read_next(fat32_t *fs, uint32_t cluster) {
    uint32_t fat_offset = cluster * 4;
    uint32_t fat_sector = fs->fat_start + (fat_offset / fs->bytes_per_sector);
    uint32_t ent_offset = fat_offset % fs->bytes_per_sector;

    uint8_t sector[512];
    if (ata_read_sectors(fat_sector, 1, sector) < 0) return 0x0FFFFFFF;

    uint32_t val = *(uint32_t *)(sector + ent_offset) & 0x0FFFFFFF;
    return val;
}

static void fat_read_cluster(fat32_t *fs, uint32_t cluster, uint8_t *buf) {
    uint32_t lba = fs->data_start + (cluster - 2) * fs->sectors_per_cluster;
    ata_read_sectors(lba, fs->sectors_per_cluster, buf);
}

static void parse_8_3_name(const uint8_t *raw, char *out) {
    int pos = 0;
    for (int i = 0; i < 8 && raw[i] && raw[i] != ' '; i++) {
        out[pos++] = raw[i];
    }
    if (raw[8] && raw[8] != ' ') {
        out[pos++] = '.';
        for (int i = 8; i < 11 && raw[i] && raw[i] != ' '; i++) {
            out[pos++] = raw[i];
        }
    }
    out[pos] = '\0';
    for (int i = 0; out[i]; i++) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] += 0x20;
    }
}

int fat32_mount(fat32_t *fs, uint32_t lba) {
    uint8_t sector[512];
    if (ata_read_sectors(lba, 1, sector) < 0) return -1;

    if (sector[510] != 0x55 || sector[511] != 0xAA) return -1;

    uint16_t bytes_per_sec = *(uint16_t *)(sector + 11);
    if (bytes_per_sec != 512) return -1;

    uint8_t sec_per_clust = sector[13];
    if (sec_per_clust == 0) sec_per_clust = 1;

    uint16_t reserved = *(uint16_t *)(sector + 14);
    uint8_t  fat_count = sector[16];
    uint32_t total = *(uint32_t *)(sector + 32);
    uint32_t fat_size = *(uint32_t *)(sector + 36);
    uint32_t root_clust = *(uint32_t *)(sector + 44);
    uint16_t fs_ver = sector[42]; (void)fs_ver;

    if (total == 0) total = *(uint32_t *)(sector + 32);
    if (fat_size == 0) return -1;

    uint32_t fat_start = lba + reserved;
    uint32_t data_start = fat_start + fat_count * fat_size;

    fs->mounted = 1;
    fs->fat_start = fat_start;
    fs->data_start = data_start;
    fs->root_cluster = root_clust;
    fs->sectors_per_cluster = sec_per_clust;
    fs->bytes_per_sector = bytes_per_sec;
    fs->fat_size = fat_size;
    fs->total_sectors = total;
    fs->file_count = 0;

    serial_writestring("[OK] FAT32 mounted\n");
    return 0;
}

int fat32_read_dir(fat32_t *fs, fat32_file_t *files, int *count) {
    uint32_t cluster = fs->root_cluster;
    uint32_t buf_size = fs->sectors_per_cluster * 512;
    uint8_t buf[512];
    int idx = 0;

    while (cluster < 0x0FFFFFF8 && idx < FAT32_MAX_FILES) {
        fat_read_cluster(fs, cluster, buf);

        for (uint32_t i = 0; i < buf_size / sizeof(fat32_dir_t); i++) {
            if (idx >= FAT32_MAX_FILES) break;

            fat32_dir_t *entry = (fat32_dir_t *)(buf + i * 32);

            if (entry->name[0] == 0x00) {
                cluster = 0x0FFFFFFF;
                break;
            }
            if (entry->name[0] == 0xE5) continue;
            if (entry->attr == ATTR_LFN) continue;
            if (entry->attr & 0x08) continue;

            parse_8_3_name(entry->name, files[idx].name);

            if (files[idx].name[0] == '\0') continue;

            files[idx].attr = entry->attr;
            files[idx].cluster = ((uint32_t)entry->cluster_hi << 16) | entry->cluster_lo;
            files[idx].size = entry->size;

            idx++;
        }

        cluster = fat_read_next(fs, cluster);
        if (cluster >= 0x0FFFFFF8) break;
    }

    *count = idx;
    fs->file_count = idx;
    for (int i = 0; i < idx; i++) fs->files[i] = files[i];

    return 0;
}

int fat32_read_file(fat32_t *fs, fat32_file_t *file, void *buf, uint32_t max_size) {
    uint32_t cluster = file->cluster;
    uint32_t remaining = file->size;
    if (remaining > max_size) remaining = max_size;

    uint8_t *ptr = (uint8_t *)buf;
    while (cluster < 0x0FFFFFF8 && remaining > 0) {
        uint8_t temp[512];
        uint32_t lba = fs->data_start + (cluster - 2) * fs->sectors_per_cluster;

        for (uint32_t s = 0; s < fs->sectors_per_cluster && remaining > 0; s++) {
            if (ata_read_sectors(lba + s, 1, temp) < 0) return -1;

            uint32_t chunk = 512;
            if (chunk > remaining) chunk = remaining;
            for (uint32_t i = 0; i < chunk; i++) ptr[i] = temp[i];
            ptr += chunk;
            remaining -= chunk;
        }

        cluster = fat_read_next(fs, cluster);
    }

    return file->size - remaining;
}
