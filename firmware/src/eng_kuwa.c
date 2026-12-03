/* SPDX-License-Identifier: GPL-3.0-only
 * Fixed-point adaptations of the Kuwa Mashine Attractor and NoteFold voices.
 * Attractor keeps the two-phase feedback oscillator. NoteFold also feeds each
 * lane its pair and the next group's envelope-weighted signal. These compact
 * voicings share the Beatbox envelope/allocator and filter. */

static const char *const KU_RATIO_NAME[] = {"1/2", "1", "3/2", "2", "5/2", "3", "4"};
static const uint16_t KU_RATIO_Q8[] = {128, 256, 384, 512, 640, 768, 1024};

static uint32_t ku_second_inc(uint32_t base, int32_t ratio)
{
    uint32_t inc = (base >> 8) * KU_RATIO_Q8[clamp(ratio, 0, 6)];
    return inc > 0x70000000u ? 0x70000000u : inc;
}

/* The Gen recurrence low-passes modulator B, then soft-clips the carrier
 * plus its own delayed output. A full-scale signal is 32768 here. */
static inline int32_t ku_feedback(uint32_t a, uint32_t b, int32_t chaos,
                                  int32_t rate, int32_t *lag, int32_t last)
{
    int32_t mod = osc_sine(b + ((uint32_t)(last * chaos) << 9));
    *lag += ((mod - *lag) * rate) >> 12;
    return softclip(osc_sine(a + ((uint32_t)(*lag * chaos) << 9))
                    + ((last * chaos * 180) >> 15));
}

static inline int32_t ku_fold(int32_t x, int32_t depth)
{
    /* Triangle-reflect around both rails. Zero depth is exactly linear. */
    int32_t driven = x + ((x * depth * 5) >> 7);
    int32_t y = (int32_t)((uint32_t)(driven + 32768) & 131071u);
    return (y < 65536 ? y : 131071 - y) - 32768;
}

static void ku_note_on(track_t *t, voice_t *v)
{
    (void)t;
    if (!v->env_out) {
        v->ph[0] = v->ph[1] = v->ph[2] = 0;
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = 0;
    }
    v->s[7] = 0; /* a new NoteFold slot has no signal from its old note */
}

static void attractor_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    uint32_t i, a = v->ph[0], b = v->ph[1];
    uint32_t inc = m->inc > 0x33333333u ? 0x33333333u : m->inc;
    uint32_t b_inc = ku_second_inc(inc, t->p[P_E1]);
    int32_t blend = t->p[P_E0], chaos = t->p[P_E2], bite = t->p[P_E6], xmod = t->p[P_E7];
    int32_t fold = clamp(t->p[P_E3] + (m->shape >> 8) - 64, 0, 127);
    int32_t rate = clamp((int32_t)(inc >> 18), 1, 1229);
    int32_t lag = v->s[0], z = v->s[1], lp1 = v->s[2], lp2 = v->s[3];
    tsvf_t filter;
    tsvf_coef(&filter, (t->p[P_E4] << 8) + m->cutoff, t->p[P_E5]);
    for (i = 0; i < n; ++i) {
        a += inc;
        b += b_inc;
        z = ku_feedback(a, b, chaos, rate, &lag, z);
        int32_t other = osc_sine(b + ((uint32_t)(lag * chaos) << 8));
        int32_t carrier = osc_sine(a + ((uint32_t)(z * chaos) << 9)
                                   + ((uint32_t)(other * xmod) << 10));
        int32_t y = carrier + (((other - carrier) * blend) >> 7);
        y = ku_fold(y, fold);
        if (bite)
            y = softclip(y + ((y * bite * 3) >> 7));
        out[i] += voice_amp(tsvf_lp(&filter, y / 2, &lp1, &lp2) * 2, m, i);
    }
    v->ph[0] = a; v->ph[1] = b;
    v->s[0] = lag; v->s[1] = z; v->s[2] = lp1; v->s[3] = lp2;
}

/* The host renders one lane at a time. Read the preceding 32-sample block
 * and write each lane's current block to a separate bank, so results are
 * independent of render order. The 1 KiB fits in the existing per-part arena. */
#define NF_LANES 8u
typedef struct {
    int16_t signal[2][NF_LANES][CTL];
    uint8_t length[2][NF_LANES], write;
} nf_part_t;
_Static_assert(sizeof(nf_part_t) <= PHYS_ARENA, "NoteFold fits the shared arena");

static void nf_block(track_t *t)
{
    nf_part_t *s = eng_arena_of(t, 1);
    uint32_t i;
    if (!s)
        return;
    for (i = 0; i < NF_LANES && i < NVOICE; ++i)
        if (!t->v[i].active || !t->v[i].s[7])
            s->length[s->write][i] = 0;
    s->write ^= 1u;
    memset(s->length[s->write], 0, sizeof s->length[0]);
}

static void nf_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    nf_part_t *s = eng_arena_of(t, 1);
    uint32_t lane = (uint32_t)(v - t->v), i;
    if (!s || lane >= NF_LANES || n > CTL)
        return;
    uint32_t dst = s->write, src = dst ^ 1u, pair = lane ^ 1u, group = (lane + 2u) & 7u;
    uint32_t inc = m->inc > 0x33333333u ? 0x33333333u : m->inc;
    uint32_t b_inc = ku_second_inc(inc, t->p[P_E5]);
    uint32_t a = v->ph[0], b = v->ph[1];
    int32_t energy = 64 + t->p[P_E2] * 2;
    int32_t pair_gain = t->p[P_E0] * energy, group_gain = t->p[P_E1] * energy;
    int32_t xmod = t->p[P_E7];
    int32_t fold = clamp(t->p[P_E3] + (m->shape >> 8) - 64, 0, 127);
    int32_t blend = t->p[P_E4], rate = clamp((int32_t)(inc >> 18), 1, 1229);
    int32_t lag = v->s[0], z = v->s[1], lp1 = v->s[2], lp2 = v->s[3];
    tsvf_t filter;
    tsvf_coef(&filter, (t->p[P_E6] << 8) + m->cutoff, 16);
    /* Fade the solo oscillator across 256 samples when a new neighbour
     * takes over. Its own envelope already fades the new partner in.
     * Reuse B for the timbre mix, and interpolate CC74 fold within blocks. */
    int32_t solo = v->s[7] ? v->s[4] : 256;
    int32_t fold_q8 = v->s[7] ? v->s[5] : fold << 8;
    int32_t df = clamp(((fold << 8) - fold_q8) >> 5, -12, 12);
    for (i = 0; i < n; ++i) {
        int32_t cross = 0;
        unsigned paired = i < s->length[src][pair], grouped = i < s->length[src][group];
        if (paired)
            cross += (s->signal[src][pair][i] * pair_gain) >> 14;
        if (grouped)
            cross += (s->signal[src][group][i] * group_gain) >> 14;
        int32_t other = osc_sine(b);
        if (paired || grouped) solo -= solo > 0;
        else solo += solo < 256;
        cross += (((other * energy) >> 9) * solo) >> 8;
        cross = (cross * xmod) >> 7;
        fold_q8 += df;
        a += inc + (uint32_t)((int32_t)(inc >> 15) * clamp(cross, -26214, 26214));
        b += b_inc;
        z = ku_feedback(a, b, 38, rate, &lag, z);
        int32_t carrier = osc_sine(a + ((uint32_t)z << 12));
        int32_t y = carrier + (((other - carrier) * blend) >> 7);
        int32_t driven = y + (((y * fold_q8) >> 15) * 5);
        y = ku_fold(driven, 0);
        out[i] += voice_amp(tsvf_lp(&filter, y / 2, &lp1, &lp2) * 2, m, i);
        s->signal[dst][lane][i] = (int16_t)mulq15(z, amp_at(m, i));
    }
    v->s[4] = solo; v->s[5] = fold_q8;
    s->length[dst][lane] = (uint8_t)n;
    v->ph[0] = a; v->ph[1] = b;
    v->s[0] = lag; v->s[1] = z; v->s[2] = lp1; v->s[3] = lp2; v->s[7] = 1;
}

static const preset_t ATTRACTOR_PRESETS[] = {
    {"SOFT GLASS", {34, 2, 20, 12, 92, 16, 0, 0}, {4, 58, 96, 53}},
    {"REED BREATH", {51, 1, 62, 14, 85, 25, 10, 8}, {18, 69, 107, 50}},
    {"TORN WIRE", {26, 3, 100, 66, 100, 14, 24, 12}, {2, 57, 78, 45}},
    {"RUBBER BASS", {48, 0, 24, 7, 54, 34, 15, 16}, {1, 49, 70, 31}, .fenv = 18},
    {"TINE KEYS", {43, 5, 17, 5, 97, 8, 0, 22}, {1, 77, 31, 59}},
    {"RIBBON LEAD", {15, 1, 50, 24, 78, 21, 15, 44}, {25, 60, 118, 46}},
    {"OCTAVE BASS", {53, 3, 17, 14, 84, 12, 32, 10}, {0, 36, 101, 20}, FX(0, 0, 0, 0)},
    {"COPPER BELL", {37, 4, 35, 18, 106, 7, 2, 37}, {0, 77, 5, 62}, FX(0, 0, 15, 21)},
    {"GROWL BASS", {20, 3, 70, 32, 75, 24, 65, 26}, {1, 65, 95, 24}, .fenv = 13, FX(0, 0, 0, 0)},
    {"ROUND REED", {66, 5, 28, 6, 69, 32, 12, 9}, {30, 50, 105, 38}, FX(0, 0, 6, 13)},
    {"BOWED WIRE", {21, 2, 82, 30, 87, 23, 16, 25}, {65, 92, 91, 66}, FX(0, 22, 0, 18),
     XP(P_LRATE + 1, 26, P_LD_SHP + 1, 5)},
    {"ROSE KEYS", {22, 3, 16, 2, 80, 9, 5, 10}, {2, 88, 37, 50}, .fenv = 17, FX(0, 13, 0, 8)},
    {"WOOD MALLET", {44, 6, 6, 17, 76, 19, 7, 7}, {0, 63, 14, 34}, .fenv = 12, FX(0, 0, 5, 12)},
    {"FLUTE AIR", {7, 1, 17, 1, 73, 8, 0, 4}, {34, 71, 97, 40}, FX(0, 0, 9, 21),
     XP(P_LRATE + 1, 53, P_LD_AMP + 1, 6)},
    {"BRASS SWELL", {32, 1, 53, 27, 61, 20, 44, 17}, {46, 55, 100, 44}, .fenv = 26, FX(0, 14, 0, 8)},
    {"LUNAR GONG", {51, 4, 78, 44, 90, 13, 0, 72}, {1, 96, 22, 81}, .fenv = 10, FX(0, 0, 17, 34)}
};
static const preset_t NOTEFOLD_PRESETS[] = {
    {"PAIR DRIFT", {36, 15, 46, 18, 25, 2, 88, 43}, {5, 67, 108, 49}},
    {"GROUP HUM", {47, 60, 62, 14, 12, 1, 72, 60}, {15, 72, 114, 60}},
    {"EDGE FOLD", {54, 42, 76, 64, 32, 2, 100, 84}, {2, 55, 92, 38}},
    {"WIRE PLUCK", {57, 7, 38, 25, 55, 4, 105, 41}, {0, 59, 6, 42}},
    {"SLOW AIR PAD", {17, 55, 31, 7, 42, 2, 74, 39}, {88, 86, 108, 85}, FX(0, 18, 0, 11)},
    {"DUET LEAD", {100, 9, 80, 14, 12, 1, 92, 89}, {12, 63, 113, 47}},
    {"PICK BASS", {12, 9, 36, 19, 42, 6, 89, 25}, {0, 80, 64, 20}, FX(0, 0, 0, 0)},
    {"PAPER ORGAN", {9, 7, 18, 4, 56, 5, 87, 12}, {7, 56, 126, 29}, FX(0, 21, 0, 11)},
    {"TAPE BASS", {20, 13, 35, 16, 50, 5, 68, 13}, {2, 67, 95, 23}, .fenv = 9, FX(0, 0, 0, 0)},
    {"KORA PLUCK", {37, 7, 55, 9, 37, 2, 98, 35}, {1, 82, 25, 56}, FX(0, 0, 12, 14)},
    {"CHOIR LOOM", {45, 79, 54, 11, 27, 0, 76, 65}, {72, 91, 103, 78}, FX(0, 20, 0, 32),
     XP(P_LRATE + 1, 21, P_LD_FLT + 1, 7)},
    {"BAMBOO HIT", {12, 8, 85, 31, 19, 1, 82, 51}, {0, 53, 12, 29}, .fenv = 13, FX(0, 0, 0, 9)},
    {"SILK STRING", {64, 24, 47, 22, 8, 3, 89, 52}, {59, 84, 102, 65}, FX(0, 28, 0, 12),
     XP(P_LRATE + 1, 47, P_LD_SHP + 1, 4)},
    {"RELAY CLAV", {11, 25, 38, 38, 61, 3, 86, 23}, {0, 67, 45, 19}, .fenv = 14, FX(0, 0, 0, 0)},
    {"ICE CHIMES", {79, 34, 81, 12, 75, 6, 110, 53}, {1, 88, 19, 68}, FX(0, 0, 21, 28)},
    {"ORBIT PAD", {82, 58, 83, 32, 37, 4, 78, 88}, {81, 88, 103, 85}, FX(0, 20, 17, 25),
     XP(P_LRATE + 1, 16, P_LD_SHP + 1, 11)}
};

#define KU_KNOB(label, def) {label, F_PCT, 0, 127, def, 0, 0}
#define KU_RATIO(def) {"RATIO", F_ENUM, 0, 6, def, KU_RATIO_NAME, 0}
static const engine_t ENG_ATTRACTOR = {
    "ATTRACTOR", {"VOICE", "TONE"},
    {KU_KNOB("MIX", 34), KU_RATIO(2), KU_KNOB("CHAOS", 20), KU_KNOB("FOLD", 12),
     KU_KNOB("TONE", 92), KU_KNOB("RES", 16), KU_KNOB("BITE", 0), KU_KNOB("X-MOD", 0)},
    ATTRACTOR_PRESETS, sizeof ATTRACTOR_PRESETS / sizeof ATTRACTOR_PRESETS[0], 1,
    ku_note_on, attractor_render, 0xFB0B, {P_E0, P_E1, P_E2, P_E3}
};
static const engine_t ENG_NOTEFOLD = {
    "NOTEFOLD", {"NETWORK", "VOICE"},
    {KU_KNOB("PAIR", 36), KU_KNOB("GROUP", 15), KU_KNOB("ENERG", 46), KU_KNOB("FOLD", 18),
     KU_KNOB("MIX", 25), KU_RATIO(2), KU_KNOB("TONE", 88), KU_KNOB("X-MOD", 43)},
    NOTEFOLD_PRESETS, sizeof NOTEFOLD_PRESETS / sizeof NOTEFOLD_PRESETS[0], 1,
    ku_note_on, nf_render, 0x8E5F, {P_E0, P_E1, P_E2, P_E3}, NF_LANES, 0, 0, nf_block
};
#undef KU_KNOB
#undef KU_RATIO
