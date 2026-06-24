#ifndef NEXOS_PCI_H
#define NEXOS_PCI_H

#include <stdint.h>

typedef struct {
    uint16_t bus;
    uint8_t  device;
    uint8_t  func;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  class_code;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint32_t bar0;
    uint8_t  irq;
} pci_device_t;

int pci_scan_all(pci_device_t *devices, int max_count);
void pci_write_config(uint16_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val);
const char *pci_class_name(uint8_t class_code, uint8_t subclass);
const char *pci_vendor_name(uint16_t vendor_id);
int pci_is_wifi(uint8_t class_code, uint8_t subclass);

#endif
