/* SPDX-License-Identifier: GPL-3.0-only */
/* Follow the 0.4 printed scratch lesson with real panel events, set ROM, NOR, clock and MIDI. */
#include "editor_host.c"
#include <assert.h>

static void wait_frames(unsigned count)
{
    while (count--) ui_frame();
}

static void tap_button(unsigned role)
{
    unsigned bit = 1u << panel.btn[role];
    edges_btn |= bit; fm1_in.buttons |= bit; ui_frame();
    fm1_in.buttons &= ~bit; ui_frame(); ui_frame(); ui_frame();
}

static void turn(unsigned role, int clicks)
{
    if (clicks) {
        encs[panel.enc[role]] = clicks;
        ui_frame();
    }
}

static void play_keys(unsigned bits)
{
    fm1_in.notes = bits; ui_frame(); ui_frame();
    fm1_in.notes = 0; ui_frame(); ui_frame();
}

static void pick_role(unsigned role)
{
    int sound = ui.home && ui.sound_edit==BB_SOUND_SCREEN;
    if (sound) tap_button(B_SCL);
    for (unsigned i = 0; i < NTRK && song.sel != role; i++)
        turn(EN_ALGO, 1);
    assert(song.sel == role);
    if (sound) tap_button(B_EDIT);
}

static void sound_screen(unsigned role, const char *wanted)
{
    tap_button(B_HOME);
    tap_button(B_EDIT);
    assert(ui.sound_edit == BB_SOUND_SCREEN);
    pick_role(role);
    for (unsigned i = 0; i < 64; i++) {
        char label[13];
        trk_short_name(role, label);
        if (!strcmp(label, wanted)) return;
        if (i%16==15) turn(EN_ALGO,1); else turn(EN_PRESET,1);
    }
    assert(!"Could not reach instrument on PRESETS");
}

static void open_picker(unsigned user, unsigned slot)
{
    tap_button(B_HOME); tap_button(B_SCL); tap_button(B_SCL);
    assert(ui.sound_edit == BB_SETS_SCREEN);
    turn(EN_ALGO, user ? 1 : -1);
    turn(EN_SELECT, (int)slot - (int)(user ? bb_user_cursor : bb_factory_cursor));
    assert(bb_picker_user == user && (user ? bb_user_cursor : bb_factory_cursor) == slot);
}

static void cursor_to(unsigned step)
{
    assert(on_notes_page() && step >= 1 && step <= 16);
    for (unsigned i = 0; i < 48 && ui.cursor + 1 != step; i++)
        turn(EN_K1, (ui.cursor + 1 < step) ? 1 : -1);
    assert(ui.cursor + 1 == step);
}

static void drum_line(unsigned lane, const unsigned *positions, unsigned count)
{
    turn(EN_K1, (int)lane - (int)drum_lane);
    assert(drum_lane == lane);
    for (unsigned i = 0; i < count; i++)
        play_keys(1u << key_of_white(positions[i] - 1));
}

static void check_drum_steps(void)
{
    for (unsigned i = 0; i < 16; i++) {
        uint32_t want = (i==0 || i==8) ? 1u : (i==4 || i==12) ? 2u :
                        (i % 4==2) ? 8u : 0;
        if (dstep_mask(&TDRUM->dstep[i]) != want)
            fprintf(stderr, "Drum step %u expected %u, got %u\n", i+1, want, dstep_mask(&TDRUM->dstep[i]));
        assert(dstep_mask(&TDRUM->dstep[i]) == want);
    }
}

static void chord_check(unsigned index, unsigned a, unsigned b, unsigned c)
{
    const step_t *s = &trk[1].step[index];
    assert(s->time == ST_NOTE && s->n == 3 &&
           s->note[0] == a && s->note[1] == b && s->note[2] == c);
}

static unsigned gated_lead_pitches(void)
{
    unsigned notes = 0;
    for (unsigned i = 0; i < NVOICE; i++)
        if (trk[2].v[i].gate && trk[2].v[i].active)
            notes |= 1u << (trk[2].v[i].note % 12);
    return notes;
}

static void check_direct_save(void)
{
    /* Start from the default working jam, retaining both the edit target and the
       clock. Nothing on the destination list is recorded simply by browsing. */
    tap_button(B_PLAY); wait_frames(3); assert(song.playing);
    const unsigned gates = beatbox_gates;
    static project_t before, stored, after;
    proj_capture(&before);
    uint32_t writes = fl_progs, erases = fl_erases;
    tap_button(B_SAVE);
    assert(ui.sound_edit == BB_SETS_SCREEN && bb_picker_user && !bb_picker_error);
    assert(song.playing && !transport_req && song.sel == before.sel && beatbox_gates == gates);
    turn(EN_SELECT,-16);
    for (unsigned i=0; i<16; i++) {
        assert(bb_user_cursor == i && bb_user_state(i) == 0);
        if (i != 15) turn(EN_SELECT,1);
    }
    assert(fl_progs == writes && fl_erases == erases);
    proj_capture(&after); assert(!memcmp(&before,&after,sizeof before));
    tap_button(B_SAVE);                         /* explicit save is refused during play */
    assert(bb_picker_error == 3 && song.playing && bb_user_state(15) == 0);
    assert(fl_progs == writes && fl_erases == erases);
    tap_button(B_PLAY); wait_frames(3); assert(!song.playing);
    tap_button(B_HOME);
    tap_button(B_SAVE);                         /* stopped shortcut is also browse only */
    assert(bb_user_cursor == 15 && bb_user_state(15) == 0 && !bb_picker_confirm);
    tap_button(B_SAVE);
    assert(bb_user_state(15) == 1 && bb_user_read(15,&stored) == 0 && proj_ok(&stored));
    assert(!memcmp(&before,&stored,sizeof before));
    for (unsigned i=0; i<15; i++) assert(bb_user_state(i) == 0);

    tap_button(B_HOME); tap_button(B_GLO); turn(EN_K1,1); tap_button(B_HOME);
    assert(song.g[G_BPM] != stored.g[G_BPM]);
    proj_capture(&after);
    tap_button(B_SAVE); tap_button(B_SAVE);      /* occupied target prompts on the second tap */
    assert(bb_picker_confirm == 1 && !bb_user_read(15,&before) && before.sum == stored.sum);
    tap_button(B_HOME);                         /* cancelling leaves both sets alone */
    assert(!ui.sound_edit && !bb_user_read(15,&before) && before.sum == stored.sum);
    tap_button(B_SAVE); assert(!bb_picker_confirm);
    tap_button(B_SAVE); assert(bb_picker_confirm == 1);
    tap_button(B_SAVE);
    assert(!bb_picker_confirm && !bb_picker_error && !bb_user_read(15,&stored));
    assert(!memcmp(&after,&stored,sizeof after));

    /* The shortcut is consistent on the sound, melodic sequence and drum pages. */
    for (unsigned page=0; page<3; page++) {
        tap_button(B_HOME); tap_button(B_EDIT);
        pick_role(page == 2 ? TRK_DRUM : 0u);
        if (page) tap_button(B_SEQ);
        assert(!page ? ui.sound_edit == BB_SOUND_SCREEN : page==1 ? on_notes_page() : on_drum_page());
        unsigned target=song.sel;
        tap_button(B_SAVE);
        assert(ui.sound_edit == BB_SETS_SCREEN && bb_picker_user &&
               bb_user_cursor == 15 && song.sel == target && !song.playing);
        assert(!bb_user_read(15,&before) && before.sum == stored.sum);
    }
    tap_button(B_HOME); tap_button(B_SAVE); tap_button(B_GLO);
    assert(cur_fam()==FAM_SAVE && cur_page()->graph==GR_BROWSE && song.sel==2);
    turn(EN_SELECT,1); assert(cur_page()->graph==GR_USER);
    unsigned instrument=ui.uslot;
    assert(!up_used(instrument));
    TSEL->p[P_E7]=55;
    turn(EN_K4,1); assert(!up_used(instrument));
    turn(EN_K4,1); assert(up_used(instrument));
    TSEL->p[P_E7]=16;
    turn(EN_K2,1); turn(EN_K2,1); assert(TSEL->p[P_E7]==55);
    tap_button(B_HOME); tap_button(B_SAVE); tap_button(B_GLO);
    assert(cur_page()->graph==GR_USER);            /* remembered instrument page */
    turn(EN_K3,1); turn(EN_K3,1); assert(!up_used(instrument));
    assert(!bb_user_read(15,&before) && before.sum==stored.sum);
    tap_button(B_HOME); tap_button(B_EDIT); pick_role(0); tap_button(B_HOME);
    assert(song.sel==2 && ui.edit_target_valid && ui.edit_target==0);
    tap_button(B_SAVE); tap_button(B_HOME);
    assert(song.sel==2 && ui.edit_target_valid && ui.edit_target==0);
    unsigned bit=1u<<panel.btn[B_SAVE];           /* a hold shows quick actions without opening the short-tap picker */
    edges_btn |= bit; fm1_in.buttons |= bit; wait_frames(TAP_MS/16u+4u);
    assert(bb_quick == Q_CHOOSE && ui.sound_edit != BB_SETS_SCREEN);
    fm1_in.buttons &= ~bit; wait_frames(18);
    assert(ui.sound_edit != BB_SETS_SCREEN);
    puts("PASS: SAVE browses U01-U16 without writing or stopping, confirms U16 overwrite; GLO retains individual instrument save/load, alongside the held SAVE prompt.");
}

static void check_all_set_slots(void)
{
    uint32_t legacy=st_crc32(nor+0x97000,8*4096);
    uint32_t cache=st_crc32(proj_slot,sizeof proj_slot);
    for (unsigned i=0; i<16; i++) {
        song.g[G_BPM]=(int16_t)(95+i);
        tap_button(B_SAVE);
        assert(ui.sound_edit==BB_SETS_SCREEN && bb_picker_user);
        turn(EN_SELECT,(int)i-(int)bb_user_cursor);
        tap_button(B_SAVE);
        if (i==15) {                              /* previous test left U16 occupied */
            assert(bb_picker_confirm==1);
            tap_button(B_SAVE);
        }
        assert(!bb_picker_error && !bb_picker_confirm && bb_user_state(i)==1);
        tap_button(B_HOME);
    }
    for (unsigned i=0; i<16; i++) {
        song.g[G_BPM]=80;
        tap_button(B_SAVE);
        turn(EN_SELECT,(int)i-(int)bb_user_cursor);
        tap_button(B_SCL); wait_frames(2);
        assert(ui.home && !ui.sound_edit && song.g[G_BPM]==(int)(95+i));
        tap_button(B_SAVE); tap_button(B_EDIT); assert(bb_picker_confirm==2);
        tap_button(B_EDIT); assert(!bb_picker_error && bb_user_state(i)==0);
        tap_button(B_HOME);
    }
    assert(st_crc32(nor+0x97000,8*4096)==legacy && st_crc32(proj_slot,sizeof proj_slot)==cache);
    puts("PASS: all sixteen user sets saved, recalled and cleared from the physical panel; original four stored project objects and caches preserved.");
}

int main(void)
{
    harness_init(); beatbox_player_defaults(); go_home(); wait_frames(4);
    check_direct_save();
    check_all_set_slots();
    const unsigned user = 7;                /* U08 is blank on the simulated NOR. */
    open_picker(1, user); assert(bb_user_state(user) == 0);
    tap_button(B_SCL); wait_frames(4);
    assert(ui.home && !ui.sound_edit && song.sel == 2 && bb_user_state(user) == 0);
    for (unsigned i=0; i<NTRK; i++) {
        assert(trk_len(&trk[i]) == 16 && beatbox_mode(&trk[i]) == (i==2 ? BB_NOTES : BB_SEQ));
        for (unsigned s=0; s<16; s++) {
            if (i==TRK_DRUM) assert(!dstep_mask(&trk[i].dstep[s]));
            else assert(!trk[i].step[s].n);
        }
    }
    tap_button(B_GLO); turn(EN_K1,82-song.g[G_BPM]); tap_button(B_HOME); assert(song.g[G_BPM]==82);
    tap_button(B_SCL); turn(EN_K1,4); turn(EN_K2,1); pick_role(TRK_DRUM);
    assert(beatbox_root()==4 && beatbox_scale()==3);
    tap_button(B_HOME); tap_button(B_EDIT); pick_role(TRK_DRUM); tap_button(B_SEQ);
    assert(on_drum_page());
    drum_line(0, (unsigned[]){1,9}, 2); drum_line(1, (unsigned[]){5,13}, 2);
    drum_line(3, (unsigned[]){3,7,11,15}, 4); check_drum_steps();
    tap_button(B_HOME); turn(EN_K1,1); wait_frames(3);
    assert(song.playing && beatbox_running(TDRUM) && !beatbox_running(&trk[0]));
    tap_button(B_PLAY); wait_frames(3); assert(!song.playing);
    sound_screen(0,"TAPE BASS"); tap_button(B_SEQ); assert(on_notes_page());
    /* With the printed FM-1 keys, panel key 11 is E4 and key 18 is B4 at octave zero. */
    tap_button(B_OCTDN); tap_button(B_OCTDN); assert(song.octave==-2);
    cursor_to(1); play_keys(1u<<11); cursor_to(9); play_keys(1u<<11);
    cursor_to(15); play_keys(1u<<18);
    cursor_to(1); turn(EN_K3,3); cursor_to(9); turn(EN_K3,1);
    assert(note_span(&trk[0],0)==4 && note_span(&trk[0],8)==2);
    assert(trk[0].step[0].note[0]==40 && trk[0].step[8].note[0]==40 && trk[0].step[14].note[0]==47);
    tap_button(B_HOME); turn(EN_K1,1); turn(EN_K2,1); wait_frames(3);
    assert(song.playing && beatbox_running(&trk[0]));
    sound_screen(1,"PAPER ORGAN"); tap_button(B_SEQ);
    tap_button(B_OCTUP); tap_button(B_OCTUP); assert(!song.octave);
    cursor_to(3); play_keys((1u<<11)|(1u<<14)|(1u<<18)); chord_check(2,64,67,71);
    cursor_to(11); play_keys((1u<<9)|(1u<<13)|(1u<<16)); chord_check(10,62,66,69);
    tap_button(B_FX);
    int echo = trk[1].p[P_DLY];
    turn(EN_K3,2); assert(trk[1].p[P_DLY] > echo);
    tap_button(B_PLAY); wait_frames(3);
    sound_screen(2,"ROUND REED"); tap_button(B_SCL);
    assert(ui.sound_edit == BB_SETUP_SCREEN && song.sel==2 && beatbox_mode(TSEL)==BB_NOTES);
    tap_button(B_HOME); turn(EN_K1,1); turn(EN_K2,1); turn(EN_K3,1); wait_frames(3);
    assert(song.playing && (beatbox_gates&11u)==11u);
    trs_bytes((uint8_t[]){0x91,64,91,0x92,71,94},6); wait_frames(2);
    assert(gated_lead_pitches()==((1u<<4)|(1u<<11)));
    trs_bytes((uint8_t[]){0x81,64,0,0x82,71,0},6);
    tap_button(B_SCL); pick_role(2); turn(EN_K3,2); tap_button(B_HOME);
    assert(beatbox_mode(&trk[2])==BB_ARP);
    trs_bytes((uint8_t[]){0x91,64,91,0x92,67,85,0x93,71,94},9);
    unsigned heard=0;
    for (unsigned i=0; i<100; i++) { ui_frame(); heard |= gated_lead_pitches(); }
    assert(heard==((1u<<4)|(1u<<7)|(1u<<11)));
    trs_bytes((uint8_t[]){0x81,64,0,0x82,67,0,0x83,71,0},9); wait_frames(3);
    assert(!gated_lead_pitches());
    tap_button(B_PLAY); wait_frames(3);
    open_picker(1,user); tap_button(B_SAVE); assert(bb_user_state(user)==1);
    /* Recall a different firmware factory set, then our saved user project. */
    tap_button(B_HOME); open_picker(0,2); tap_button(B_SCL); wait_frames(4); assert(song.g[G_BPM]==80);
    open_picker(1,user); tap_button(B_SCL); wait_frames(4);
    assert(song.g[G_BPM]==82 && beatbox_root()==4 && beatbox_scale()==3);
    assert(beatbox_mode(&trk[2])==BB_ARP && trk[2].eng_req==0 && trk[2].preset==9);
    assert(note_span(&trk[0],0)==4 && note_span(&trk[0],8)==2 && trk[0].step[14].note[0]==47);
    check_drum_steps(); chord_check(2,64,67,71); chord_check(10,62,66,69);
    tap_button(B_PLAY); wait_frames(3); assert(song.playing);
    puts("PASS: scratch manual from EMPTY user set to Dorian drums/bass/chords, direct and arpeggiated MPE, physical save, factory switch and NOR recall.");
    return 0;
}
