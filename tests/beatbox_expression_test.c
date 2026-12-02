/* SPDX-License-Identifier: GPL-3.0-only */
/* Play each factory voice at identical velocity, then move one MPE axis at a time. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <assert.h>

enum { WINDOW_BLOCKS = 64, WINDOW = WINDOW_BLOCKS * CTL };
typedef struct {
    int32_t samples[WINDOW];
    uint32_t phase_step;
    double energy;
    int32_t gain;
} take_t;

static void take(take_t *take, unsigned engine, unsigned preset, int bend, int slide, int pressure)
{
    track_t *lead = &trk[2];
    memset(trk, 0, sizeof trk);
    memset(bb_touch, 0, sizeof bb_touch);
    memset(eng_arena_own, 0, sizeof eng_arena_own);
    host_tracks_init();
    song.sel = 2;
    host_preset(lead, engine, preset);
    rng_state = 0x1234567u;
    beatbox_mpe_event(1, 0x90, 60, 90);
    int32_t block[CTL];
    for (unsigned i = 0; i < 320; ++i) {
        memset(block, 0, sizeof block);
        track_render(lead, block, CTL);
    }
    beatbox_mpe_event(1, 0xe0, (8192 + bend) & 127, (8192 + bend) >> 7);
    beatbox_mpe_event(1, 0xb0, 74, slide);
    beatbox_mpe_event(1, 0xd0, pressure, 0);
    voice_t *v = NULL;
    for (unsigned k = 0; k < NVOICE; ++k)
        if (lead->v[k].gate && lead->v[k].member == 1) v = &lead->v[k];
    assert(v);
    take->energy = 0;
    for (unsigned i = 0; i < WINDOW_BLOCKS; ++i) {
        /* Oscillator B shares the played pitch ratio. NoteFold applies audio-rate
         * FM to A, so its instantaneous phase increment includes timbre modulation. */
        uint32_t start = v->ph[1];
        int32_t *out = take->samples + i * CTL;
        memset(out, 0, sizeof block);
        track_render(lead, out, CTL);
        take->phase_step = v->ph[1] - start;
        for (unsigned j = 0; j < CTL; ++j)
            take->energy += (double)out[j] * out[j];
    }
    take->gain = v->env_out;
    beatbox_mpe_event(1, 0x80, 60, 0);
}

static double waveform_difference(const take_t *a, const take_t *b)
{
    double cross = 0;
    for (unsigned j = 0; j < WINDOW; ++j) cross += (double)a->samples[j] * b->samples[j];
    return 1.0 - cross / sqrt(a->energy * b->energy);
}

int main(void)
{
    static take_t center, bent, slid, pressed;
    int fails = 0;
    for (unsigned e = 0; e < NENGINES; ++e)
        for (unsigned p = 0; p < ENGINES[e]->npresets; ++p) {
            take(&center, e, p, 0, 64, 0);
            take(&bent, e, p, 512, 64, 0);
            take(&slid, e, p, 0, 112, 0);
            take(&pressed, e, p, 0, 64, 110);
            double pitch = (double)bent.phase_step / center.phase_step;
            double timbre = waveform_difference(&center, &slid);
            double swell = (double)pressed.gain / center.gain;
            double loudness_db = 10 * log10(pressed.energy / center.energy);
            printf("%s: X %.3f ratio, Y %.3f shape difference, Z gain %.3f, output %+.1f dB\n",
                   ENGINES[e]->presets[p].name, pitch, timbre, swell, loudness_db);
            if (!(pitch > 1.185 && pitch < 1.193 && timbre > .002 && swell > 1.35 && loudness_db > 1.0))
                ++fails;
        }
    return !!fails;
}
