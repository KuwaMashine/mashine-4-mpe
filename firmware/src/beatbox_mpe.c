/* SPDX-License-Identifier: GPL-3.0-only */
/* Lower-zone member channels 2..16 play the lead. Channel 1 still plays
 * ordinary notes on its prior track; its MPE gestures belong to the lead.
 * The panel and sequence own their untagged notes. In ARP, each sounding
 * step inherits the input finger that supplied it, including octave copies. */
static void beatbox_arp_drop(uint32_t ch)
{
    for (uint32_t i = 0; i < bb_arp_n; i++)
        if (bb_arp_keys[i] == ch) {
            --bb_arp_n;
            for (; i < bb_arp_n; i++) bb_arp_keys[i] = bb_arp_keys[i + 1u];
            break;
        }
    for (uint32_t i = 0; i < 4; i++)
        if (bb_arp_owner[i] == ch) arp_end_slot(&trk[BB_LEAD], i);
}

static void beatbox_arp_add(uint32_t ch)
{
    track_t *t = &trk[BB_LEAD];
    if (!arp_has_keys(t) || (!song.playing && !bb_arp_free)) {
        t->arp_new = 1;
        t->arp_idx = 0xFFFFFFFFu;
    }
    bb_arp_keys[bb_arp_n++] = (uint8_t)ch;
    if (!song.playing && !song.g[G_SYNC]) bb_arp_free = 1;
}

static int beatbox_pitch_down(uint32_t note)
{
    for (uint32_t ch = 1; ch < BB_CHANNELS; ++ch)
        if (bb_touch[ch].down && bb_touch[ch].note == note)
            return 1;
    return 0;
}

static void beatbox_mpe_release(uint32_t ch)
{
    beatbox_touch_t *finger = &bb_touch[ch];
    if (!finger->down)
        return;
    track_t *t = &trk[BB_LEAD];
    uint32_t note = finger->note;
    finger->down = 0;
    if (bb_arp_mode) {
        if (!bb_sustained(ch)) beatbox_arp_drop(ch);
        return;
    }
    bb_member = (uint8_t)ch;
    trk_note_off1(t, note);
    bb_member = 0;
    /* The recorder stores notes by pitch. Close a shared pitch on its last finger. */
    if (!beatbox_pitch_down(note)) {
        if (ft_on && ft_trk == BB_LEAD)
            ft_note_off(note);
        rec_release(t, note);
    }
}

static void beatbox_mpe_press(uint32_t ch, uint32_t note, uint32_t vel)
{
    track_t *t = &trk[BB_LEAD];
    beatbox_mpe_release(ch);
    last_note = (uint8_t)note;
    arm_start(t);
    if (!bb_arp_mode && !beatbox_pitch_down(note)) {
        if (ft_on && ft_trk == BB_LEAD)
            ft_note_on(note, vel);
        if (((song.rec >> BB_LEAD) & 1u) && song.playing)
            rec_note(t, note, vel, 0, 1);
    }
    bb_touch[ch].note = (uint8_t)note;
    bb_touch[ch].velocity = (uint8_t)vel;
    bb_touch[ch].down = 1;
    if (bb_arp_mode) {
        beatbox_arp_drop(ch);                       /* a sustained previous note on this channel */
        beatbox_arp_add(ch);
        return;
    }
    bb_member = (uint8_t)ch;
    trk_note_on1(t, note, vel);
    bb_member = 0;
}

/* ch == 0 applies to the whole zone. Pedal-up only ends released keys for
 * which both pedals are up. Panic also ends any gate left without a finger. */
static void beatbox_mpe_end_voices(uint32_t ch, int panic)
{
    for (uint32_t i = 0; i < NVOICE; ++i) {
        voice_t *v = &trk[BB_LEAD].v[i];
        if (v->member && (!ch || v->member == ch) && v->gate &&
            (panic || (v->sus && !bb_sustained(v->member)))) {
            v->sus = v->gate = 0;
            v->stage = 3;
        }
    }
}

static void beatbox_mpe_forget(uint32_t track)
{
    if (track == BB_LEAD) {
        bb_pedal = 0;
        bb_arp_free = bb_arp_n = 0;
        memset(bb_arp_owner, 0, sizeof bb_arp_owner);
        memset(bb_touch, 0, sizeof bb_touch);
    }
}

static void beatbox_mpe_panic(void)
{
    for (uint32_t ch = 1; ch < BB_CHANNELS; ++ch) {
        beatbox_mpe_release(ch);
        if (bb_arp_mode) beatbox_arp_drop(ch);
    }
    beatbox_mpe_end_voices(0, 1);
    beatbox_mpe_forget(BB_LEAD);
}

/* Run on the audio thread before consuming input. Moving an already-held
 * chord between NOTES and ARP ends its previous gates before arming new ones. */
static void beatbox_mpe_mode_sync(void)
{
    track_t *t = &trk[BB_LEAD];
    int arp = beatbox_mode(t) == BB_ARP;
    if (arp == bb_arp_mode) return;
    arp_end(t);
    bb_arp_free = bb_arp_n = 0;
    if (arp) {
        for (uint32_t ch = 1; ch < BB_CHANNELS; ch++) {
            if (!bb_touch[ch].down) continue;
            uint32_t note = bb_touch[ch].note;
            bb_member = (uint8_t)ch;
            trk_note_off1(t, note);
            bb_member = 0;
            if (ft_on && ft_trk == BB_LEAD) ft_note_off(note);
            rec_release(t, note);
            beatbox_arp_add(ch);
        }
        beatbox_mpe_end_voices(0, 1);
    } else {
        for (uint32_t ch = 1; ch < BB_CHANNELS; ch++) {
            if (!bb_touch[ch].down) continue;
            bb_member = (uint8_t)ch;
            trk_note_on1(t, bb_touch[ch].note, bb_touch[ch].velocity);
            bb_member = 0;
        }
    }
    bb_arp_mode = (uint8_t)arp;
}

static void beatbox_mpe_pedal_up(uint32_t ch)
{
    if (bb_arp_mode)
        for (uint32_t i = bb_arp_n; i-- > 0;) {
            uint32_t owner = bb_arp_keys[i];
            if ((!ch || owner == ch) && !bb_touch[owner].down && !bb_sustained(owner))
                beatbox_arp_drop(owner);
        }
    beatbox_mpe_end_voices(ch, 0);
}

/* Consume every member event, and the manager gestures assigned to the zone.
 * Other channel-1 events keep their ordinary track/drum routing. */
static int beatbox_mpe_event(uint32_t ch, uint32_t st, uint32_t d1, uint32_t d2)
{
    beatbox_touch_t *finger = &bb_touch[ch];
    if (st == 0x80u || (st == 0x90u && !d2)) {
        if (ch && finger->down && finger->note == d1)
            beatbox_mpe_release(ch);
        return ch != 0;
    }
    if (st == 0xB0u && (d1 == 120u || d1 >= 123u)) {
        if (ch) {
            beatbox_mpe_release(ch);
            if (bb_arp_mode) beatbox_arp_drop(ch);
            beatbox_mpe_end_voices(ch, 1);
            memset(finger, 0, sizeof *finger);
        } else {
            beatbox_mpe_panic();
        }
        return ch || d1 == 120u || d1 == 123u;
    }
    if (st == 0xB0u && d1 == 64u) {
        if (!song.g[G_ROUTE] || d2 < 64u) {
            if (ch)
                finger->pedal = d2 >= 64u;
            else
                bb_pedal = d2 >= 64u;
            if (d2 < 64u)
                beatbox_mpe_pedal_up(ch);
        }
        return 1;
    }
    if (st == 0xB0u && d1 == 121u) {
        finger->bend = finger->slide = finger->pressure = 0;
        if (ch)
            finger->pedal = 0;
        else
            bb_pedal = 0;
        beatbox_mpe_pedal_up(ch);
    } else if (song.g[G_ROUTE]) {
        return ch != 0;
    } else if (ch && st == 0x90u) {
        beatbox_mpe_press(ch, d1, d2);
        return 1;
    } else if (st == 0xE0u) {
        finger->bend = (int16_t)((int32_t)((d2 << 7) | d1) - 8192);
    } else if (st == 0xD0u) {
        finger->pressure = (uint8_t)d1;
    } else if (ch && st == 0xB0u && d1 == 74u) {
        finger->slide = (int8_t)((int32_t)d2 - 64);
    } else {
        return ch != 0;
    }
    if (ch && finger->down) {
        for (uint32_t i = 0; i < NVOICE; ++i) {
            voice_t *v = &trk[BB_LEAD].v[i];
            if (v->active && v->gate && !v->sus && v->member == ch && (bb_arp_mode || v->note == finger->note))
                bb_voice_expression(v, (uint8_t)ch);
        }
    }
    return ch || st == 0xE0u || st == 0xD0u;
}
