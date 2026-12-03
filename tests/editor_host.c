/* SPDX-License-Identifier: GPL-3.0-only */
/* Host harness for the web editor's SysEx protocol (firmware/src/editor.c, editor_fm6.c, editor_dsyn.c,
 * editor_live.c) with the real storage.c / upreset.c / project.c (fm6_bank.c, arranger_scene.c) on a RAM image
 * of the 1 MiB NOR, the real usb.c SysEx assembly (FELUCCA_OTA), the real UI (as tests/ui_pages_test.c) and the
 * audio (mix_block) between frames. Included by tests/editor_fuzz.c. Same include order as felucca.c. */
#include <stdint.h>
#include "../firmware/hal/fm1_flash_id.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define FELUCCA_ARRANGER 1
#define FELUCCA_FLASH 1
#define FELUCCA_OTA 1
/* the flash: a RAM image, read where it is (the XIP window) */
static uint8_t nor[0x100000] __attribute__((aligned(4096)));
#define SMP_USER_XIP(k) ((const uint8_t *)nor + SMP_USER_OFF((uint32_t)(k)))
#define FM6_BANK_XIP(copy) ((const uint8_t *)nor + st_sector(OBJ_FM6BANK, copy) + ST_PAYLOAD_OFF)
#define ST_XIP_PTR(off) ((const uint8_t *)nor + (off))
/* (the user slots' zones are rebased onto SMP_DATA, eng_sample.c smp_user_scan: one 32-bit offset space, as the flash
 * is on the FM-1, so their reads index SMP_DATA past its own size into the flash image. Under -fsanitize=bounds, build
 * with -I to a copy of build/gen/felucca_samples.h whose SMP_DATA is read through a pointer: tests/editor_fuzz.sh) */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <assert.h>
#include "../web/panel-host.h"
/* ---- the ota hooks usb.c needs (felucca.c) */
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void rx_take(void);
static void ota_idle(void) { rx_take(); }             /* the host takes the replies */
#include "../firmware/src/editor.c"
#include "../firmware/src/splash.c"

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
/* a frame of n bytes (between F0 and F7) straight into the frame buffer, as usb.c leaves it: ed_service */
static void ed_inject(const uint8_t *f, uint32_t n)
{
    if (n > sizeof sx_frame) n = sizeof sx_frame;
    memcpy(sx_frame, f, n);
    sx_frame_len = n;
    sx_ready = 1;
    rx_n = 0;
    ed_service();
    rx_take();
    sx_ready = 0;                                      /* (ota_service would take one that is not the editor's) */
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
static int32_t audio_peak;
static uint32_t audio_bad;
static void audio_blocks(uint32_t nb)
{
    static int32_t o[CTL * 2];
    uint32_t q, i;
    for (q = 0; q < nb; q++) {
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++) {
            int32_t a = o[i] < 0 ? -o[i] : o[i];
            if (a > audio_peak) audio_peak = a;
            if (a > 40000) audio_bad++;
        }
        for (i = 1; i < CTL; i += 2u) {
            scope_bufr[scope_w & (SCOPE_N - 1u)] = vis_tap[2u * i + 1u];
            scope_buf[scope_w++ & (SCOPE_N - 1u)] = vis_tap[2u * i];
        }
    }
}
static void ui_frame(void)
{
    audio_blocks(22);
    ed_service();
    ui_input(); ui_leds(); ui_draw();
    autosave_tick();
    sections_flush();
    fm1_ms += 16;
}

static void harness_init(void)
{
    uint32_t i;
    memset(nor, 0xFF, sizeof nor);
    if ((uintptr_t)nor < (uintptr_t)SMP_DATA || (uintptr_t)nor - (uintptr_t)SMP_DATA > 0xF0000000u) {
        printf("editor: the flash image must lie above SMP_DATA within 4 GiB (32-bit offsets)\n");
        exit(2);
    }
    panel = PANEL_DEFAULT;
    layers_init();
    settings.palette = 4;
    palette_set(4);
    host_tracks_init();
    persist_boot();
    for (i = 0; i < NPART; i++) { set_engine_of(&trk[i], TRK_DEF[i][0]); apply_preset_to(&trk[i], TRK_DEF[i][1]); trk[i].engine = trk[i].eng_req; }
    TDRUM->p[P_E0] = DRUM_DEFAULT_KIT;
    usb.config = 1;
}

/* every parameter of every track inside its range (as the editor / a load must leave them) */
#ifndef KNOWN_DRLVL                                  /* 1: TRACK_MIX of track 4 writes EQ LOW past its range (reported) */
#define KNOWN_DRLVL 0
#endif
static uint32_t vel_over;                              /* steps with a velocity > 127 seen (a restored project) */
static int params_check(char *why, size_t nw)
{
    uint32_t k, i;
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        for (i = 0; i < P_COUNT; i++) {
            const param_desc_t *d = k == TRK_DRUM && i == P_E0 ? &DRUM_KIT_DESC :
                                    i >= P_E0 && i <= P_E7 ? &ENGINES[t->eng_req % NENGINES]->edit[i - P_E0] : &TP[i];
            if (k == TRK_DRUM && i > P_E0 && i <= P_E7)
                continue;                                   /* (the drum track has no engine values) */
            if (k != TRK_DRUM && i >= P_E0 && t->engine != t->eng_req)
                continue;                                   /* (an engine switch fading: the values are the next one's) */
            if (t->p[i] < d->min || t->p[i] > d->max) {
                snprintf(why, nw, "trk %u p[%u] (%s) = %d outside %d..%d (eng %u)", k, i, d->label, t->p[i], d->min, d->max,
                         t->eng_req);
                return 0;
            }
        }
        if (t->eng_req >= NENGINES) { snprintf(why, nw, "trk %u eng_req %u", k, t->eng_req); return 0; }
        for (i = 0; i < NLOCK; i++) {
            const plock_t *l = &t->lock[i];
            const param_desc_t *d;
            if (l->step == LOCK_FREE) continue;
            if (l->step >= NSTEP || l->param >= P_COUNT) { snprintf(why, nw, "trk %u lock %u step %u param %u", k, i, l->step, l->param); return 0; }
            d = k == TRK_DRUM && l->param == P_E0 ? &DRUM_KIT_DESC :
                l->param >= P_E0 && l->param <= P_E7 ? 0 : &TP[l->param];
            if (d && (l->val < d->min || l->val > d->max)) {   /* (an engine value: clamped when it plays, seq.c lock_write) */
                snprintf(why, nw, "trk %u lock %u (step %u, %s) = %d outside %d..%d", k, i, l->step, d->label, l->val, d->min, d->max);
                return 0;
            }
        }
        if (!is_drum(t))
            for (i = 0; i < NSTEP; i++) {
                const step_t *s = &t->step[i];
                uint32_t j;
                if (s->vel > 127u) vel_over++;
                if (s->n > 4u || s->time > ST_REST) { snprintf(why, nw, "trk %u step %u n %u time %u vel %u", k, i, s->n, s->time, s->vel); return 0; }
                for (j = 0; j < 4u; j++)
                    if (s->note[j] > 127u) { snprintf(why, nw, "trk %u step %u note %u", k, i, s->note[j]); return 0; }
            }
        for (i = 0; i < NSTEP; i++)
            if (t->micro[i] < MICRO_MIN || t->micro[i] > MICRO_MAX) { snprintf(why, nw, "trk %u micro[%u] %d", k, i, t->micro[i]); return 0; }
    }
    for (i = 0; i < G_COUNT; i++)
        if ((song.g[i] < GP[i].min || song.g[i] > GP[i].max) && !(KNOWN_DRLVL && i == G_DRLVL)) {
            snprintf(why, nw, "g[%u] (%s) = %d outside %d..%d", i, GP[i].label, song.g[i], GP[i].min, GP[i].max);
            return 0;
        }
    if (song.sel >= NTRK) { snprintf(why, nw, "sel %u", song.sel); return 0; }
#if CLIPPER_SYNTH
    for (k = 0; k < NPART; k++) {                       /* Clipper: the patches the audio plays, every byte in range */
        fmx_patch_t f = fmx_cur[k];
        hy_patch_t h = hy_cur[k], hi = hy_in[k];
        fmx_sanitize(&f);
        hy_sanitize(&h);
        hy_sanitize(&hi);
        memcpy(f.name, fmx_cur[k].name, sizeof f.name);   /* (the name: a 0 in it shows as a space, nothing reads it) */
        if (memcmp(&f, &fmx_cur[k], sizeof f)) {
            uint32_t q; for (q = 0; q < sizeof f && ((uint8_t *)&f)[q] == ((const uint8_t *)&fmx_cur[k])[q]; q++) ;
            snprintf(why, nw, "part %u: fmx_cur byte %u = %u not sanitized (-> %u)", k, q, ((const uint8_t *)&fmx_cur[k])[q], ((uint8_t *)&f)[q]); return 0; }
        memcpy(h.name, hy_cur[k].name, sizeof h.name);
        memcpy(hi.name, hy_in[k].name, sizeof hi.name);
        if (memcmp(&h, &hy_cur[k], sizeof h)) {
            uint32_t q; for (q = 0; q < sizeof h && ((uint8_t *)&h)[q] == ((const uint8_t *)&hy_cur[k])[q]; q++) ;
            snprintf(why, nw, "part %u: hy_cur byte %u = %u not sanitized (-> %u)", k, q, ((const uint8_t *)&hy_cur[k])[q], ((uint8_t *)&h)[q]); return 0; }
        if (memcmp(&hi, &hy_in[k], sizeof hi)) {
            uint32_t q; for (q = 0; q < sizeof hi && ((uint8_t *)&hi)[q] == ((const uint8_t *)&hy_in[k])[q]; q++) ;
            snprintf(why, nw, "part %u: hy_in byte %u = %u not sanitized (-> %u)", k, q, ((const uint8_t *)&hy_in[k])[q], ((uint8_t *)&hi)[q]); return 0; }
        for (i = 0; i < MSEQ_LANES * MSEQ_STEPS; i++)
            if (trk[k].ms[i / MSEQ_STEPS][i % MSEQ_STEPS] < -8 || trk[k].ms[i / MSEQ_STEPS][i % MSEQ_STEPS] > 7) {
                snprintf(why, nw, "part %u: mod seq step %u = %d", k, i, trk[k].ms[i / MSEQ_STEPS][i % MSEQ_STEPS]);
                return 0;
            }
    }
#endif
    return 1;
}
