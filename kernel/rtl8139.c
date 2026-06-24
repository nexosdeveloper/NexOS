#include "include/rtl8139.h"
#include "include/port.h"
#include "include/pci.h"

static uint16_t io_base = 0;
static uint8_t irq_num = 0;
static uint8_t mac_addr[6];
static pci_device_t rtl_dev;

static uint8_t rx_ring[RX_BUF_SIZE] __attribute__((aligned(4)));
static uint8_t tx_bufs[4][1536] __attribute__((aligned(4)));
static volatile int tx_cur = 0;
static volatile int tx_busy[4];

static int rtl_find_pci(void) {
    pci_device_t devices[64];
    int count = pci_scan_all(devices, 64);

    for (int i = 0; i < count; i++) {
        if (devices[i].vendor_id == RTL8139_VENDOR_ID &&
            devices[i].device_id == RTL8139_DEVICE_ID) {
            rtl_dev = devices[i];
            io_base = devices[i].bar0 & 0xFFFC;
            irq_num = devices[i].irq;
            return 0;
        }
    }
    return -1;
}

static void rtl_enable_bus_master(void) {
    uint32_t addr = (1 << 31) | ((rtl_dev.bus & 0xFF) << 16)
                  | ((rtl_dev.device & 0x1F) << 11)
                  | ((rtl_dev.func & 0x07) << 8)
                  | 0x04;
    outl(0xCF8, addr);
    uint32_t val = inl(0xCFC);
    val |= 0x05;
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

static void rtl_read_mac(void) {
    for (int i = 0; i < 6; i++)
        mac_addr[i] = inb(io_base + RTL8139_IDR0 + i);
}

static void rtl_reset(void) {
    outb(io_base + RTL8139_CR, RTL_CR_RST);
    for (volatile int i = 0; i < 200000; i++) {
        if (!(inb(io_base + RTL8139_CR) & RTL_CR_RST)) return;
    }
}

static void rtl_init_regs(void) {
    outl(io_base + RTL8139_RBSTART, (uint32_t)(uintptr_t)rx_ring);
    outw(io_base + RTL8139_IMR, 0);
    outl(io_base + RTL8139_TCR, 0x03000F00);
    outl(io_base + RTL8139_RCR, RTL_RCR_AB | RTL_RCR_AM | RTL_RCR_APM | RTL_RCR_AAP);
    inb(io_base + 0x4C);
    inb(io_base + 0x4C);
    outb(io_base + RTL8139_CR, RTL_CR_TE | RTL_CR_RE);
}

int rtl8139_init(void) {
    io_base = 0;

    if (rtl_find_pci() < 0) return -1;

    rtl_enable_bus_master();
    rtl_read_mac();
    rtl_reset();
    rtl_init_regs();

    for (int i = 0; i < 4; i++) tx_busy[i] = 0;

    return 0;
}

void rtl8139_get_mac(uint8_t *mac) {
    for (int i = 0; i < 6; i++) mac[i] = mac_addr[i];
}

int rtl8139_send(const void *data, int len) {
    if (!io_base || len < 14 || len > 1514) return -1;

    int desc = -1;
    for (int i = 0; i < 4; i++) {
        int idx = (tx_cur + i) % 4;
        if (!tx_busy[idx]) { desc = idx; break; }
    }
    if (desc < 0) return -1;

    tx_busy[desc] = 1;
    tx_cur = (desc + 1) % 4;

    for (int i = 0; i < len; i++)
        ((volatile uint8_t *)tx_bufs[desc])[i] = ((const uint8_t *)data)[i];

    outl(io_base + RTL8139_TSAD0 + desc * 4, (uint32_t)(uintptr_t)tx_bufs[desc]);
    outl(io_base + RTL8139_TSD0 + desc * 4, len);

    tx_busy[desc] = 0;
    return len;
}

int rtl8139_poll(void *buf, int max_len) {
    if (!io_base) return -1;

    static uint16_t last_cap = 0;
    uint16_t cbr = inw(io_base + RTL8139_CBR) % RX_BUF_SIZE;

    if (cbr == last_cap) return 0;

    uint16_t cap = last_cap;
    int total = 0;

    while (cap != cbr) {
        uint16_t *header = (uint16_t *)(rx_ring + cap);
        uint16_t rx_status = header[0];
        uint16_t rx_size   = header[1] & 0x1FFF;

        (void)rx_status;

        if (rx_size < 4) { cap = (cap + 4) & (RX_BUF_SIZE - 1); continue; }

        uint16_t pkt_len = rx_size - 4;
        if (pkt_len > (uint16_t)max_len) pkt_len = (uint16_t)max_len;

        uint8_t *pkt_data = rx_ring + cap + 4;
        for (int i = 0; i < pkt_len; i++)
            ((uint8_t *)buf)[i] = pkt_data[i];
        total = pkt_len;

        uint16_t next = (cap + rx_size + 4 + 3) & ~3;
        while (next >= RX_BUF_SIZE) next -= RX_BUF_SIZE;
        cap = next;

        if (total > 0) break;
    }

    last_cap = cap;
    uint16_t capr = (cap >= 16) ? (cap - 16) : 0;
    outw(io_base + RTL8139_CAPR, capr);

    return total;
}

int rtl8139_link_up(void) {
    (void)io_base;
    return 1;
}

int rtl8139_present(void) {
    return io_base != 0;
}
