#ifndef NEXOS_MULTIBOOT_H
#define NEXOS_MULTIBOOT_H

#include <stdint.h>

#define MULTIBOOT_FLAG_MEM      (1 << 0)
#define MULTIBOOT_FLAG_BOOT_DEV (1 << 1)
#define MULTIBOOT_FLAG_CMDLINE  (1 << 2)
#define MULTIBOOT_FLAG_MODS     (1 << 3)
#define MULTIBOOT_FLAG_AOUT     (1 << 4)
#define MULTIBOOT_FLAG_ELF      (1 << 5)
#define MULTIBOOT_FLAG_MMAP     (1 << 6)
#define MULTIBOOT_FLAG_DRIVES   (1 << 7)
#define MULTIBOOT_FLAG_CONFIG   (1 << 8)
#define MULTIBOOT_FLAG_LOADER   (1 << 9)
#define MULTIBOOT_FLAG_APM      (1 << 10)
#define MULTIBOOT_FLAG_VBE      (1 << 11)
#define MULTIBOOT_FLAG_FB       (1 << 12)

struct multiboot_info {
    uint32_t flags;
    uint32_t mem_lower;
    uint32_t mem_upper;
    uint32_t boot_device;
    uint32_t cmdline;
    uint32_t mods_count;
    uint32_t mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length;
    uint32_t mmap_addr;
    uint32_t drives_length;
    uint32_t drives_addr;
    uint32_t config_table;
    uint32_t boot_loader_name;
    uint32_t apm_table;
    uint32_t vbe_control_info;
    uint32_t vbe_mode_info;
    uint16_t vbe_mode;
    uint16_t vbe_interface_seg;
    uint16_t vbe_interface_off;
    uint16_t vbe_interface_len;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;
    uint8_t  framebuffer_palette[6];
} __attribute__((packed));

#define MULTIBOOT_FB_TYPE_INDEXED 0
#define MULTIBOOT_FB_TYPE_RGB     1
#define MULTIBOOT_FB_TYPE_TEXT    2

/* === Multiboot2 === */

#define MULTIBOOT2_MAGIC     0x36D76289
#define MULTIBOOT_MAGIC      0x2BADB002

struct multiboot2_info {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));

struct multiboot2_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

/* Tag type constants */
#define MULTIBOOT2_TAG_END           0
#define MULTIBOOT2_TAG_CMDLINE       1
#define MULTIBOOT2_TAG_BOOT_LOADER   2
#define MULTIBOOT2_TAG_MODULE        3
#define MULTIBOOT2_TAG_BASIC_MEM     4
#define MULTIBOOT2_TAG_BOOTDEV       5
#define MULTIBOOT2_TAG_MMAP          6
#define MULTIBOOT2_TAG_VBE           7
#define MULTIBOOT2_TAG_FRAMEBUFFER   8
#define MULTIBOOT2_TAG_ELF_SECTIONS  9
#define MULTIBOOT2_TAG_APM           10
#define MULTIBOOT2_TAG_EFI32         11
#define MULTIBOOT2_TAG_EFI64         12
#define MULTIBOOT2_TAG_SMBIOS        13
#define MULTIBOOT2_TAG_ACPI_OLD      14
#define MULTIBOOT2_TAG_ACPI_NEW      15
#define MULTIBOOT2_TAG_NETWORK       16
#define MULTIBOOT2_TAG_EFI_MMAP      17
#define MULTIBOOT2_TAG_EFI_BS        18
#define MULTIBOOT2_TAG_EFI32_IH      19
#define MULTIBOOT2_TAG_EFI64_IH      20
#define MULTIBOOT2_TAG_LOAD_BASE     21

struct multiboot2_tag_framebuffer {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;
    uint16_t reserved;
} __attribute__((packed));

struct multiboot2_tag_mmap {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
    /* entries follow */
} __attribute__((packed));

struct multiboot2_mmap_entry {
    uint64_t addr;
    uint64_t len;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));

/* Memory map entry types */
#define MULTIBOOT2_MMAP_AVAILABLE     1
#define MULTIBOOT2_MMAP_RESERVED      2
#define MULTIBOOT2_MMAP_ACPI_RECLAIM  3
#define MULTIBOOT2_MMAP_ACPI_NVS      4
#define MULTIBOOT2_MMAP_BADRAM        5

#endif
