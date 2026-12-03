/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise the physical panel path against the real Beatbox audio clock and 240x240 framebuffer. */
#define UI_PAGES_HARNESS_ONLY 1
#include "ui_pages_test.c"

static void dial(uint32_t role, int32_t direction)
{
    encs[panel.enc[role]] = direction;
    frames(2);
}

static void part_dial(int steps)
{
    press(B_SCL); frames(36);
    dial(EN_ALGO,steps);
    release(B_SCL); frames(4);
    assert(ui.sound_edit==BB_SOUND_SCREEN && ui.layer==LY_PLAY);
}

static int held_pitch(const track_t *t, uint32_t n)
{
    for (unsigned i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate && t->v[i].note == n)
            return 1;
    return 0;
}

static void check_patch_label(const char *name)
{
    /* Compare the right half of the patch row against the native font output. */
    uint16_t shown[24][120];
    for (unsigned y = 0; y < 24; y++)
        memcpy(shown[y], &screen[(51 + y) * 240 + 120], sizeof shown[y]);
    cv_begin(240, 24, C_BLACK);
    cv_text(236 - text_w(&FONT_S, name), 5, &FONT_S, name, TE_G4);
    cv_blit(0, 51);
    for (unsigned y = 0; y < 24; y++)
        assert(!memcmp(shown[y], &screen[(51 + y) * 240 + 120], sizeof shown[y]));
}

static void check_splash_line(unsigned y, const felucca_font_t *font, const char *label, uint16_t color)
{
    int width = text_w(font, label);
    assert(width <= 240);
    cv_begin(240, font->h, C_BLACK);
    cv_text((240 - width) / 2, 0, font, label, color);
    assert(!memcmp(screen + y * 240, cv_px, 240 * font->h * sizeof *cv_px));
}

static void check_splash(void)
{
    sloop_splash();
    check_splash_line(116, &FONT_L, "Mashine 4 MPE", C_WHITE);
    check_splash_line(220, &FONT_S, "based on felucca", RGB(96, 96, 104));
    const char *version = strrchr(FELUCCA_VERSION, ' ');
    if (version && version[1] >= '0' && version[1] <= '9')
        check_splash_line(202, &FONT_S, version + 1, RGB(196, 196, 204));
    for (unsigned track = 0; track < 4; track++) {
        unsigned colored = 0;
        for (unsigned i = 21 * 240; i < 104 * 240; i++)
            if (screen[i] == swap16(TE_COL[track])) colored++;
        assert(colored >= 40);
    }
    ppm("mashine-4-mpe-startup");
}

static void check_glo_mix(void)
{
    const unsigned lanes[] = {TRK_DRUM, 0, 1, BB_LEAD};
    go_home(); frames(8);
    assert(song.playing);
    unsigned tempo=song.g[G_BPM], mask=beatbox_gates, players=beatbox_modes;
    press(B_GLO); frames(32);
    assert(ui.layer==LY_MIX);
    for(unsigned col=0;col<4;col++) {
        unsigned lane=lanes[col], lv[4];
        for(unsigned k=0;k<4;k++)lv[k]=trk_level(k);
        dial(EN_K1+col,-1);
        for(unsigned k=0;k<4;k++)assert(k==lane ? trk_level(k)<lv[k] : trk_level(k)==lv[k]);
        assert(!song.solo && bb_silence(lane)==BB_AUDIBLE);
        key(key_of_white(col)); frames(2);
        assert(bb_silence(lane)==BB_MUTED && (keys_lit() & (1u<<key_of_white(col))));
        key(key_of_white(col)); frames(2);
        key(key_of_white(col+4)); frames(2);
        assert(song.solo==(1u<<lane) && (keys_lit() & (1u<<key_of_white(col+4))));
        for(unsigned k=0;k<4;k++)assert(bb_silence(k)==(k==lane?BB_AUDIBLE:BB_SOLO_OUT));
        key(key_of_white(col+4)); frames(2);
    }
    key(key_of_white(0));key(key_of_white(5));frames(4);
    assert(bb_silence(TRK_DRUM)==BB_MUTED && bb_silence(1)==BB_SOLO_OUT);
    ppm("beatbox-mixer");
    release(B_GLO);frames(50);
    ppm("beatbox-silence");
    press(B_GLO);key(key_of_white(0));key(key_of_white(5));release(B_GLO);frames(6);
    int old=song.g[G_DRLVL];song.g[G_DRLVL]=0;
    assert(bb_silence(TRK_DRUM)==BB_LEVEL_ZERO);song.g[G_DRLVL]=old;
    assert(!song.solo && tempo==song.g[G_BPM] && mask==beatbox_gates && players==beatbox_modes);
    track_t *lead=&trk[BB_LEAD];
    for(int arp=0;arp<2;arp++){
        beatbox_set_mode(lead,arp?BB_ARP:BB_NOTES);frames(20);
        lead->p[P_AHOLD]=1;frames(2);
        beatbox_mpe_event(0,0xb0,64,127); beatbox_mpe_event(2,0xb0,64,127);
        beatbox_mpe_event(1,0x90,60,110);beatbox_mpe_event(2,0x90,67,90);frames(6);
        beatbox_mpe_event(2,0x80,67,0);frames(2);
        assert(bb_touch[1].down && bb_pedal && bb_touch[2].pedal);
        mask=beatbox_gates;players=beatbox_modes;
        unsigned beat=clk_beat, phase=clk_pos;
        press(B_GLO);frames(18);key(key_of_white(11));frames(4);
        assert(!lead->p[P_AHOLD] && !lead->nheld && !bb_pedal && !bb_touch[2].pedal && !bb_touch[1].down);
        for(unsigned v=0;v<NVOICE;v++)assert(!lead->v[v].gate && !lead->v[v].sus && !lead->v[v].pend);
        assert(song.playing && tempo==song.g[G_BPM] && mask==beatbox_gates && players==beatbox_modes);
        assert(clk_beat>beat || (clk_beat==beat && clk_pos>phase));
        if(arp)ppm("beatbox-notes-off");
        release(B_GLO); frames(4);
        beatbox_mpe_event(1,0x90,62,90);frames(4);
        assert(bb_touch[1].down);
        beatbox_mpe_event(1,0x80,62,0);frames(4);
    }
    puts("GLO levels, mute/solo keys and LEDs, silence reasons, Notes Off in Notes/Arp and clock continuity passed.");
}

int main(int argc, char **argv)
{
    unsigned k;
    int16_t old, mix;
    uint32_t beat;
    outdir = argc > 1 ? argv[1] : "build";
    panel = PANEL_DEFAULT;
    layers_init();
    palette_set(4);
    check_splash();
    host_tracks_init();
    for (k = 0; k < NPART; k++) {
        set_engine_of(&trk[k], TRK_DEF[k][0]);
        apply_preset_to(&trk[k], TRK_DEF[k][1]);
        trk[k].engine = trk[k].eng_req;
    }
    beatbox_player_defaults();
    go_home();
    frames(3);
    assert(ui.home && !ui.sound_edit && song.sel == 2);
    dial(EN_K1, 1);
    assert(song.playing && beatbox_running(TDRUM) && !beatbox_running(&trk[0]));
    frames(70);
    beat = clk_beat;
    dial(EN_K1, 1);
    assert(beat && clk_beat >= beat && song.sel == 2);
    dial(EN_K2, 1);
    dial(EN_K3, 1);
    dial(EN_K1, -1);
    assert(!beatbox_running(TDRUM) && beatbox_running(&trk[0]) && beatbox_running(&trk[1]));
    old = trk[2].p[P_E7];
    dial(EN_K4, 8);
    assert(trk[2].p[P_E7] > old && song.sel == 2);
    dial(EN_K1, 1);
    frames(36);
    ppm("beatbox-player");
    tap(B_EDIT);
    part_dial( 1);
    assert(ui.sound_edit == BB_SOUND_SCREEN && is_drum(TSEL));
    frames(18);
    old = TDRUM->p[P_E2];
    dial(EN_K2, 1);
    assert(TDRUM->p[P_E2] > old);
    ppm("beatbox-circuit-edit");
    tap(B_SEQ); frames(18); assert(on_drum_page() && !drum_page);
    old = TDRUM->p[P_E0];
    dial(EN_PRESET, 22); dial(EN_K1, 3); dial(EN_SELECT, 1);
    assert(drum_lane == 7 && TDRUM->p[P_E0] == old && !drum_page);
    ppm("beatbox-drum-grid");
    tap(B_SCL); frames(18);
    assert(ui.sound_edit == BB_SETUP_SCREEN);
    dial(EN_K1, 1); dial(EN_K2, 1); dial(EN_K3, 1);
    assert(beatbox_root() == 1 && beatbox_scale() == 3 && beatbox_mode(TDRUM) == BB_ARP);
    tap(B_HOME); frames(18);
    assert(song.sel == 2 && !ui.sound_edit && beatbox_mode(TDRUM) == BB_ARP);
    tap(B_EDIT); frames(18);
    assert(ui.sound_edit == BB_SOUND_SCREEN && song.sel == TRK_DRUM);
    part_dial( 1);
    assert(song.sel == 0);
    old = trk[0].p[ENGINES[trk[0].eng_req]->macro[0]];
    dial(EN_K1, 1);
    assert(trk[0].p[ENGINES[trk[0].eng_req]->macro[0]] > old);
    tap(B_FX); frames(18);
    assert(ui.sound_edit == BB_FX_SCREEN);
    old = TSEL->p[P_REV]; dial(EN_K4, 1); assert(TSEL->p[P_REV] > old);
    ppm("beatbox-fx");
    dial(EN_ALGO, -1); assert(is_drum(TSEL));
    old = song.g[G_DRDLY]; mix = TDRUM->p[P_DIST];
    int chorus = TDRUM->p[P_CHOR], shimmer = song.g[G_DRREV];
    dial(EN_K3, 1); dial(EN_K1, 1); dial(EN_K2, 1); dial(EN_K4, 1);
    assert(song.g[G_DRDLY] > old && TDRUM->p[P_DIST] > mix);
    assert(TDRUM->p[P_CHOR] > chorus && song.g[G_DRREV] > shimmer);
    tap(B_HOME); tap(B_PLAY); frames(3);
    assert(!song.playing && !ui.sound_edit && song.sel == 2);
    /* PRESETS stays in the live engine. ALGORITHM jumps banks. */
    assert(TSEL->eng_req == 0 && TSEL->preset == 1);
    tap(B_PLAY); frames(4);
    unsigned gates=beatbox_gates, modes=beatbox_modes;
    int lvl=TSEL->p[P_LEVEL];
    dial(EN_PRESET, -1);
    for(unsigned e=0;e<3;e++){
        for(unsigned j=0;j<16;j++){
            assert(song.sel==2 && TSEL->eng_req==e && TSEL->preset==j);
            assert(song.playing && beatbox_gates==gates && beatbox_modes==modes && TSEL->p[P_LEVEL]==lvl);
            dial(EN_PRESET,1);
        }
        assert(TSEL->preset==0 && TSEL->eng_req==e);
        dial(EN_PRESET,-1); assert(TSEL->preset==15);
        dial(EN_ALGO,1);
    }
    assert(TSEL->eng_req==0 && TSEL->preset==0);
    dial(EN_ALGO,-1); assert(TSEL->eng_req==2 && TSEL->preset==0);
    dial(EN_ALGO,-1);
    tap(B_PLAY); frames(4);
    puts("PLAYER all 48 reachable by engine, reverse wrap, level and playing gates preserved.");
    assert(TSEL->eng_req == 1 && TSEL->preset == 0 && TSEL->engine == 1);
    old = TSEL->p[P_E7]; dial(EN_K4, 5);
    assert(TSEL->p[P_E7] > old && !ui.sound_edit && song.sel == 2);
    /* Returning to PLAYER changes the destination of NEW notes. A finger still down
     * retains its original voice on bass until its own note-off. */
    tap(B_EDIT); frames(18); assert(song.sel==2); part_dial(1); /* newly chosen live sound owns EDIT */
    part_dial( 1); assert(song.sel == 0);
    fm1_in.notes |= 1u << 9; frames(4);
    assert(kb_kind[9] == KS_NOTE && kb_trk[9] == 0);
    unsigned key_note = kb_nt[9][0];
    assert(held_pitch(&trk[0], key_note));
    tap(B_HOME); frames(6);
    assert(song.sel == 2 && held_pitch(&trk[0], key_note) && !held_pitch(&trk[2], key_note));
    fm1_in.notes &= ~(1u << 9); frames(4);
    assert(!held_pitch(&trk[0], key_note) && !held_pitch(&trk[2], key_note));
    /* Work through the printed panel controls: the bass was the previous edit target. */
    uint8_t lead_preset = trk[2].preset, chord_preset = trk[1].preset;
    tap(B_EDIT); frames(3);
    assert(ui.sound_edit == BB_SOUND_SCREEN && song.sel == 0);
    assert(trk[0].eng_req == 0 && trk[0].preset == 6); /* OCTAVE BASS */
    dial(EN_ALGO,1); dial(EN_PRESET, 6); assert(trk[0].eng_req == 1 && trk[0].preset == 6);
    dial(EN_PRESET, 1); assert(trk[0].eng_req == 1 && trk[0].preset == 7);
    dial(EN_ALGO,-1); dial(EN_PRESET,7); assert(trk[0].eng_req == 0 && trk[0].preset == 7);
    assert(trk[1].preset == chord_preset && trk[2].preset == lead_preset);
    tap(B_SEQ); frames(4); assert(on_notes_page());
    assert(trk[0].step[ui.cursor].n);
    unsigned note = trk[0].step[ui.cursor].note[ui.note_k];
    dial(EN_K2, 1);
    assert(trk[0].step[ui.cursor].note[ui.note_k] == note + 1u);
    tap(B_HOME); tap(B_EDIT); frames(3);
    assert(song.sel == 0 && ui.sound_edit == BB_SOUND_SCREEN);
    part_dial( -1); assert(is_drum(TSEL));
    tap(B_SEQ); frames(3);
    assert(on_drum_page());
    dial(EN_K1, -64); dial(EN_K2, -64);
    assert(drum_lane == 0 && drum_cursor == 0);
    fm1_in.notes |= 1u << key_of_white(1); frames(3);
    fm1_in.notes &= ~(1u << key_of_white(1)); frames(3);
    assert(drum_cursor == 1 && dstep_has(&TDRUM->dstep[1], 0));
    fm1_in.notes |= 1u << key_of_white(1); frames(3);
    fm1_in.notes &= ~(1u << key_of_white(1)); frames(3);
    assert(!dstep_has(&TDRUM->dstep[1], 0));
    tap(B_HOME); frames(3); assert(!ui.sound_edit && song.sel == 2);
    /* Every factory detent resolves to its displayed name. User slots follow the
     * factory bank. The first sixteen favourites retain their 0.3 indices. */
    tap(B_SCL); assert(is_drum(TSEL)); dial(EN_ALGO,-1); assert(song.sel==2);
    static const char *const expected[] = {
        "SOFT GLASS", "REED BREATH", "TORN WIRE", "PAIR DRIFT", "GROUP HUM", "EDGE FOLD",
        "RUBBER BASS", "TINE KEYS", "RIBBON LEAD", "WIRE PLUCK", "SLOW AIR PAD", "DUET LEAD",
        "OCTAVE BASS", "PICK BASS", "PAPER ORGAN", "COPPER BELL",
        "GROWL BASS", "TAPE BASS", "ROUND REED", "KORA PLUCK", "BOWED WIRE", "CHOIR LOOM",
        "ROSE KEYS", "BAMBOO HIT", "WOOD MALLET", "SILK STRING", "FLUTE AIR", "RELAY CLAV",
        "BRASS SWELL", "ICE CHIMES", "LUNAR GONG", "ORBIT PAD",
        "HANG DING","PAN HALO","SUB FLOOR","PULSE BASS","WORN EP","DUB STAB","THROAT","CINDER",
        "LOW FOG","WET TAPE","STEEL VEIL","GLASS BOW","HOLLOW PIPE","DARK BRASS","FELT TINE","BOWED IRON"
    };
    uint32_t total, start = base_pos(&total);
    assert(NBANK == NELEM(expected) && total >= NBANK && start == 3);
    uint32_t size=0;
    for(unsigned e=0;e<NENGINES;e++) size+=ENGINES[e]->npresets;
    assert(NBANK==size);
    for(unsigned i=0;i<NBANK;i++) {
        assert(bank_pi[i]!=255);
        for(unsigned j=0;j<i;j++)
            assert(BANK[i].e!=BANK[j].e || bank_pi[i]!=bank_pi[j]);
    }
    for (unsigned step = 0; step < start; ++step)
        dial(EN_PRESET, -1);
    for (unsigned index = 0; index < NBANK; ++index) {
        const engine_t *e = ENGINES[TSEL->eng_req];
        const preset_t *pr = &e->presets[TSEL->preset];
        assert(str_eq(pr->name, expected[index]));
        assert(TSEL->p[P_VOICE] == V_POLY && fav_key() == index);
        for (unsigned k = 0; k < 8; ++k) assert(TSEL->p[P_E0+k] == pr->e[k]);
        for (unsigned k = 0; k < 4; ++k) {
            static const uint8_t fx_default[] = {0, 24, 28, 36};
            assert(TSEL->p[P_ATK+k] == pr->env[k]);
            assert(TSEL->p[P_DIST+k] == (pr->fx[k] ? pr->fx[k] - 1 : fx_default[k]));
        }
        assert(TSEL->p[P_ED_FLT] == pr->fenv);
        if (index + 1 < NBANK)
            dial(EN_PRESET, 1);
    }
    dial(EN_ALGO,1); tap(B_HOME);
    /* The DRUMS fader controls the global kit level, leaving melodic song levels intact. */
    tap(B_SCL); frames(3); assert(ui.sound_edit == BB_SETUP_SCREEN);
    assert(is_drum(TSEL) && trk_level(TRK_DRUM) == 60);
    dial(EN_K4, -1); assert(trk_level(TRK_DRUM) < 60);
    dial(EN_ALGO, 1); assert(song.sel == 0 && trk_level(0) == 112);
    dial(EN_K4, 1); assert(trk_level(0) > 112 && trk_level(1) == 82 && trk_level(2) == 92);
    tap(B_HOME); frames(3); assert(song.sel == 2 && !ui.sound_edit);
    tap(B_EDIT); part_dial( 1); part_dial( 1);
    assert(song.sel == 2 && ui.sound_edit == BB_SOUND_SCREEN);
    TSEL->user = 2; /* fixture user slot 2 is named MY PAD */
    static const uint8_t screens[] = {B_HOME, B_EDIT, B_SCL, B_FX};
    for (unsigned i = 0; i < NELEM(screens); i++) {
        tap(screens[i]); frames(8);
        assert(song.sel == 2);
        check_patch_label("MY PAD");
    }
    tap(B_HOME); tap(B_SAVE);
    assert(ui.home && ui.sound_edit == BB_SETS_SCREEN && bb_picker_user);
    tap(B_GLO);
    assert(!ui.home && cur_fam() == FAM_SAVE);
    static const char *const files[] = {"PRESETS", "USER", "TOOLS"};
    for (unsigned i = 0; i < NPAGES; i++)
        assert(PAGES[i].graph != GR_SLOTS && strcmp(PAGES[i].title,"PROJECT"));
    for (unsigned i = 0; i < 2 * NELEM(files); i++) {
        assert(!strcmp(cur_page()->title, files[i % NELEM(files)]));
        tap(B_SAVE);
    }
    for (unsigned i = 1; i < NELEM(files); i++) {
        dial(EN_SELECT, 1);
        assert(!strcmp(cur_page()->title, files[i]));
    }
    dial(EN_SELECT,1); assert(!strcmp(cur_page()->title,"TOOLS"));
    dial(EN_SELECT,-1); assert(cur_page()->graph == GR_USER);
    tap(B_HOME); assert(ui.home && !ui.sound_edit && song.sel == 2);
    /* Shortest route from PLAYER, then every sound on each backing part.
     * Preset and engine changes must never redirect another part or reset timing. */
    assert(!bb_factory_load(0));
    tap(B_PLAY); frames(8);
    unsigned mask=beatbox_gates, players=beatbox_modes;
    assert(text_w(&FONT_S,"HOLD SEL + ALGORITHM > TRACK")<=232);
    assert(text_w(&FONT_S,"RELEASESEL+ALGORITHM>ENGINE")+5*3<=232);
    assert(text_w(&FONT_S,"RELEASESEL+PRESETS>VOICE")+5*3<=232);
    uint16_t blank[15*240] = {0};
    assert(!memcmp(screen+147*240,blank,sizeof blank));
    assert(text_w(&FONT_S,"PRESETS > SOUND")<=128);
    press(B_SCL); frames(65);
    assert(ui.layer==LY_PLAY && ui.sound_edit==BB_HOME_SCREEN);
    assert(screen[130*240]==swap16(TE_COL[BB_LEAD]));
    assert(memcmp(screen+147*240,blank,sizeof blank));
    ppm("beatbox-player-held");
    release(B_SCL); frames(2);
    assert(ui.sound_edit==BB_HOME_SCREEN && !memcmp(screen+147*240,blank,sizeof blank));
    press(B_SCL); frames(65);
    dial(EN_ALGO,-2); frames(8);
    assert(song.sel==0 && screen[130*240]==swap16(TE_COL[0]));
    assert(memcmp(screen+147*240,blank,sizeof blank));
    ppm("beatbox-track-held");
    release(B_SCL); frames(8);
    assert(song.sel==0 && screen[130*240]==0);
    assert(ui.sound_edit==BB_SOUND_SCREEN);
    assert(!memcmp(screen+147*240,blank,sizeof blank));
    ppm("beatbox-track-released");
    puts("Release hint fits and appears only during SEL hold on PLAYER and EDIT.");
    for(unsigned t=0;t<2;t++){
        assert(song.sel==t && ui.sound_edit==BB_SOUND_SCREEN);
        static track_t pre[NTRK]; memcpy(pre,trk,sizeof pre);
        int level=TSEL->p[P_LEVEL];
        for(unsigned s=0;s<3;s++){
            dial(EN_ALGO,1);
            unsigned e=TSEL->eng_req;
            assert(e==(pre[t].eng_req+s+1u)%3u && TSEL->preset==0);
            dial(EN_PRESET,-1); assert(TSEL->preset==15);dial(EN_PRESET,1);
            for(unsigned i=0;i<16;i++){
                assert(song.sel==t && TSEL->eng_req==e && TSEL->preset==i);
                assert(TSEL->p[P_LEVEL]==level && beatbox_gates==mask && beatbox_modes==players && song.playing);
                dial(EN_PRESET,1);
            }
            assert(TSEL->preset==0 && TSEL->eng_req==e);
            tap(B_EDIT); /* repeat in Tone and Envelope banks */
        }
        for(unsigned k=0;k<NTRK;k++){
            if(k!=t){
                assert(!memcmp(pre[k].p,trk[k].p,sizeof pre[k].p));
                assert(pre[k].eng_req==trk[k].eng_req && pre[k].preset==trk[k].preset);
            }
            assert(!memcmp(pre[k].step,trk[k].step,sizeof pre[k].step));
        }
        part_dial(1);
    }
    puts("Bass and chords: all 48, all three edit pages, playback, patterns and part isolation passed.");
    check_glo_mix();
    puts("Beatbox panel, 4 performance controls, player settings, effects and framebuffer PASS");
    return 0;
}
