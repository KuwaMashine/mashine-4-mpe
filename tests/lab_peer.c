/* SPDX-License-Identifier: GPL-3.0-only. USB test adapter from editor_host.c. */
#define FELUCCA_OTA 1
#include "../web/play-panel.c"
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void rx_take(void);
static void ota_idle(void) { rx_take(); }             /* the host takes the replies */
#include "../firmware/src/editor.c"


/* ---- the harness: frames, replies */
static uint8_t rx_last[1024];
static uint32_t rx_n;                                  /* the last reply (F0..F7), from the SysEx ring */
static void rx_take(void)
{
    while (so_r != so_w) {
        uint32_t pkt = sx_out_q[so_r % SXQ], cin = pkt & 15u, k, nb = cin == 4u || cin == 7u ? 3u : cin == 6u ? 2u : 1u;
        so_r++;
        for (k = 0; k < nb; k++) {
            uint8_t b = (uint8_t)(pkt >> (8u * (k + 1u)));
            if (b == 0xF0u) rx_n = 0;
            if (rx_n < sizeof rx_last) rx_last[rx_n++] = b;
        }
    }
}
/* the same through USB-MIDI packets (usb.c midi_in_event / sysex_byte) */
static void usb_sysex(const uint8_t *f, uint32_t n)
{
    uint8_t b[700];
    uint32_t m = 0, i;
    b[m++] = 0xF0;
    for (i = 0; i < n && m < sizeof b - 1; i++) b[m++] = f[i];
    b[m++] = 0xF7;
    for (i = 0; i < m; i += 3) {
        uint32_t k = m - i >= 3 ? 3 : m - i, cin = k == 3 && i + 3 < m ? 4u : k == 3 ? 7u : 4u + k;
        uint32_t pkt = cin | (uint32_t)b[i] << 8 | (k > 1 ? (uint32_t)b[i + 1] << 16 : 0) | (k > 2 ? (uint32_t)b[i + 2] << 24 : 0);
        midi_in_event(pkt);
    }
    rx_n = 0;
    ed_service();
    rx_take();
    sx_ready = 0;
}

API("call") unsigned call(unsigned len){usb_sysex((const uint8_t *)&incoming,len);return rx_n;}
API("reply") void *reply(void){return rx_last;}
