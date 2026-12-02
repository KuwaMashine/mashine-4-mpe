/* SPDX-License-Identifier: GPL-3.0-only
 * Exercise the four player FX through a MIDI-triggered voice, part, sends,
 * bus and final stereo output. BEATBOX=1, CLIPPER_SYNTH=0. */
#define main hostsim_main
#include "hostsim.c"
#undef main

enum { BARSAMP = FS * 5 / CTL * CTL, GATE = FS * 3 / 4 / CTL * CTL };
static int32_t left[BARSAMP], right[BARSAMP];

typedef struct {
    double fundamental, octave, third, side, early, late, tail_octave, tail_base;
    int peak;
} measurement_t;

static void play_case(int effect)
{
    track_t *t = &trk[2];
    int32_t out[CTL * 2];
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    host_preset(t, 0, 0);
    /* Attractor with a bare sine carrier for the spectral measurements. */
    for (int i = 0; i < 8; ++i)
        t->p[P_E0 + i] = 0;
    t->p[P_E4] = 127;
    t->p[P_ATK] = 2; t->p[P_DEC] = 1; t->p[P_SUS] = 127; t->p[P_REL] = 2;
    t->p[P_LEVEL] = 100;
    for (int i = P_DIST; i <= P_REV; ++i)
        t->p[i] = 0;
    if (effect >= P_DIST)
        t->p[effect] = 120;
    song.g[G_DTIME] = 1; /* at 120 BPM, an eighth note is 250 ms */
    song.g[G_DFDBK] = 72; song.g[G_DMIX] = 110; song.g[G_DCOLOR] = 110;
    song.g[G_RSIZE] = 97; song.g[G_RDAMP] = 65;
    song.g[G_CDEPTH] = 100; song.g[G_CRATE] = 53;
    /* Let the preceding case and the shared output filters reach silence. */
    for (int i = 0; i < FS * 2; i += CTL)
        mix_block(out, CTL);
    trk_note_on(t, 59, 105);
    for (int pos = 0; pos < BARSAMP; pos += CTL) {
        if (pos == GATE)
            trk_note_off(t, 59);
        mix_block(out, CTL);
        for (int i = 0; i < CTL; ++i) {
            left[pos + i] = out[2 * i];
            right[pos + i] = out[2 * i + 1];
        }
    }
}

/* Coherent amplitude in each channel, averaged in magnitude. Use Hann windows
 * so abrupt stopping and the diffuse room do not dominate adjacent bins. */
static double spectral(int from, int len, double hz)
{
    double il = 0, ql = 0, ir = 0, qr = 0;
    for (int i = 0; i < len; ++i) {
        double w = .5 - .5 * cos(2 * M_PI * i / (len - 1));
        double phase = 2 * M_PI * hz * i / FS;
        double c = cos(phase) * w, s = sin(phase) * w;
        il += left[from + i] * c; ql += left[from + i] * s;
        ir += right[from + i] * c; qr += right[from + i] * s;
    }
    return 2 * (hypot(il, ql) + hypot(ir, qr)) / len;
}

static double rms_window(int from, int len, int stereo_difference)
{
    double sum = 0;
    for (int i = from; i < from + len; ++i) {
        double l = left[i], r = right[i];
        sum += stereo_difference ? (l - r) * (l - r) : .5 * (l * l + r * r);
    }
    return sqrt(sum / len);
}

static measurement_t measure(void)
{
    measurement_t m = {0};
    const double hz = 440 * pow(2.0, -10.0 / 12);
    for (int i = 0; i < BARSAMP; ++i) {
        if (abs(left[i]) > m.peak) m.peak = abs(left[i]);
        if (abs(right[i]) > m.peak) m.peak = abs(right[i]);
    }
    const int start = FS / 2, tail = GATE + FS / 16, length = FS / 10;
    m.fundamental = spectral(start, length, hz);
    m.octave = spectral(start, length, 2 * hz);
    m.third = spectral(start, length, 3 * hz);
    m.side = rms_window(start, length, 1);
    m.early = rms_window(tail, length, 0);
    m.late = rms_window(BARSAMP - FS / 4, FS / 4, 0);
    m.tail_octave = spectral(tail, length, 2 * hz);
    m.tail_base = spectral(tail, length, hz);
    return m;
}

static void play_drums(int dist, int chorus, int delay, int reverb, int pan)
{
    int32_t out[CTL * 2];
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    memset(&drums, 0, sizeof drums);
    host_tracks_init();
    TDRUM->p[P_DIST] = dist;
    TDRUM->p[P_CHOR] = chorus;
    TDRUM->p[P_PAN] = pan;
    song.g[G_DRLVL] = 90;
    song.g[G_DRDLY] = delay;
    song.g[G_DRREV] = reverb;
    for (int i = 0; i < FS * 2; i += CTL)
        mix_block(out, CTL);
    for (int pos = 0; pos < BARSAMP; pos += CTL) {
        if (pos == 0) input_on(TDRUM, 36, 120);
        if (pos == FS / 8 / CTL * CTL) input_on(TDRUM, 38, 105);
        if (pos == FS / 4 / CTL * CTL) input_on(TDRUM, 42, 110);
        mix_block(out, CTL);
        for (int i = 0; i < CTL; ++i) {
            left[pos + i] = out[2 * i];
            right[pos + i] = out[2 * i + 1];
        }
    }
}

static int check_drums(void)
{
    static int32_t dry[FS / 2];
    int fails = 0;
    play_drums(0, 0, 0, 0, 0);
    memcpy(dry, left, sizeof dry);
    double dry_side = rms_window(0, FS / 2, 1);
    double dry_tail = rms_window(FS / 2, FS / 8, 0);
    play_drums(120, 0, 0, 0, -64);
    double delta = 0, offside = 0;
    for (int i = 0; i < FS / 2; ++i) {
        double d = left[i] - dry[i];
        delta += d * d;
        offside += (double)right[i] * right[i];
    }
    delta = sqrt(delta / (FS / 2));
    offside = sqrt(offside / (FS / 2));
    play_drums(0, 120, 0, 0, 0);
    double chorus_side = rms_window(0, FS / 2, 1);
    play_drums(0, 0, 120, 0, 0);
    double echo_tail = rms_window(FS / 2, FS / 8, 0);
    play_drums(0, 0, 0, 120, 0);
    double room_tail = rms_window(FS / 2, FS / 8, 0);
    play_drums(100, 110, 100, 100, -28);
    double combined_tail = rms_window(FS / 2, FS / 8, 0);
    int peak = 0;
    for (int i = 0; i < BARSAMP; ++i) {
        if (abs(left[i]) > peak) peak = abs(left[i]);
        if (abs(right[i]) > peak) peak = abs(right[i]);
    }
    printf("Circuit 8: distortion delta %.1f, hard-left quiet side %.1f, "
           "chorus L-R %.1f (dry %.1f), tail RMS dry/echo/shimmer/all %.1f/%.1f/%.1f/%.1f, all-FX peak %d\n",
           delta, offside, chorus_side, dry_side, dry_tail, echo_tail, room_tail, combined_tail, peak);
    if (delta < 100 || offside > 15 || chorus_side < 100 || chorus_side < 10 * (1 + dry_side))
        ++fails;
    if (echo_tail < dry_tail * 1.5 + 10 || room_tail < dry_tail * 1.5 + 10
        || combined_tail < dry_tail + 10 || peak > 32760)
        ++fails;
    return fails;
}

/* Give each melodic part the same sustained instrument. Measure the dry sum
 * and the three pre-effect sends before the master limiter can mask the trim. */
static int check_bass_balance(void)
{
    double energy[NPART][4] = {{0}};
    int32_t *bus[4] = {mix_l, send_c, send_d, send_r};
    int failures = 0;
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    duck.g0 = duck.g1 = 32767;
    for (unsigned part = 0; part < NPART; part++) {
        track_t *t = &trk[part];
        host_preset(t, 0, 0);
        t->p[P_LEVEL] = 104;
        t->p[P_SUS] = 127;
        t->p[P_CHOR] = t->p[P_DLY] = t->p[P_REV] = 90;
        trk_note_on(t, 60, 90);
    }
    for (unsigned block = 0; block < 160; block++) {
        for (unsigned part = 0; part < NPART; part++) {
            for (unsigned j = 0; j < 4; j++)
                memset(bus[j], 0, CTL * sizeof *bus[j]);
            memset(mix_r, 0, sizeof mix_r);
            mix_part(&trk[part], CTL);
            if (block >= 32)
                for (unsigned j = 0; j < 4; j++)
                    for (unsigned i = 0; i < CTL; i++)
                        energy[part][j] += (double)bus[j][i] * bus[j][i];
        }
    }
    for (unsigned j = 0; j < 4; j++) {
        if (!energy[1][j] || energy[1][j] != energy[2][j]) {
            failures++;
            continue;
        }
        double delta = 10 * log10(energy[0][j] / energy[1][j]);
        printf("Bass vs matched untrimmed voice, %s: %.3f dB\n",
               ((const char *[]){"dry", "chorus", "echo", "shimmer"})[j], delta);
        if (fabs(delta + 1.5) > .02)
            failures++;
    }
    static const int levels[] = {1, 72, 127, 0};
    for (unsigned j = 0; j < sizeof levels / sizeof levels[0]; j++) {
        for (unsigned part = 0; part < NPART; part++) {
            track_t *t = &trk[part];
            t->p[P_LEVEL] = levels[j];
            for (unsigned b = 0; b < 64; b++) {
                for (unsigned k = 0; k < 4; k++)
                    memset(bus[k], 0, CTL * sizeof *bus[k]);
                memset(mix_r, 0, sizeof mix_r);
                mix_part(t, CTL);
            }
            double target = LEVEL_Q12[levels[j]] * (part == 0 ? pow(10., -1.5 / 20.) : 1.);
            if (fabs(t->lvl - target) > 1. || t->p[P_LEVEL] != levels[j])
                failures++;
        }
    }
    return failures;
}

int main(void)
{
    const char *name[] = {"dry", "distortion", "chorus", "echo", "shimmer reverb"};
    measurement_t m[5];
    int fails = 0;
    for (int i = 0; i < 5; ++i) {
        play_case(i ? P_DIST + i - 1 : -1);
        m[i] = measure();
        printf("%-15s peak %5d, sustained f/2f/3f %.1f/%.1f/%.1f, stereo %.1f, "
               "early/late tail RMS %.1f/%.1f, tail f/2f %.1f/%.1f\n", name[i],
               m[i].peak, m[i].fundamental, m[i].octave, m[i].third, m[i].side,
               m[i].early, m[i].late, m[i].tail_base, m[i].tail_octave);
        if (m[i].peak >= 32760 || m[i].peak < 500 || m[i].fundamental < 100)
            ++fails;
    }
    if (m[1].third / m[1].fundamental < .04
        || m[1].third / m[1].fundamental < 5 * m[0].third / m[0].fundamental)
        ++fails;
    if (m[2].side < 100 || m[2].side < 10 * (1 + m[0].side))
        ++fails;
    if (m[3].early < 10 * (1 + m[0].early) || m[3].tail_base < 300)
        ++fails;
    if (m[4].early < 10 * (1 + m[0].early) || m[4].late > .05 * m[4].early
        || m[4].tail_octave < 5 * (1 + m[3].tail_octave)
        || m[4].tail_octave / m[4].tail_base < .03)
        ++fails;
    fails += check_drums();
    fails += check_bass_balance();
    printf("Beatbox FX checks: %d failures\n", fails);
    return !!fails;
}
