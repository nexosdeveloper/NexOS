#ifndef NEXOS_RTL8139_H
#define NEXOS_RTL8139_H

#include <stdint.h>

/* RTL8139 PCI IDs */
#define RTL8139_VENDOR_ID 0x10EC
#define RTL8139_DEVICE_ID 0x8139

/* I/O registers */
#define RTL8139_IDR0      0x00
#define RTL8139_TSD0      0x10
#define RTL8139_TSAD0     0x20
#define RTL8139_RBSTART   0x30
#define RTL8139_CR        0x37
#define RTL8139_CAPR      0x38
#define RTL8139_CBR       0x3A
#define RTL8139_IMR       0x3C
#define RTL8139_ISR       0x3E
#define RTL8139_TCR       0x40
#define RTL8139_RCR       0x44
#define RTL8139_CONFIG1   0x52
#define RTL8139_MSR       0x58

/* CR bits */
#define RTL_CR_RST  0x10
#define RTL_CR_RE   0x08
#define RTL_CR_TE   0x04

/* ISR/IMR bits */
#define RTL_ISR_ROK 0x01
#define RTL_ISR_TOK 0x04
#define RTL_ISR_ERR 0x20
#define RTL_ISR_FIF 0x40
#define RTL_ISR_LEN 0x80

/* TCR bits */
#define RTL_TCR_MX_DMA_SHIFT  8
#define RTL_TCR_IFG_SHIFT     24

/* RCR bits */
#define RTL_RCR_AAP   0x01
#define RTL_RCR_APM   0x02
#define RTL_RCR_AM    0x04
#define RTL_RCR_AB    0x08
#define RTL_RCR_WRAP  0x80

/* RX buffer size: 8K+16 */
#define RX_BUF_SIZE (8192 + 16)

int  rtl8139_init(void);
int  rtl8139_send(const void *data, int len);
int  rtl8139_poll(void *buf, int max_len);
void rtl8139_get_mac(uint8_t *mac);
int  rtl8139_link_up(void);
int  rtl8139_present(void);

#endif
