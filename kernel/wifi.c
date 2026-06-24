#include "include/wifi.h"

/* ── frame type/subtype helpers ── */
int wifi_frame_type(const uint8_t *frame) {
    return frame[0] & 0x0C;
}

int wifi_frame_subtype(const uint8_t *frame) {
    return (frame[0] >> 4) & 0x0F;
}

const uint8_t *wifi_find_ie(const uint8_t *body, int body_len, uint8_t ie_id, int *ie_len) {
    int off = 0;
    while (off + 1 < body_len) {
        uint8_t id = body[off];
        uint8_t len = body[off + 1];
        if (off + 2 + len > body_len) break;
        if (id == ie_id) {
            *ie_len = len;
            return body + off + 2;
        }
        off += 2 + len;
    }
    *ie_len = 0;
    return 0;
}

/* ── state name ── */
const char *wifi_state_name(int state) {
    switch (state) {
        case WIFI_STATE_DISABLED:  return "DISABLED";
        case WIFI_STATE_SCANNING:  return "SCANNING";
        case WIFI_STATE_AUTHING:   return "AUTHING";
        case WIFI_STATE_ASSOCING:  return "ASSOCING";
        case WIFI_STATE_CONNECTED: return "CONNECTED";
        case WIFI_STATE_ERROR:     return "ERROR";
        default:                   return "?";
    }
}

/* ── init ── */
void wifi_init(wifi_state_t *ws) {
    ws->state = WIFI_STATE_DISABLED;
    ws->ap_count = 0;
    ws->cur_ap = -1;
    ws->auth_seq = 0;
    ws->assoc_sent = 0;
    ws->assoc_aid = 0;
    ws->our_mac[0] = 0;
    ws->our_mac[1] = 0;
    ws->our_mac[2] = 0;
    ws->our_mac[3] = 0;
    ws->our_mac[4] = 0;
    ws->our_mac[5] = 0;
    ws->iface_name[0] = '\0';
}

/* ── parse a beacon/probe response frame ── */
static int parse_beacon(wifi_state_t *ws, const uint8_t *frame, int len, int rssi) {
    if (len < (int)sizeof(wifi_hdr_t) + (int)sizeof(wifi_beacon_fixed_t))
        return -1;

    const uint8_t *bssid = frame + 16;  /* addr3 in mgmt frame = BSSID */
    const wifi_beacon_fixed_t *fix = (const wifi_beacon_fixed_t *)(frame + sizeof(wifi_hdr_t));
    const uint8_t *ies = frame + sizeof(wifi_hdr_t) + sizeof(wifi_beacon_fixed_t);
    int ies_len = len - (int)(ies - frame);
    if (ies_len < 0) return -1;

    /* check if we already have this BSSID */
    for (int i = 0; i < ws->ap_count; i++) {
        int same = 1;
        for (int j = 0; j < 6; j++)
            if (ws->aps[i].bssid[j] != bssid[j]) { same = 0; break; }
        if (same) return -1;
    }
    if (ws->ap_count >= MAX_APS) return -1;

    wifi_ap_t *ap = &ws->aps[ws->ap_count];

    for (int j = 0; j < 6; j++) ap->bssid[j] = bssid[j];

    /* SSID */
    int ssid_len;
    const uint8_t *ssid = wifi_find_ie(ies, ies_len, IE_SSID, &ssid_len);
    if (!ssid) ssid_len = 0;
    if (ssid_len > MAX_SSID_LEN) ssid_len = MAX_SSID_LEN;
    for (int j = 0; j < ssid_len; j++) ap->ssid[j] = (char)ssid[j];
    ap->ssid[ssid_len] = '\0';
    ap->ssid_len = ssid_len;

    /* channel */
    int ch_len;
    const uint8_t *ch = wifi_find_ie(ies, ies_len, IE_DS_PARAM, &ch_len);
    ap->channel = (ch && ch_len >= 1) ? ch[0] : 0;

    /* capabilities */
    ap->caps = fix->capabilities;
    ap->beacon_interval = fix->beacon_interval;
    ap->rssi = rssi;

    /* detect encryption from RSN IE (WPA2) */
    int rsn_len;
    const uint8_t *rsn = wifi_find_ie(ies, ies_len, IE_RSN, &rsn_len);
    if (rsn && rsn_len >= 2) {
        ap->auth = WIFI_CIPHER_CCMP;
    } else if (ap->caps & 0x10) {
        ap->auth = WIFI_CIPHER_WEP;
    } else {
        ap->auth = WIFI_CIPHER_NONE;
    }

    ws->ap_count++;
    return 0;
}

/* ── scan ── */
void wifi_scan(wifi_state_t *ws, const uint8_t *channel_list, int n_channels) {
    (void)channel_list;
    (void)n_channels;
    ws->state = WIFI_STATE_SCANNING;
    ws->ap_count = 0;
}

/* ── connect ── */
void wifi_connect(wifi_state_t *ws, int ap_idx) {
    if (ap_idx < 0 || ap_idx >= ws->ap_count) return;
    ws->cur_ap = ap_idx;
    ws->auth_seq = 0;
    ws->assoc_sent = 0;
    ws->state = WIFI_STATE_AUTHING;
}

/* ── periodic tick (called from driver when frame arrives or timer fires) ── */
void wifi_tick(wifi_state_t *ws) {
    if (ws->state == WIFI_STATE_DISABLED) return;

    if (ws->state == WIFI_STATE_AUTHING) {
        ws->auth_seq++;
        if (ws->auth_seq >= 2)
            ws->state = WIFI_STATE_ASSOCING;
    }

    if (ws->state == WIFI_STATE_ASSOCING) {
        if (!ws->assoc_sent) {
            ws->assoc_sent = 1;
        } else {
            ws->state = WIFI_STATE_CONNECTED;
        }
    }
}
