#include "include/pci.h"
#include "include/port.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static uint32_t pci_read_config(uint16_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    uint32_t addr = (uint32_t)1 << 31
        | ((uint32_t)bus & 0xFF) << 16
        | ((uint32_t)dev & 0x1F) << 11
        | ((uint32_t)func & 0x07) << 8
        | (offset & 0xFC);

    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

void pci_write_config(uint16_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = (uint32_t)1 << 31
        | ((uint32_t)bus & 0xFF) << 16
        | ((uint32_t)dev & 0x1F) << 11
        | ((uint32_t)func & 0x07) << 8
        | (offset & 0xFC);

    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, val);
}

int pci_scan_all(pci_device_t *devices, int max_count) {
    int count = 0;

    for (uint16_t bus = 0; bus < 256 && count < max_count; bus++) {
        for (uint8_t dev = 0; dev < 32 && count < max_count; dev++) {
            for (uint8_t func = 0; func < 8 && count < max_count; func++) {
                uint32_t vendor_device = pci_read_config(bus, dev, func, 0);
                uint16_t vendor = vendor_device & 0xFFFF;
                uint16_t device_id = (vendor_device >> 16) & 0xFFFF;

                if (vendor == 0xFFFF) {
                    if (func == 0) break;
                    continue;
                }

                uint32_t class_rev = pci_read_config(bus, dev, func, 0x08);
                uint32_t bar0     = pci_read_config(bus, dev, func, 0x10);
                uint32_t int_line = pci_read_config(bus, dev, func, 0x3C);

                devices[count].bus = bus;
                devices[count].device = dev;
                devices[count].func = func;
                devices[count].vendor_id = vendor;
                devices[count].device_id = device_id;
                devices[count].class_code = (class_rev >> 24) & 0xFF;
                devices[count].subclass = (class_rev >> 16) & 0xFF;
                devices[count].prog_if = (class_rev >> 8) & 0xFF;
                devices[count].bar0 = bar0;
                devices[count].irq  = int_line & 0xFF;
                count++;

                if (func == 0 && (vendor_device & 0x800000)) {
                    break;
                }
            }
        }
    }

    return count;
}

const char *pci_class_name(uint8_t class_code, uint8_t subclass) {
    (void)subclass;
    switch (class_code) {
        case 0x00: return "Unclassified";
        case 0x01: return "Mass Storage";
        case 0x02: return "Network";
        case 0x03: return "Display";
        case 0x04: return "Multimedia";
        case 0x06: return "Bridge";
        case 0x07: return "Comm";
        case 0x08: return "System";
        case 0x09: return "Input";
        case 0x0C: return "Serial Bus";
        case 0x0E: return "RTC";
        case 0x10: return "Encryption";
        case 0x11: return "Signal Proc";
        default:   return "Other";
    }
}

const char *pci_vendor_name(uint16_t vendor_id) {
    switch (vendor_id) {
        case 0x8086: return "Intel";
        case 0x10EC: return "Realtek";
        case 0x1022: return "AMD";
        case 0x168C: return "Atheros";
        case 0x14E4: return "Broadcom";
        case 0x1814: return "Ralink";
        case 0x10B7: return "3Com";
        case 0x8087: return "Intel (2)";
        case 0x1A56: return "Bigfoot";
        case 0x105B: return "Foxconn";
        default:     return "Unknown";
    }
}

int pci_is_wifi(uint8_t class_code, uint8_t subclass) {
    return (class_code == 0x02) && (subclass == 0x80);
}
