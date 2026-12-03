/* SPDX-License-Identifier: GPL-3.0-only
 * SAVE is a momentary page. A continuous spin cannot acknowledge its own
 * prompt. Releasing the button always dismisses an uncommitted action. */
UI_SMALL static void bb_init_set(void)
{
    project_new();
    static const uint8_t patch[] = {2, 4, 12}; /* sub, keys, pipe */
    fm1_irq_off();
    for (unsigned i=0; i<NTRK; ++i) {
        track_t *t=&trk[i];
        if (i<NPART) {
            set_engine_of(t, 2);
            apply_preset_to(t, patch[i]);
            t->p[P_E7]=0;
        }
        steps_clear(t);
        t->p[P_AMODE]=t->p[P_AHOLD]=0;
        t->p[P_DIST]=t->p[P_CHOR]=t->p[P_DLY]=t->p[P_REV]=0;
        t->p[P_LEVEL]=i==1 ? 79 : 91;
    }
    TDRUM->p[P_E4]=0;
    song.g[G_BPM]=100; song.g[G_DRLVL]=48;
    song.g[G_DRDLY]=song.g[G_DRREV]=song.g[G_DUCK]=song.g[G_DUST]=0;
    beatbox_modes=0; beatbox_gates=11; beatbox_reset_req=15;
    beatbox_mpe_panic();
    fm1_irq_on();
    bb_active_user=16;
    bb_picker_user=1;
    bb_work_name[0]=0;
    for (unsigned i=0;i<16;i++)
        if (!bb_user_state(i)) { bb_user_cursor=(uint8_t)i; break; }
    go_home();
}

UI_SMALL static int bb_quick_input(void)
{
    static uint32_t start, last;
    static uint8_t captured, initial_state;
    uint32_t button=1u<<panel.btn[B_SAVE];
    int picker = ui.home && ui.sound_edit==BB_SETS_SCREEN;
    if (!(fm1_in.buttons & button)) {
        if (!captured) return 0;
        int tap = bb_quick==Q_IDLE;
        bb_quick=Q_IDLE;
        captured=0;
        ui.force=1;
        if (tap && picker) { bb_picker_down|=2u; return 0; }
        if (tap) layer_tap(LY_SONG);
        return 1;
    }
    if (!captured) {
        if (rec_wait || ft_on || ui.confirm || ui.sheet || on_song_page()) return 0;
        captured=1;
        start=fm1_ms;
    }
    int32_t turn=panel_enc(EN_SELECT);
    for (unsigned k=EN_ALGO;k<NE;k++) panel_enc(k);
    if (fm1_in.buttons & ~button) {
        bb_quick=Q_DONE;
        ui.force=1;
        if (fm1_in.buttons & (1u<<panel.btn[B_PLAY])) transport_req=2;
        return 1;
    }
    if (bb_quick==Q_DONE) return 1;
    if (bb_quick==Q_IDLE && (turn || fm1_ms-start>=400u)) {
        bb_quick=Q_CHOOSE;
        ui.force=1;
    }
    if (!turn) return 1;
    uint32_t gap=fm1_ms-last;
    last=fm1_ms;
    ui.force=1;
    if (song.playing || transport_req) {
        bb_quick=Q_DONE; ui_message("STOP FIRST"); return 1;
    }
    if (bb_quick==Q_CHOOSE) {
        if (turn<0) { bb_quick=Q_INIT; return 1; }
        bb_quick_slot=picker && bb_picker_user ? bb_user_cursor : bb_active_user;
        if (bb_quick_slot>=16)
            for (unsigned i=0;i<16;i++)
                if (!bb_user_state(i)) { bb_quick_slot=(uint8_t)i; break; }
        if (bb_quick_slot>=16 || bb_user_state(bb_quick_slot)>1) {
            bb_quick=Q_DONE; ui_message("CHOOSE USER SLOT"); return 1;
        }
        initial_state=(uint8_t)bb_user_state(bb_quick_slot);
        bb_quick=Q_STORE;
    } else if (turn<0) {
        bb_quick=Q_DONE; ui_message("CANCELLED");
    } else if (gap>=280u) {
        if (bb_quick==Q_INIT) {
            ui.menu=0;
            bb_init_set();
            ui_message("INIT READY");
        } else if (bb_user_state(bb_quick_slot)!=initial_state ||
                   bb_set_save(bb_quick_slot,initial_state,bb_work_name)) {
            ui_message("SAVE FAILED");
        } else {
            ui_message("SET SAVED");
        }
        bb_quick=Q_DONE;
    }
    return 1;
}
