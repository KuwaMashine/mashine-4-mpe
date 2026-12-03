/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by ui_draw.c for the four-track Beatbox. All drawing uses the shared strip canvas. */
static const char *const BB_ROLE[4] = {"BASS", "CHORDS", "MASHINE", "DRUMS"};
static const char *const BB_PLAYER[4] = {"NOTES", "SEQ", "ARP", "AUTO"};
enum { BB_HOME_SCREEN, BB_SOUND_SCREEN, BB_SETUP_SCREEN, BB_FX_SCREEN, BB_SETS_SCREEN };
static uint8_t bb_sound_bank;
static uint8_t bb_picker_down, bb_picker_confirm, bb_picker_error, bb_picker_from_player;
static void bb_picker_clear_prompt(void) { bb_picker_confirm = bb_picker_error = 0; }

UI_SMALL static void beatbox_sets_draw(void)
{
    if (!ui.force) return;
    cv_oy = 0;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    cv_begin(240, 56, C_BLACK);
    cv_text(5, 1, &FONT_S, bb_picker_user ? "USER SETS" : "FACTORY SETS", C_WHITE);
    cv_text(5, 22, &FONT_S, "ALGORITHM", TE_G4);
    cv_text(100, 20, &FONT_S, "LEFT  FACTORY", bb_picker_user ? TE_G4 : C_HI);
    cv_text(100, 37, &FONT_S, "RIGHT USER", bb_picker_user ? C_HI : TE_G4);
    cv_blit(0, 0);
    uint32_t cursor = bb_picker_user ? bb_user_cursor : bb_factory_cursor;
    uint32_t first = (uint32_t)clamp((int32_t)cursor - 2, 0, BB_FACTORY_COUNT - 5);
    for (uint32_t row = 0; row < 5; row++) {
        uint32_t index = first + row, n = index + 1u, chosen = index == cursor;
        char label[4] = {bb_picker_user ? 'U' : 'F', (char)('0' + n / 10u), (char)('0' + n % 10u), 0};
        cv_begin(240, 20, chosen ? TE_G2 : C_BLACK);
        if (chosen) cv_rect(0, 0, 3, 20, C_HI);
        cv_text(7, 2, &FONT_S, label, chosen ? C_HI : TE_G4);
        cv_text(43, 2, &FONT_S, bb_picker_user ? bb_user_title(index) : bb_factory_name(index), chosen ? C_WHITE : TE_G4);
        cv_blit(0, 58 + 20u * row);
    }
    cv_begin(240, 76, C_BLACK);
    cv_text(5, 0, &FONT_S, "SELECT choose     HOME back", TE_G4);
    if (bb_picker_error) {
        const char *message = bb_picker_error == 3 ? "PLAY: stop before writing" :
                              bb_picker_error == 7 ? "Slot unavailable" : "Set operation failed";
        cv_text(5, 26, &FONT_S, message, C_HI);
    } else if (bb_picker_confirm) {
        cv_text(5, 26, &FONT_S, bb_picker_confirm == 1 ? "SAVE again to replace" : "EDIT again to clear", C_HI);
    } else if (bb_picker_user) {
        uint32_t used = bb_user_state(cursor);
        cv_text(5, 24, &FONT_S, used == 1 ? "SEL load     SAVE replace" :
                used == 0 ? "SEL new      SAVE here" : "Slot unavailable", C_WHITE);
        if (used == 1) cv_text(5, 48, &FONT_S, "EDIT clear", TE_G4);
    } else {
        cv_text(5, 26, &FONT_S, "SEL load", C_WHITE);
    }
    cv_text(155, 48, &FONT_S, "GLO files", TE_G4);
    cv_blit(0, 162);
}
static const param_desc_t BB_DRUM[4] = {
    PD("TUNE", F_INT, 0, 127, 64), PD("DECAY", F_INT, 0, 127, 64),
    PD("TONE", F_INT, 0, 127, 64), PD("DRIVE", F_INT, 0, 127, 0)
};

UI_SMALL static void beatbox_open_edit(uint32_t page)
{
    if (page != BB_SETS_SCREEN && ui.home && !ui.sound_edit && ui.edit_target_valid)
        track_select(ui.edit_target);
    if (page == BB_SOUND_SCREEN) {
        bb_sound_bank = ui.home && ui.sound_edit == page && !is_drum(TSEL)
                      ? (uint8_t)((bb_sound_bank + 1u) % 3u) : 0;
    } else bb_sound_bank = 0;
    ui.home = 1;
    ui.sound_edit = (uint8_t)page;
    song.seq_mode = 0;
    ui.hot_t = 0;
    ui.force = 1;
}

static int bb_sound_dials(void)
{
    return ui.home && (ui.sound_edit == BB_HOME_SCREEN || ui.sound_edit == BB_SOUND_SCREEN);
}

UI_SMALL static void bb_part_turn(int32_t delta)
{
    int32_t visual = (int32_t)((song.sel + 1u) % NTRK);
    visual = (visual + delta % NTRK + NTRK) % NTRK;
    bb_sound_bank = 0;
    track_select(((uint32_t)visual + TRK_DRUM) % NTRK);
}

enum { BB_AUDIBLE, BB_MUTED, BB_SOLO_OUT, BB_LEVEL_ZERO };
static const char *const BB_SILENCE[] = {"", "MUTE", "SOLO OUT", "LVL 0"};

static unsigned bb_silence(unsigned lane)
{
    if (trk[lane].p[P_MUTE]) return BB_MUTED;
    if (trk_silent(&trk[lane])) return BB_SOLO_OUT;
    return trk_level(lane) ? BB_AUDIBLE : BB_LEVEL_ZERO;
}

/* The audio thread releases the notes via its normal per-part panic path.
 * Do not stop the clock, reset a sequencer or touch the effects bus. */
UI_SMALL static void bb_notes_off(void)
{
    fm1_irq_off();
    trk[BB_LEAD].p[P_AHOLD] = 0;
    part_ctl[BB_LEAD].sus = 0;
    arp_keep_req &= ~(1u << BB_LEAD);
    panic_req |= 1u << BB_LEAD;
    fm1_irq_on();
    ui_message("MASHINE NOTES OFF");
}

UI_SMALL static void beatbox_track_turn(int32_t delta)
{
    if (bb_sound_dials()) {
        if (is_drum(TSEL)) { ui_message("CIRCUIT 8 ONLY"); return; }
        int next = ((int)TSEL->eng_req + delta % (int)NENGINES + (int)NENGINES) % (int)NENGINES;
        if (next != TSEL->eng_req) {
            set_engine((unsigned)next);
            ui.edit_target = song.sel; ui.edit_target_valid = 1;
            ui.force = 1;
        }
        return;
    }
    bb_part_turn(delta);
}

UI_SMALL static const param_desc_t *beatbox_sound_control(uint32_t k, int16_t **value)
{
    if (is_drum(TSEL)) {
        *value = &TDRUM->p[P_E1 + k];
        return &BB_DRUM[k];
    }
    if (ui.sound_edit == BB_SOUND_SCREEN && bb_sound_bank == 1) {
        *value = &TSEL->p[P_E4 + k];
        return &ENGINES[TSEL->eng_req % NENGINES]->edit[4 + k];
    }
    if (ui.sound_edit == BB_SOUND_SCREEN && bb_sound_bank == 2) {
        *value = &TSEL->p[P_ATK + k];
        return &TP[P_ATK + k];
    }
    return home_param(k, value);
}

UI_SMALL static void beatbox_knob(uint32_t k, int32_t delta)
{
    if (!ui.sound_edit) {
        if (k == 3u) {
            trk[2].p[P_E7] = (int16_t)clamp(trk[2].p[P_E7] + accel(EN_K4, delta, 127), 0, 127);
        } else {
            track_t *lane = &trk[mix_track(k)];
            beatbox_set_running(lane, delta > 0);
        }
        return;
    }
    if (ui.sound_edit == BB_SOUND_SCREEN || ui.sound_edit == BB_FX_SCREEN || k == 3u) {
        int16_t *value;
        const param_desc_t *d;
        if (ui.sound_edit == BB_FX_SCREEN) {
            d = &TP[P_DIST + k], value = &TSEL->p[P_DIST + k];
            if (is_drum(TSEL) && k >= 2u) {
                uint32_t id = k == 2u ? G_DRDLY : G_DRREV;
                d = &GP[id], value = &song.g[id];
            }
        } else if (ui.sound_edit == BB_SOUND_SCREEN)
            d = beatbox_sound_control(k, &value);
        else if (is_drum(TSEL))
            d = &GP[G_DRLVL], value = &song.g[G_DRLVL];
        else
            d = &TP[P_LEVEL], value = &TSEL->p[P_LEVEL];
        *value = (int16_t)clamp(*value + accel(EN_K1 + k, delta, d->names ? 0 : d->max - d->min), d->min, d->max);
        if (ui.sound_edit == BB_SOUND_SCREEN && !is_drum(TSEL))
            ui.lock_par = (uint8_t)(value - TSEL->p);
    } else if (k == 0u) {
        beatbox_set_root(clamp((int32_t)beatbox_root() + delta, 0, 11));
    } else if (k == 1u) {
        beatbox_set_scale(clamp((int32_t)beatbox_scale() + delta, 0, (int32_t)NSCALES - 1));
    } else {
        beatbox_set_mode(TSEL, clamp((int32_t)beatbox_mode(TSEL) + delta, 0, 3));
    }
}

/* A pair of little oscillators pulling on the same spring. Actual voice/hit level
 * opens their mouths; two real engine controls change the spring's lobes and excursion. */
UI_SMALL static void beatbox_creatures(uint32_t energy, uint32_t shape, uint32_t depth, uint16_t colour)
{
    int32_t x, last = 24, open = (int32_t)energy, lift = open / 2;
    cv_begin(102, 52, C_BLACK);
    if (!is_drum(TSEL) && TSEL->eng_req == 2u) {
        /* Resonant rings for the MacroLab pan. */
        for (int r = 23; r > 4; r -= 6) {
            te_disc(52, 26, r, colour);
            te_disc(52, 26, r-1, C_BLACK);
        }
        te_disc(52, 26, 3+lift, colour);
        for (int i = 0; i < 8; ++i) {
            unsigned a = (i*128u + depth*7u) & 1023u;
            te_disc(52 + ((SINE[a]*36)>>15), 26 + ((SINE[(a+256)&1023]*18)>>15),
                    1+((i+(int)shape)%3==0 ? lift : 0), colour);
        }
        cv_blit(134, 76);
        return;
    }
    if (!is_drum(TSEL) && TSEL->eng_req == 1u) {
        /* Two linked strands fold around the held notes. */
        for (x=2; x<100; ++x) {
            unsigned a = (unsigned)x*(12u+shape);
            int y = (SINE[a&1023u]*(int)(5u+energy+depth)) >> 15;
            cv_rect(x,25+y,2,2,colour);
            cv_rect(x,25-y,2,2,C_WHITE);
        }
        cv_blit(134,76);
        return;
    }
    for (x = 22; x <= 79; x++) {
        uint32_t angle = (uint32_t)(x - 22) * (2u + shape) * 1024u / 57u;
        int32_t y = 24 + ((SINE[angle & 1023u] * (int32_t)(2u + depth + energy / 2u)) >> 15);
        cv_line(x - 1, last, x, y, colour);
        last = y;
    }
    for (x = 0; x < 2; x++) {
        int32_t cx = x ? 87 : 14, cy = 23 + (x ? lift : -lift), r = x ? 10 : 12;
        te_disc(cx, cy, r, colour);
        cv_rect(cx - 5, cy - 5, 3, 4, C_BLACK);
        cv_rect(cx + 2, cy - 5, 3, 4, C_BLACK);
        cv_rect(cx - 4, cy + 2, 8, 1 + open, C_BLACK);
        cv_line(cx - 5, cy + r, cx - 9, 44 - lift, colour);
        cv_line(cx + 4, cy + r, cx + 8, 44 + lift, colour);
        cv_rect(cx - 12, 44 - lift, 5, 2, colour);
        cv_rect(cx + 6, 44 + lift, 5, 2, colour);
    }
    cv_blit(134, 76);
}

UI_SMALL static void beatbox_draw(void)
{
    if (ui.sound_edit == BB_SETS_SCREEN) {
        beatbox_sets_draw();
        return;
    }
    static uint32_t header_cache, label_cache, play_cache, art_cache, dials_cache;
    static const char *const setup_label[4] = {"ROOT", "SCALE", "MODE", "LEVEL"};
    static const char *const perform_label[4] = {"DRUMS", "BASS", "CHORDS", "X-MOD"};
    static const char *const fx_label[4] = {"DIST", "CHORUS", "ECHO", "SHIMMER"};
    static const char *const titles[4] = {"PLAYER", "SOUND", "PART", "FX"};
    const uint32_t part = song.sel % NTRK, mode = (uint32_t)beatbox_mode(TSEL) & 3u;
    const uint32_t root = (uint32_t)beatbox_root() % 12u, scale = (uint32_t)beatbox_scale() % NSCALES;
    const int drum = is_drum(TSEL);
    const engine_t *engine = ENGINES[TSEL->eng_req % NENGINES];
    const char *sound = drum ? "CIRCUIT 8" : engine->name;
    char patch_buf[13];
    const char *patch = patch_buf;
    const char *labels[4], *values[4];
    char value_buf[4][16], number[16];
    int32_t ratios[4], sound_ratio[4];
    uint32_t k, sig, energy = 0, hits = 0, matrix = 0, len = trk_len(TSEL);
    uint32_t idx = TSEL->seq_idx < len ? TSEL->seq_idx : 0u;
    if (!ui.sound_edit) {
        /* The lead can stay in NOTES with all backing tracks playing. Follow the global bar. */
        len = 16;
        idx = ((clk_beat & 3u) * 4u + clk_pos / (BEAT_U / 4u)) & 15u;
    }
    uint16_t colour = TE_COL[part];
    cv_oy = 0;
    if (ui.force)
        lcd_fill(0, 0, 240, 240, C_BLACK);
    sig = ((part * 4u + ui.sound_edit) * 2u + !!song.playing) * 512u + (uint32_t)song.g[G_BPM];
    if (drum)
        patch = beatbox_lane_name(drum_lane % 8u);
    else
        trk_short_name(part, patch_buf);
    for (k = 0; k < NTRK; k++)
        sig = sig * 11u + (uint32_t)beatbox_mode(&trk[k]) * 2u + !!beatbox_running(&trk[k]);
    if (ui.force || sig != header_cache) {
        header_cache = sig;
        cv_begin(240, 51, C_BLACK);
        const char *title = titles[ui.sound_edit];
        if (ui.sound_edit == BB_SOUND_SCREEN && !drum)
            title = bb_sound_bank == 2 ? "ENV 3/3" : bb_sound_bank ? "TONE 2/3" : "VOICE 1/3";
        cv_text(4, 1, &FONT_S, title, C_WHITE);
        te_play_icon(95, 2, song.playing);
        cv_text(112, 1, &FONT_S, song.playing ? "PLAY" : "STOP", TE_G4);
        fmt_int(number, song.g[G_BPM]);
        cv_text(166, 1, &FONT_S, number, C_WHITE);
        cv_text(199, 1, &FONT_S, "BPM", TE_G3);
        for (k = 0; k < NTRK; k++) {
            uint32_t t = mix_track(k);
            int32_t mid = 30 + (int32_t)k * 60;
            te_text_c(mid, 18, BB_ROLE[t], part == t ? C_WHITE : TE_G4);
            te_text_c(mid, 32, BB_PLAYER[(uint32_t)beatbox_mode(&trk[t]) & 3u], beatbox_running(&trk[t]) || t == 2u ? TE_COL[t] : TE_G3);
            cv_rect(mid - 26, 48, 52, part == t ? 3 : 1, part == t ? colour : TE_G2);
        }
        cv_blit(0, 0);
    }
    sig = studio_hash(studio_hash(part, sound), patch);
    sig = (sig * 4u + mode) * 12u + root;
    sig = sig * NSCALES + scale;
    if (ui.force || sig != label_cache) {
        label_cache = sig;
        cv_begin(240, 24, C_BLACK);
        cv_text(4, 5, &FONT_S, sound, C_WHITE);
        if (!drum && !TSEL->user && TSEL->preset < engine->npresets) {
            unsigned pos=TSEL->preset+1u;
            char index[] = {(char)('0'+pos/10u),(char)('0'+pos%10u),'/','1','6',0};
            cv_text(78, 5, &FONT_S, index, colour);
        }
        cv_text(236 - text_w(&FONT_S, patch), 5, &FONT_S, patch, TE_G4);
        cv_blit(0, 51);
        cv_begin(132, 54, C_BLACK);
        if (bb_sound_dials()) {
            char key_name[16];
            str_cpy(key_name, N_NOTE[root], sizeof key_name);
            k = str_len(key_name);
            key_name[k++] = ' ';
            str_cpy(key_name + k, N_SCALE[scale], sizeof key_name - k);
            cv_text(3, 0, text_w(&FONT_L,key_name) <= 129 ? &FONT_L : &FONT_S, key_name, colour);
            cv_text(4, 26, &FONT_S, "TAP SEL > PART", TE_G4);
            cv_text(4, 40, &FONT_S, drum ? "PRESETS > VOICE" : "PRESETS > SOUND", C_WHITE);
        } else {
            cv_text(3, 0, &FONT_L, BB_PLAYER[mode], colour);
            k = (uint32_t)cv_text(4, 35, &FONT_S, N_NOTE[root], C_WHITE);
            cv_text((int32_t)k + 7, 35, &FONT_S, N_SCALE[scale], TE_G4);
        }
        cv_blit(0, 76);
    }
    for (k = 0; k < 4u; k++) {
        int16_t *value;
        const param_desc_t *d = beatbox_sound_control(k, &value);
        const char *unit;
        sound_ratio[k] = RATIO(d, *value);
        labels[k] = ui.sound_edit == BB_SOUND_SCREEN ? d->label :
                    ui.sound_edit == BB_FX_SCREEN ? fx_label[k] :
                    ui.sound_edit == BB_SETUP_SCREEN ? setup_label[k] : perform_label[k];
        values[k] = value_buf[k];
        if (ui.sound_edit == BB_SOUND_SCREEN) {
            ratios[k] = sound_ratio[k];
            param_format(d, *value, value_buf[k], &unit);
        } else if (ui.sound_edit == BB_FX_SCREEN) {
            int32_t v = drum && k >= 2u ? song.g[k == 2u ? G_DRDLY : G_DRREV] : TSEL->p[P_DIST + k];
            fmt_int(value_buf[k], v);
            ratios[k] = v * 1000 / 127;
        } else if (!ui.sound_edit) {
            if (k == 3u) {
                int32_t v = trk[2].p[P_E7];
                fmt_int(value_buf[k], v);
                ratios[k] = v * 1000 / 127;
            } else {
                int on = beatbox_running(&trk[mix_track(k)]);
                values[k] = on ? "ON" : "OFF";
                ratios[k] = on ? 1000 : 0;
            }
            unsigned why = bb_silence(mix_track(k));
            if (why && !(k==3 && ui.hot_t && ui.hot_col==3))
                values[k] = BB_SILENCE[why];
        }
    }
    if (ui.sound_edit == BB_SETUP_SCREEN) {
        values[0] = N_NOTE[root]; values[1] = N_SCALE[scale]; values[2] = BB_PLAYER[mode];
        ratios[0] = (int32_t)root * 1000 / 11; ratios[1] = (int32_t)(scale * 1000u / (NSCALES - 1u));
        ratios[2] = (int32_t)mode * 1000 / 3;
        fmt_int(value_buf[3], (int32_t)trk_level(part));
        ratios[3] = (int32_t)trk_level(part) * 1000 / 127;
    }
    if (drum) {
        for (k = 0; k < 8u; k++)
            if (pad_lit[k] > energy)
                energy = pad_lit[k];
    } else {
        for (k = 0; k < NVOICE; k++)
            if (TSEL->v[k].active && TSEL->v[k].env_out > (int32_t)energy)
                energy = (uint32_t)TSEL->v[k].env_out;
        energy = (uint32_t)clamp((int32_t)(energy >> 12), 0, 7);
    }
    {
        uint32_t shape = (uint32_t)clamp(sound_ratio[1] / 165, 0, 6);
        uint32_t depth = !ui.sound_edit ? (uint32_t)clamp(trk[2].p[P_E7] / 14, 0, 9) :
                                         (uint32_t)clamp(sound_ratio[3] / 110, 0, 9);
        sig = ((part * 8u + energy) * 7u + shape) * 10u + depth;
        static uint32_t painted;
        if (ui.sound_edit == BB_SETUP_SCREEN) {
            unsigned why = bb_silence(part);
            sig = (((mode*4u + part)*2u + beatbox_running(TSEL))*2u + !!song.playing)*4u + why;
            if (ui.force || sig != art_cache) {
                art_cache = sig;
                cv_begin(102,52,C_BLACK);
                cv_text(0,1,&FONT_S,
                    mode==BB_ARP ? (drum?"HOLD PADS":"HOLD NOTES") :
                    mode==BB_SEQ ? (drum?"SEQ: GRID":"SEQ: STEPS") :
                    mode==BB_AUTO ? (drum?"AUTO BEAT":"IN KEY") :
                    part==BB_LEAD?"PLAY MPE":"PLAY KEYS",colour);
                cv_text(0,19,&FONT_S,
                    why ? BB_SILENCE[why] : mode==BB_NOTES ? "LIVE" :
                    !beatbox_running(TSEL) ? "PART OFF" :
                    song.playing ? "RUNNING" :
                    mode==BB_ARP && part==BB_LEAD ? "LIVE ARP" : "PRESS PLAY",TE_G4);
                cv_text(0,36,&FONT_S,"K3: MODE",TE_G4);
                cv_blit(134,76);
            }
        } else if (ui.force || (sig != art_cache && fm1_ms - painted >= 80u && song.cpu_q8 < 192u)) {
            art_cache = sig;
            painted = fm1_ms;
            beatbox_creatures(energy, shape, depth, colour);
        }
    }
    /* AUTO is generated as it plays. Only show stored pattern hits in SEQ. */
    for (k = 0; k < 16u; k++) {
        uint32_t n = (idx & ~15u) + k;
        if (n < len) {
            matrix |= 1u << k;
            if (ui.sound_edit && mode == BB_SEQ && trk_step_on(TSEL, n))
                hits |= 1u << k;
        }
    }
    /* Draw instructions separately: transport ticks only repaint the step strip. */
    int guide = bb_sound_dials();
    if (guide) {
        static unsigned hint_cache;
        unsigned held = (fm1_in.buttons >> panel.btn[B_SCL]) & 1u;
        unsigned hint = part * 2u + held;
        if (ui.force || hint_cache != hint) {
            hint_cache = hint;
            cv_begin(240, 32, C_BLACK);
            if (held) cv_rect(0, 0, 240, 15, colour);
            cv_text(4, 1, &FONT_S, "HOLD SEL + ALGORITHM > TRACK", held ? C_BLACK : C_WHITE);
            if (held) {
                /* Fit the full labels using 3 px spaces. cv_begin clears the
                 * entire second line when SEL comes up, without moving STEP. */
                const char *words[] = {"RELEASE", "SEL", "+", drum ? "PRESETS" : "ALGORITHM",
                                       ">", drum ? "VOICE" : "ENGINE"};
                int32_t x = 4;
                for (unsigned j = 0; j < NELEM(words); j++)
                    x = cv_text(x, 17, &FONT_S, words[j], C_WHITE) + 3;
            }
            cv_blit(0, 130);
        }
    }
    sig = (((hits * 65599u + matrix) * 64u + idx) * 2u + !!song.playing);
    if (ui.force || sig != play_cache) {
        play_cache = sig;
        cv_begin(240, guide ? 22 : 54, C_BLACK);
        cv_text(4, guide ? 4 : 1, &FONT_S, "STEP", TE_G3);
        fmt_int(number, song.playing ? (int32_t)idx + 1 : 0);
        cv_text(45, guide ? 4 : 1, &FONT_S, song.playing ? number : "--", C_WHITE);
        if (!guide)
            cv_text(82, 1, &FONT_S, ui.sound_edit == BB_SETUP_SCREEN ? "SEL > SETS" :
                                    "HOME > PLAYER", TE_G4);
        for (k = 0; k < 16u; k++) {
            int32_t x = guide ? 77 + (int32_t)k * 10 : 3 + (int32_t)k * 15;
            int32_t w = guide ? 8 : 11, y = guide ? 4 : 23;
            uint16_t ink = ((matrix >> k) & 1u) ? ((hits >> k) & 1u ? colour : TE_G2) : TE_G1;
            cv_rect(x, y, w, 10, ink);
            if (!(k & 3u)) cv_rect(x, y+12, w, 1, TE_G3);
            if (song.playing && k == (idx & 15u)) cv_rect(x, y-2, w, 3, C_WHITE);
        }
        cv_blit(0, guide ? 162 : 130);
    }
    te_dials(184, labels, values, ratios, part * 2u + ui.sound_edit, &dials_cache);
}
