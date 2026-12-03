/* SPDX-License-Identifier: GPL-3.0-only */
/* UI controls and transport for Circuit 8 and three melodic parts. The player uses
 * the existing sequencer clock. AUTO generates transient steps; it never writes over a take. */
enum { BB_NOTES, BB_SEQ, BB_ARP, BB_AUTO };
static uint8_t beatbox_modes, beatbox_gates, beatbox_reset_req;
static uint8_t beatbox_drum_cursor;
static unsigned beatbox_mode(const track_t *t)
{
    return (beatbox_modes >> (2u * trk_index(t))) & 3u;
}
static unsigned beatbox_running(const track_t *t)
{
    return (beatbox_gates >> trk_index(t)) & 1u;
}
static void beatbox_set_running(track_t *t, int on)
{
    uint8_t bit = (uint8_t)(1u << trk_index(t));
    fm1_irq_off();
    if (on && !song.playing && transport_req != 1u && transport_req != 3u) {
        beatbox_gates = beatbox_mode(&trk[2]) == BB_NOTES ? 0 : (1u << 2);
        transport_req = 1;
    }
    if (on) {
        if (!(beatbox_gates & bit)) t->seq_abs = SEQ_NONE;
        beatbox_gates |= bit;
    } else {
        beatbox_gates &= (uint8_t)~bit;
        beatbox_reset_req |= bit;
    }
    fm1_irq_on();
}
static void beatbox_set_mode(track_t *t, int value)
{
    uint32_t ti = trk_index(t), shift = 2u * ti;
    unsigned mode = (unsigned)clamp(value, BB_NOTES, BB_AUTO);
    if (mode == beatbox_mode(t)) return;
    fm1_irq_off();
    beatbox_modes = (uint8_t)((beatbox_modes & ~(3u << shift)) | (mode << shift));
    t->p[P_AHOLD] = 0; /* an arp latch must not become keyboard hold */
    t->p[P_AMODE] = mode == BB_ARP && !is_drum(t) ? 1 : 0;
    if (ti == 2u) { /* the live lane has no backing switch on the Player screen */
        if (mode == BB_NOTES) beatbox_gates &= (uint8_t)~(1u << ti);
        else beatbox_gates |= (uint8_t)(1u << ti);
    }
    beatbox_reset_req |= (uint8_t)(1u << ti);
    fm1_irq_on();
}
static uint32_t beatbox_root(void) { return (uint32_t)trk[0].p[P_ROOT]; }
static uint32_t beatbox_scale(void) { return (uint32_t)trk[0].p[P_SCALE]; }
static void beatbox_set_scale(int value)
{
    for (uint32_t k = 0; k < NTRK; k++)
        trk[k].p[P_SCALE] = (int16_t)clamp(value, 0, NSCALES - 1);
}
static void beatbox_set_root(int value)
{
    int target = clamp(value, 0, 11);
    fm1_irq_off();
    for (uint32_t k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        int delta = target - t->p[P_ROOT];
        if (!is_drum(t) && delta)
            for (uint32_t j = 0; j < NSTEP; j++) {
                step_t *s = &t->step[j];
                for (uint32_t h = 0; h < s->n && h < 4u; h++) {
                    int n = s->note[h] + delta;
                    s->note[h] = (uint8_t)(n < 0 ? n + 12 : n > 127 ? n - 12 : n);
                }
            }
        t->p[P_ROOT] = (int16_t)target;
    }
    fm1_irq_on();
}
static uint32_t beatbox_scale_pitch(uint32_t note)
{
    uint32_t mask = scale_mask(&trk[0]);
    for (uint32_t semis = 0; semis < 12u; semis++) {
        uint32_t up = note + semis, pc = (up + 12u - beatbox_root()) % 12u;
        if (up <= 127u && (mask & (1u << pc))) return up;
        if (note >= semis) {
            uint32_t down = note - semis;
            if (mask & (1u << ((down + 12u - beatbox_root()) % 12u))) return down;
        }
    }
    return note;
}
static uint32_t beatbox_degree(uint32_t base, uint32_t degree)
{
    uint32_t n = base + beatbox_root(), mask = scale_mask(&trk[0]);
    while (degree) {
        n++;
        if (mask & (1u << ((n + 12u - beatbox_root()) % 12u))) degree--;
    }
    return n;
}
static const uint16_t beatbox_pattern[8] = {
    0x0501, 0x1010, 0x1000, 0x5555, 0x4000, 0x0800, 0x0040, 0x8000
};
static void beatbox_make_drums(dstep_t *s, unsigned step, unsigned bar)
{
    memset(s, 0, sizeof *s);
    for (uint32_t lane = 0; lane < 8; lane++)
        if (beatbox_pattern[lane] & (1u << (step & 15u)))
            dstep_set(s, lane, lane == 3u && (step & 2u) ? LV_SOFT : LV_NORM, 0);
    if ((bar & 1u) && step == 7) dstep_set(s, 0, LV_SOFT, 0);
    if ((bar & 3u) == 3 && step == 15) dstep_set(s, 1, LV_SOFT, 0);
}
static void beatbox_make_notes(const track_t *t, step_t *s, uint32_t abs)
{
    static const uint8_t progression[4] = {0,5,3,4};
    uint32_t step = abs & 15u, ti = trk_index(t), root_degree = progression[(abs >> 4) & 3u];
    memset(s, 0, sizeof *s);
    s->time = ST_REST;
    s->vel = 82;
    if (ti == 1u) {
        if (step != 0 && step != 8) {
            s->time = (step & 7u) < 6u ? ST_TIE : ST_REST;
            return;
        }
        s->n = 3; s->vel = 72;
        for (uint32_t i = 0; i < 3; i++) s->note[i] = (uint8_t)beatbox_degree(48, root_degree + i * 2u);
    } else if (ti == 0u) {
        if (!(0x4525u & (1u << step))) return;
        s->n = 1; s->vel = step & 3u ? 74 : 93;
        s->note[0] = (uint8_t)beatbox_degree(36, root_degree + (step == 10u ? 4u : 0u));
    } else {
        static const uint8_t lead_degrees[5] = {4,2,6,4,0};
        if (!(0x4929u & (1u << step))) return;
        s->n = 1;
        s->note[0] = (uint8_t)beatbox_degree(60, root_degree + lead_degrees[(abs / 3u) % 5u]);
    }
    s->time = ST_NOTE;
}
static void beatbox_held_drum_step(track_t *t)
{
    uint32_t held = beatbox_drum_held;
    for (uint32_t k = 0; k < 27; k++)
        if (kb_kind[k] == KS_DRUM && kb_trk[k] == TRK_DRUM)
            held |= 1u << (kb_nt[k][0] & 7u);
    for (uint32_t k = 0; k < 8; k++) {
        uint32_t lane = (beatbox_drum_cursor + k) & 7u;
        if (held & (1u << lane)) {
            beatbox_drum_cursor = (uint8_t)((lane + 1u) & 7u);
            trk_note_on(t, LANE_NOTE[lane], 94);
            seq_out_on(t, LANE_NOTE[lane], 94);
            break;
        }
    }
}
static void beatbox_player_defaults(void)
{
    static const uint8_t start_level[NTRK] = {112, 82, 92, 92}; /* bass, chords, lead, drum track trim */
    beatbox_modes = (uint8_t)(BB_SEQ | (BB_AUTO << 2) | (BB_NOTES << 4) | (BB_SEQ << 6));
    beatbox_gates = (1u << 0) | (1u << 1) | (1u << TRK_DRUM);
    beatbox_reset_req = beatbox_drum_held = beatbox_drum_cursor = 0;
    song.sel = 2;
    song.g[G_BPM] = 106;
    song.g[G_DRCH] = 10;
    song.g[G_DRLVL] = 60;
    TDRUM->p[P_E0] = DRUM_SAMPLED; /* index of the first synthesized kit */
    TDRUM->p[P_E1] = TDRUM->p[P_E2] = TDRUM->p[P_E3] = 64;
    TDRUM->p[P_E4] = 16;
    for (uint32_t k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        steps_clear(t);
        t->p[P_SLEN] = 16; t->p[P_SDIV] = 2; t->p[P_AMODE] = 0;
        t->p[P_ROOT] = 0; t->p[P_SCALE] = 2; t->p[P_QUANT] = 1;
        t->p[P_LEVEL] = start_level[k];
        for (uint32_t i = 0; i < 16; i++) {
            if (is_drum(t)) beatbox_make_drums(&t->dstep[i], i, 0);
            else beatbox_make_notes(t, &t->step[i], i);
        }
    }
}
