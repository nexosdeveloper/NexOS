#include "include/disk.h"
#include "include/ata.h"
#include "include/fat32.h"
#include "include/vga.h"
#include "include/serial.h"
#include "include/port.h"

static fat32_t fs;
static fat32_file_t files[FAT32_MAX_FILES];
static int mounted = 0;
static int files_valid = 0;

static void disk_write(const char *s) {
    vga_writestring(s);
    serial_writestring(s);
}

static void disk_writechar(char c) {
    vga_putchar(c);
    serial_putchar(c);
}

static void disk_writeint(int n) {
    vga_writeint(n);
    char tmp[16];
    int pos = 15;
    tmp[pos] = '\0';
    if (n == 0) {
        serial_putchar('0');
        return;
    }
    while (n > 0 && pos > 0) {
        tmp[--pos] = '0' + (n % 10);
        n /= 10;
    }
    serial_writestring(tmp + pos);
}

int disk_mount(void) {
    if (mounted) return 0;

    disk_write("Initializing ATA...\n");

    if (ata_init() < 0) {
        disk_write("  No ATA drive found\n");
        return -1;
    }

    disk_write("  Drive detected. Scanning for FAT32...\n");

    /* small delay after init before first read */
    for (volatile int i = 0; i < 100; i++) outb(0x80, 0);

    /* probe: read sector 0 once, determine format */
    uint8_t sector[512];
    if (ata_read_sectors(0, 1, sector) < 0) {
        /* retry once */
        for (volatile int i = 0; i < 100; i++) outb(0x80, 0);
        if (ata_read_sectors(0, 1, sector) < 0) {
            disk_write("  Failed to read disk\n");
            return -1;
        }
    }

    int found = 0;
    if (sector[510] == 0x55 && sector[511] == 0xAA) {
        uint16_t bytes_per_sec = *(uint16_t *)(sector + 11);
        uint16_t reserved = *(uint16_t *)(sector + 14);
        if (bytes_per_sec == 512 && reserved > 0) {
            /* looks like FAT32 BPB */
            if (fat32_mount(&fs, 0) == 0) {
                mounted = 1;
                disk_write("Disk mounted successfully\n");
                return 0;
            }
        }

        /* MBR partition scan */
        int is_gpt = 0;
        for (int i = 0; i < 4; i++) {
            uint8_t *part = sector + 446 + i * 16;
            uint8_t type = part[4];
            if (type == 0xEE) {
                is_gpt = 1;
                break;
            }
            if (type == 0x0B || type == 0x0C) {
                uint32_t start = *(uint32_t *)(part + 8);
                disk_write("  Partition found at sector ");
                disk_writeint(start);
                disk_write("\n");
                if (fat32_mount(&fs, start) == 0) {
                    mounted = 1;
                    disk_write("Disk mounted successfully\n");
                    return 0;
                }
            }
        }

        /* GPT partition table */
        if (is_gpt) {
            uint8_t gpt_hdr[512];
            if (ata_read_sectors(1, 1, gpt_hdr) == 0) {
                if (gpt_hdr[0] == 0x45 && gpt_hdr[1] == 0x46 &&
                    gpt_hdr[2] == 0x49 && gpt_hdr[3] == 0x20) {
                    /* "EFI PART" signature */
                    /* GPT header offsets:
                     * 0x48: Partition entry start LBA (8 bytes, but we read 4 for low values)
                     * 0x50: Number of entries (4 bytes)
                     * 0x54: Entry size (4 bytes)
                     */
                    uint32_t part_start_lba = *(uint32_t *)(gpt_hdr + 0x48);
                    if (part_start_lba < 2) part_start_lba = 2;
                    uint32_t num_entries = *(uint32_t *)(gpt_hdr + 0x50);
                    uint32_t entry_size  = *(uint32_t *)(gpt_hdr + 0x54);
                    if (entry_size == 0) entry_size = 128;
                    if (num_entries > 128) num_entries = 128;

                    for (uint32_t i = 0; i < num_entries; i++) {
                        uint32_t entry_lba = part_start_lba + (i * entry_size) / 512;
                        uint32_t entry_off = (i * entry_size) % 512;
                        uint8_t gpt_entry[512];
                        if (ata_read_sectors(entry_lba, 1, gpt_entry) < 0) break;

                        uint8_t *pe = gpt_entry + entry_off;
                        uint64_t start_lba = *(uint64_t *)(pe + 0x20);
                        uint64_t end_lba   = *(uint64_t *)(pe + 0x28);
                        uint8_t *type_guid = pe;

                        if (start_lba == 0 && end_lba == 0) continue;

                        /* skip ESP (C12A7328-F81F-11D2-BA4B-00A0C93EC93B) — try other partitions first */
                        int is_esp = 1;
                        static const uint8_t esp_guid[16] = {
                            0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
                            0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
                        };
                        for (int j = 0; j < 16; j++) {
                            if (type_guid[j] != esp_guid[j]) { is_esp = 0; break; }
                        }

                        if (is_esp) continue;

                        disk_write("  GPT partition at sector ");
                        disk_writeint((uint32_t)start_lba);
                        disk_write("\n");

                        if (fat32_mount(&fs, (uint32_t)start_lba) == 0) {
                            mounted = 1;
                            disk_write("Disk mounted successfully\n");
                            return 0;
                        }
                    }
                }
            }
        }
    }

    if (!found) {
        disk_write("  No FAT32 partition found\n");
    }
    return -1;
}

int disk_is_mounted(void) { return mounted; }

int disk_ls(void) {
    if (!mounted) return -1;

    int count = 0;
    if (fat32_read_dir(&fs, files, &count) < 0) return -1;
    files_valid = 1;

    disk_write("Volume:\n");
    for (int i = 0; i < count; i++) {
        char size_str[16];
        uint32_t sz = files[i].size;
        int pos = 15;
        size_str[pos] = '\0';
        do {
            size_str[--pos] = '0' + (sz % 10);
            sz /= 10;
        } while (sz > 0);

        disk_writechar(' ');
        if (files[i].attr & ATTR_DIRECTORY) disk_writechar('d'); else disk_writechar('-');
        disk_write("  ");
        disk_write(files[i].name);
        disk_write("  ");
        disk_write(size_str + pos);
        disk_write(" B\n");
    }

    return count;
}

static fat32_file_t *find_file(const char *name) {
    int count = 0;
    if (!files_valid) {
        if (fat32_read_dir(&fs, files, &count) < 0) return 0;
        files_valid = 1;
    }

    for (int i = 0; i < fs.file_count; i++) {
        const char *a = files[i].name;
        const char *b = name;
        while (*a && *b && *a == *b) { a++; b++; }
        if (*a == '\0' && *b == '\0') return &files[i];
    }
    return 0;
}

int disk_cat(const char *name) {
    if (!mounted) return -1;

    fat32_file_t *f = find_file(name);
    if (!f) return -1;

    uint32_t size = f->size;
    if (size > 4096) size = 4096;

    char buf[4096];
    int read = fat32_read_file(&fs, f, buf, sizeof(buf));
    if (read < 0) return -1;

    for (int i = 0; i < read; i++) {
        disk_writechar(buf[i]);
    }
    disk_writechar('\n');

    return read;
}

int disk_info(void) {
    if (!mounted) return -1;

    disk_write("FAT32 Info:\n");
    disk_write("  FAT start sector: "); disk_writeint(fs.fat_start); disk_writechar('\n');
    disk_write("  Data start sector: "); disk_writeint(fs.data_start); disk_writechar('\n');
    disk_write("  Root cluster: "); disk_writeint(fs.root_cluster); disk_writechar('\n');
    disk_write("  Sectors/cluster: "); disk_writeint(fs.sectors_per_cluster); disk_writechar('\n');
    disk_write("  FAT size: "); disk_writeint(fs.fat_size); disk_writechar('\n');
    disk_write("  Total sectors: "); disk_writeint(fs.total_sectors); disk_writechar('\n');

    uint32_t mb = (fs.total_sectors * fs.bytes_per_sector) / (1024 * 1024);
    disk_write("  Volume size: "); disk_writeint(mb); disk_write(" MB\n");

    return 0;
}
