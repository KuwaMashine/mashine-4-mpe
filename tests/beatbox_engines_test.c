/* SPDX-License-Identifier: GPL-3.0-only
 * Beatbox native DSP checks. Build as hostsim with BEATBOX=1, CLIPPER_SYNTH=0. */
#define main hostsim_main
#include "hostsim.c"
#undef main

enum { TEST_BLOCKS = 96, NSAMP = TEST_BLOCKS * CTL };
static int32_t ref[NSAMP], alt[NSAMP];
static int32_t factory_audio[32][NSAMP];
static const char *factory_name[32];

/* Monitor only the first voice. Additional voices can affect this output
 * solely through NoteFold's signal network. */
static void render_lane(int32_t *capture, unsigned engine, unsigned preset, unsigned voices,
                        int changed, int value, int reverse)
{
    const engine_t *e = ENGINES[engine];
    track_t *t = &trk[0];
    memset(t, 0, sizeof *t);
    memset(eng_arena_own, 0, sizeof eng_arena_own);
    host_preset(t, engine, preset);
    if (changed >= 0)
        t->p[P_E0 + changed] = value;
    for (unsigned k = 0; k < voices; ++k) {
        t->v[k].active = 1;
        e->note_on(t, &t->v[k]);
    }
    for (unsigned block = 0; block < TEST_BLOCKS; ++block) {
        if (e->block)
            e->block(t);
        for (unsigned j = 0; j < voices; ++j) {
            unsigned k = reverse ? voices - j - 1 : j;
            int32_t out[CTL] = {0};
            vmod_t m = {.inc = pitch_inc((60 + k * 5) * 16), .shape = 64 << 8,
                        .amp0 = 24000, .amp1 = 24000};
            e->render(t, &t->v[k], out, CTL, &m);
            if (!k)
                memcpy(capture + block * CTL, out, sizeof out);
        }
    }
}

static double rms_delta(void)
{
    double energy = 0;
    for (int i = 0; i < NSAMP; ++i) {
        double d = alt[i] - ref[i];
        energy += d * d;
    }
    return sqrt(energy / NSAMP);
}

/* A copied preset or a change that reduces it to the same waveform at a different
 * level is audible on a chord. Correlate equal-pitch takes after normalizing gain. */
static double similarity(const int32_t *a, const int32_t *b)
{
    double aa = 0, bb = 0, ab = 0;
    for (unsigned i = 0; i < NSAMP; ++i) {
        aa += (double)a[i] * a[i];
        bb += (double)b[i] * b[i];
        ab += (double)a[i] * b[i];
    }
    return aa && bb ? fabs(ab) / sqrt(aa * bb) : 1.0;
}

int main(void)
{
    int fails = 0;
    unsigned captured = 0;
    double closest = 0;
    const char *first = "", *second = "";
    for (unsigned e = 0; e < 2; ++e) {
        const engine_t *eng = ENGINES[e];
        for (unsigned p = 0; p < eng->npresets; ++p) {
            const preset_t *pr = &eng->presets[p];
            if (captured == NELEM(factory_audio)) return 1;
            for (unsigned i = 0; i < 8; ++i)
                if (pr->e[i] < eng->edit[i].min || pr->e[i] > eng->edit[i].max) ++fails;
            for (unsigned i = 0; i < 4; ++i)
                if (pr->env[i] > TP[P_ATK+i].max || pr->fx[i] > TP[P_DIST+i].max + 1) ++fails;
            render_lane(ref, e, p, 4, -1, 0, 0);
            for (unsigned older = 0; older < captured; ++older) {
                double corr = similarity(factory_audio[older], ref);
                if (corr > closest) {
                    closest = corr;
                    first = factory_name[older];
                    second = pr->name;
                }
            }
            factory_name[captured] = pr->name;
            memcpy(factory_audio[captured++], ref, sizeof ref);
            int peak = 0;
            for (int i = 0; i < NSAMP; ++i)
                if (abs(ref[i]) > peak)
                    peak = abs(ref[i]);
            if (peak < 300 || peak > 32767)
                ++fails;
            printf("%s / %s: isolated voice peak %d\n", eng->name, eng->presets[p].name, peak);
        }
        for (int k = 0; k < 4; ++k) {
            render_lane(ref, e, 0, 4, k, 0, 0);
            render_lane(alt, e, 0, 4, k, eng->edit[k].max, 0);
            double delta = rms_delta();
            if (delta < 30)
                ++fails;
            printf("%s / %s: endpoint RMS difference %.1f\n", eng->name, eng->edit[k].label, delta);
        }
        for (int count = 1; count <= 4; count += 3) {
            render_lane(ref, e, 0, count, 7, 0, 0);
            render_lane(alt, e, 0, count, 7, 127, 0);
            double delta = rms_delta();
            if (delta < 100)
                ++fails;
            printf("%s X-MOD with %d voice(s): RMS difference %.1f\n", eng->name, count, delta);
        }
    }
    printf("%u distinct oscillator patches; closest normalized correlation %.4f (%s / %s)\n",
           captured, closest, first, second);
    if (captured != NELEM(factory_audio) || closest > .999) ++fails;
    render_lane(ref, 1, 1, 4, 7, 127, 0);
    render_lane(alt, 1, 1, 4, 7, 127, 1);
    if (memcmp(ref, alt, sizeof ref) != 0)
        ++fails;
    render_lane(alt, 1, 1, 1, 7, 127, 0);
    printf("NoteFold network vs solo carrier: RMS difference %.1f\n", rms_delta());
    if (rms_delta() < 100)
        ++fails;
    render_lane(ref, 1, 1, 4, 7, 0, 0);
    render_lane(alt, 1, 1, 1, 7, 0, 0);
    if (memcmp(ref, alt, sizeof ref) != 0)
        ++fails;
    printf("Beatbox engine checks: %d failures\n", fails);
    return !!fails;
}
