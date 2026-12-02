/* SPDX-License-Identifier: GPL-3.0-only */
/* The real USB / DIN parsers, shared clock, voice allocator and stereo mixer. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <assert.h>

static int din;
static uint32_t ticks, peak;
static void block(void)
{
    int32_t out[2 * CTL];
    mix_block(out, CTL);
    for (unsigned i = 0; i < 2 * CTL; i++)
        if ((uint32_t)abs(out[i]) > peak) peak = (uint32_t)abs(out[i]);
    fm1_ms = ++ticks * CTL * 1000u / FS;
}
static void midi(uint8_t st, uint8_t a, uint8_t b)
{
    if (din) {
        um_byte(st);
        if (st < 0xF8) {
            um_byte(a);
            if (um_len(st) == 2) um_byte(b);
        }
    } else {
        uint8_t p[4] = {st >= 0xF8 ? 15 : st >> 4, st, a, b};
        assert(ep1_take(p, sizeof p));
    }
    block();
}
static unsigned gates(void)
{
    unsigned n = 0;
    for (unsigned i = 0; i < NVOICE; i++) n += trk[BB_LEAD].v[i].gate != 0;
    return n;
}
static voice_t *held(unsigned ch, unsigned pitch)
{
    for (unsigned i = 0; i < NVOICE; i++) {
        voice_t *v = &trk[BB_LEAD].v[i];
        if (v->gate && v->member == ch && v->note == pitch) return v;
    }
    return NULL;
}

static void performance(void)
{
    host_tracks_init();
    track_t *lead = &trk[BB_LEAD];
    host_preset(lead, 0, 0);
    beatbox_player_defaults();
    song.sel = TRK_DRUM;
    lead->p[P_VOICE] = V_POLY;
    lead->p[P_AOCT] = 2;
    lead->p[P_AGATE] = 64;
    lead->p[P_AHOLD] = 1;
    beatbox_set_mode(lead, BB_ARP);
    block();
    midi(0x91, 60, 71);
    midi(0x99, 67, 104);
    midi(0xE1, 0, 68); midi(0xB1, 74, 94); midi(0xD1, 85, 0);
    midi(0xE9, 0, 60); midi(0xB9, 74, 44); midi(0xD9, 109, 0);
    unsigned pitches = 0, silent = 0;
    for (unsigned j = 0; j < FS * 2 / CTL; j++) {
        block();
        assert(gates() <= 1);                      /* the two dry notes never double the clocked voice */
        if (!gates()) silent++;
        for (unsigned i = 0; i < NVOICE; i++) {
            voice_t *v = &lead->v[i];
            if (!v->gate) continue;
            if (v->member == 1) {
                assert((v->note == 60 || v->note == 72) && v->member_bend == 512 &&
                       v->member_pressure == 85 && v->member_slide == 30 && v->vel == 71);
                pitches |= v->note == 60 ? 1u : 4u;
            } else {
                assert(v->member == 9 && (v->note == 67 || v->note == 79) && v->member_bend == -512 &&
                       v->member_pressure == 109 && v->member_slide == -20 && v->vel == 104);
                pitches |= v->note == 67 ? 2u : 8u;
            }
        }
    }
    assert(pitches == 15 && silent && peak && !song.playing && !drums.hits);
    /* A pitch bend on the transposed step acts on the sounding voice immediately. */
    for (unsigned j = 0; j < FS / CTL && !held(1, 72); j++) block();
    assert(held(1, 72));
    midi(0xE1, 0, 70);
    assert(held(1, 72) && held(1, 72)->member_bend == 768);
    midi(0xB0, 64, 127); midi(0x81, 60, 0); midi(0x89, 67, 0);
    assert(bb_arp_n == 2);
    silent = 0;
    for (unsigned j = 0; j < FS / CTL; j++) { block(); if (!gates()) silent++; }
    assert(silent);                                 /* pedal holds the source chord but all rhythmic gates still end */
    midi(0xB1, 120, 0);
    assert(bb_arp_n == 1);
    midi(0xB0, 64, 0);
    assert(!bb_arp_n && !gates());

    /* Two equal pitches are separate sources, even in CHORD mode. */
    lead->p[P_AMODE] = AM_CHORD;
    lead->p[P_AOCT] = 1;
    midi(0x92, 60, 80); midi(0x9F, 60, 100);
    for (unsigned j = 0; j < FS / CTL && gates() != 2; j++) block();
    assert(held(2, 60) && held(15, 60));
    midi(0x82, 60, 0);
    assert(!held(2, 60) && held(15, 60));
    midi(0x9F, 67, 97); midi(0x8F, 60, 0);
    assert(bb_arp_n == 1 && bb_touch[15].note == 67);

    beatbox_set_mode(lead, BB_NOTES); block();
    assert(!bb_arp_n && gates() == 1 && held(15, 67));
    midi(0x91, 72, 98);
    assert(gates() == 2 && held(1, 72));
    beatbox_set_mode(lead, BB_ARP); block();
    assert(bb_arp_n == 2 && gates() <= 1);
    /* Clock Start/Stop from each port; a stopped external master never free-runs. */
    for (unsigned j = 0; j < FS / CTL && !gates(); j++) block();
    assert(gates() == 1);
    song.g[G_SYNC] = din ? 2 : 1;
    block(); assert(!gates());                       /* changing sync while sounding cannot freeze its gate */
    transport_req = 2; block();
    assert(!gates());
    midi(0x81, 72, 0); midi(0x91, 72, 80);
    for (unsigned j = 0; j < 100; j++) block();
    assert(!gates());
    midi(0xFA, 0, 0); block();
    unsigned seen = 0;
    for (unsigned p = 0; p < 48; p++) {
        midi(0xF8, 0, 0);
        for (unsigned j = 0; j < 29; j++) {
            block();
            if (held(1, 72)) seen |= 1;
            if (held(15, 67)) seen |= 2;
        }
    }
    assert(song.playing && seen == 3 && drums.hits && trk[0].seq_idx && trk[1].seq_idx);
    midi(0xFC, 0, 0); block();
    assert(!song.playing && !gates());
    midi(0xB0, 123, 0); block();
    assert(!bb_arp_n && !gates());
    printf("%s lead arp: independent gestures, four octave pitches, rhythmic pedal, duplicate notes, mode changes, clock and panic passed (peak %u)\n",
           din ? "DIN" : "USB", peak);
}
int main(void)
{
    for (din = 0; din <= 1; din++) {
        int status, child = fork();
        assert(child >= 0);
        if (!child) { performance(); fflush(stdout); _exit(0); }
        if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) return 1;
    }
    return 0;
}
