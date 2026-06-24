#ifndef NEXOS_WIFI_H
#define NEXOS_WIFI_H

#include <stdint.h>

/* ── 802.11 frame types ── */
#define WIFI_MGMT     0x00
#define WIFI_CTRL     0x04
#define WIFI_DATA     0x08

/* ── management subtypes ── */
#define WIFI_ASSOC_REQ     0x00
#define WIFI_ASSOC_RESP    0x01
#define WIFI_REASSOC_REQ   0x02
#define WIFI_REASSOC_RESP  0x03
#define WIFI_PROBE_REQ     0x04
#define WIFI_PROBE_RESP    0x05
#define WIFI_BEACON        0x08
#define WIFI_ATIM          0x09
#define WIFI_DISASSOC      0x0A
#define WIFI_AUTH          0x0B
#define WIFI_DEAUTH        0x0C

/* ── information element IDs ── */
#define IE_SSID         0
#define IE_SUPP_RATES   1
#define IE_DS_PARAM     3
#define IE_COUNTRY      7
#define IE_RSN          48
#define IE_HT_CAP       45
#define IE_VHT_CAP      191
#define IE_EXT_CAP      127
#define IE_VENDOR       221

/* ── auth algo ── */
#define WIFI_AUTH_OPEN      0
#define WIFI_AUTH_SHARED    1

/* ── status codes ── */
#define WIFI_STATUS_SUCCESS 0

/* ── WiFi state machine ── */
#define WIFI_STATE_DISABLED   0
#define WIFI_STATE_SCANNING   1
#define WIFI_STATE_AUTHING    2
#define WIFI_STATE_ASSOCING   3
#define WIFI_STATE_CONNECTED  4
#define WIFI_STATE_ERROR      5

/* ── encryption ── */
#define WIFI_CIPHER_NONE   0
#define WIFI_CIPHER_WEP    1
#define WIFI_CIPHER_CCMP   2
#define WIFI_CIPHER_TKIP   3

/* ── 802.11 frame header (24 bytes) ── */
typedef struct __attribute__((packed)) {
    uint16_t frame_control;
    uint16_t duration;
    uint8_t  addr1[6];
    uint8_t  addr2[6];
    uint8_t  addr3[6];
    uint16_t seq_ctrl;
} wifi_hdr_t;

/* ── beacon/probe response fixed params ── */
typedef struct __attribute__((packed)) {
    uint64_t timestamp;
    uint16_t beacon_interval;
    uint16_t capabilities;
} wifi_beacon_fixed_t;

/* ── auth frame body ── */
typedef struct __attribute__((packed)) {
    uint16_t algo;
    uint16_t seq;
    uint16_t status;
} wifi_auth_t;

/* ── assoc request body ── */
typedef struct __attribute__((packed)) {
    uint16_t capabilities;
    uint16_t listen_interval;
} wifi_assoc_req_t;

/* ── assoc response body ── */
typedef struct __attribute__((packed)) {
    uint16_t capabilities;
    uint16_t status;
    uint16_t aid;
} wifi_assoc_resp_t;

/* ── scanned AP ── */
#define MAX_APS 32
#define MAX_SSID_LEN 32

typedef struct {
    uint8_t  bssid[6];
    char     ssid[MAX_SSID_LEN + 1];
    int      ssid_len;
    int      channel;
    int      rssi;
    int      auth;      /* 0=open, 1=WEP, 2=WPA2, 3=WPA3 */
    uint16_t caps;
    int      beacon_interval;
} wifi_ap_t;

/* ── global state ── */
typedef struct {
    int   state;
    wifi_ap_t aps[MAX_APS];
    int   ap_count;
    int   cur_ap;          /* index of AP we're connecting to */
    int   auth_seq;
    int   assoc_sent;
    uint16_t assoc_aid;
    uint8_t  our_mac[6];
    char     iface_name[32];
} wifi_state_t;

/* ── API ── */
void wifi_init(wifi_state_t *ws);
void wifi_scan(wifi_state_t *ws, const uint8_t *channel_list, int n_channels);
void wifi_connect(wifi_state_t *ws, int ap_idx);
void wifi_tick(wifi_state_t *ws);
const char *wifi_state_name(int state);

/* ── frame helpers ── */
int  wifi_frame_type(const uint8_t *frame);
int  wifi_frame_subtype(const uint8_t *frame);
const uint8_t *wifi_find_ie(const uint8_t *body, int body_len, uint8_t ie_id, int *ie_len);

#endif
