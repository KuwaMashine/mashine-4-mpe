/* SPDX-License-Identifier: GPL-3.0-only */
/* Native editor requests and physical panel controls with real NOR/project code. */
#include "editor_host.c"
#include <dirent.h>

static void request(uint8_t cmd, const uint8_t *a, uint32_t n)
{
    uint8_t msg[40] = {ED_HDR0, ED_HDR1, ED_HDR2, 0};
    assert(n + 4u <= sizeof msg);
    msg[3] = cmd;
    if (n) memcpy(msg + 4, a, n);
    usb_sysex(msg, n + 4u);
    assert(rx_n >= 6 && rx_last[4] == cmd && rx_last[rx_n - 1] == 0xF7u);
}

static void tap_button(unsigned b)
{
    uint32_t bit = 1u << panel.btn[b];
    fm1_in.buttons |= bit; edges_btn |= bit; ui_frame();
    fm1_in.buttons &= ~bit; ui_frame();
}
static void dial(unsigned e, int delta)
{
    encs[panel.enc[e]] = delta; ui_frame();
}
static void enter_picker(void)
{
    go_home();
    tap_button(B_SCL); tap_button(B_SCL);
    assert(ui.sound_edit == BB_SETS_SCREEN);
}

static void expect_sets_text(unsigned x, unsigned y, const char *label, uint16_t color)
{
    unsigned width = (unsigned)text_w(&FONT_S, label);
    assert(x + width <= 240 && y + FONT_S.h <= 240);
    cv_begin(width, FONT_S.h, C_BLACK);
    cv_text(0, 0, &FONT_S, label, color);
    for (unsigned row = 0; row < FONT_S.h; row++)
        assert(!memcmp(screen + (y + row) * 240 + x, cv_px + row * width, width * sizeof *cv_px));
}

static void check_bank_directions(unsigned user)
{
    assert(bb_picker_user == user);
    expect_sets_text(5, 22, "ALGORITHM", TE_G4);
    expect_sets_text(100, 20, "LEFT  FACTORY", user ? TE_G4 : C_HI);
    expect_sets_text(100, 37, "RIGHT USER", user ? C_HI : TE_G4);
}

static void screenshot(const char *dir, const char *name)
{
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("P6\n240 240\n255\n", f);
    for (unsigned i = 0; i < 240u * 240u; i++) {
        uint16_t pixel = swap16(screen[i]);
        uint8_t rgb[3] = {(pixel >> 11) * 255u / 31u, ((pixel >> 5) & 63u) * 255u / 63u,
                          (pixel & 31u) * 255u / 31u};
        assert(fwrite(rgb, sizeof rgb, 1, f) == 1);
    }
    assert(!fclose(f));
}

static void fixture(unsigned k, project_t *p)
{
    const char *folder = "assets/beatbox-sets";
    DIR *dir = opendir(folder);
    assert(dir);
    struct dirent *de;
    char prefix[8], path[512];
    snprintf(prefix, sizeof prefix, "%02u-", k + 1);
    int found = 0;
    while ((de = readdir(dir))) {
        if (strncmp(de->d_name, prefix, 3)) continue;
        snprintf(path, sizeof path, "%s/%s", folder, de->d_name);
        FILE *f = fopen(path, "rb");
        assert(f && fread(p, 1, sizeof *p, f) == sizeof *p && fgetc(f) == EOF);
        fclose(f);
        found++;
    }
    closedir(dir);
    assert(found == 1 && proj_ok(p));
}

int main(int argc, char **argv)
{
    const char *out = argc == 2 ? argv[1] : NULL;
    harness_init(); go_home();
    static project_t expected, current, snapshot;
    memset(proj_slot, 0x9d, sizeof proj_slot);
    /* A different owner's occupied legacy projects must never be touched. */
    memset(nor + 0x97000, 0xA7, 8 * 4096);
    unsigned legacy = st_crc32(nor + 0x97000, 8 * 4096), cache = st_crc32(proj_slot, sizeof proj_slot);
    request(ED_FACTORY_LIST, 0, 0);
    assert(rx_last[5] == 16 && rx_last[6] == 0 && rx_last[7] == 16);
    unsigned pos = 8;
    for (unsigned i = 0; i < 16; i++) {
        assert(rx_last[pos++] == i);
        assert(!strcmp((const char *)rx_last + pos, bb_factory_name(i)));
        pos += strlen((const char *)rx_last + pos) + 1;
    }
    assert(pos == rx_n - 1);
    for (unsigned i = 0; i < 16; i++) {
        uint8_t slot = (uint8_t)i;
        fixture(i, &expected);
        request(ED_FACTORY_LOAD, &slot, 1);
        assert(rx_last[6] == 0 && !ui.sound_edit && song.sel == BB_LEAD);
        audio_blocks(1);
        assert(!song.playing);
        proj_capture(&current);
        assert(!memcmp(expected.t, current.t, sizeof current.t));
        assert(!memcmp(expected.rsv, current.rsv, sizeof current.rsv));
        assert(expected.g[G_BPM] == current.g[G_BPM]);
    }
    request(ED_FACTORY_LOAD, (uint8_t[]){16}, 1); assert(rx_last[6] == 1);
    proj_capture(&snapshot);
    enter_picker(); dial(EN_SELECT, -4);
    proj_capture(&current); assert(!memcmp(snapshot.t, current.t, sizeof current.t));
    tap_button(B_HOME); assert(!ui.sound_edit && song.sel == BB_LEAD);
    enter_picker(); dial(EN_SELECT, -20); dial(EN_SELECT, 2);
    check_bank_directions(0);
    screenshot(out, "beatbox-factory-sets");
    dial(EN_SELECT, -2); tap_button(B_SCL);
    fixture(0, &expected); proj_capture(&current);
    assert(!memcmp(expected.t, current.t, sizeof current.t) && ui.home && !ui.sound_edit);

    request(ED_USER_LIST, 0, 0);
    assert(rx_last[5] == 16 && rx_last[7] == 16);
    for (unsigned i = 0; i < 16; i++)
        assert(rx_last[8 + 3*i] == i && !rx_last[9 + 3*i] && !rx_last[10 + 3*i]);
    uint8_t user = 15;
    uint8_t save[] = {15, 0, 'A','C','E',' ','T','E','S','T'};
    request(ED_USER_NEW, &user, 1); assert(rx_last[6] == 0); audio_blocks(1);
    for (unsigned i = 0; i < NTRK; i++)
        for (unsigned j = 0; j < NSTEP; j++) assert(!trk_step_on(&trk[i], j));
    assert(beatbox_mode(&trk[1]) == BB_SEQ && !bb_user_used(user));
    song.g[G_BPM] = 123;
    request(ED_USER_SAVE, save, sizeof save); assert(rx_last[6] == 0);
    request(ED_USER_SAVE, save, sizeof save); assert(rx_last[6] == 5);
    request(ED_USER_NEW, &user, 1); assert(rx_last[6] == 5);
    proj_capture(&expected);
    song.g[G_BPM] = 100;
    request(ED_USER_LOAD, &user, 1); audio_blocks(1);
    assert(rx_last[6] == 0 && song.g[G_BPM] == 123);
    request(ED_USER_LIST, (uint8_t[]){15,1}, 2);
    assert(rx_last[9] == 1 && !strcmp((const char *)rx_last + 10, "ACE TEST"));
    for (unsigned off = 0; off < sizeof expected; off += 256) {
        uint8_t args[] = {15, off & 127, off >> 7, 0, 2}, buf[256];
        request(ED_USER_READ, args, sizeof args);
        assert(rx_last[6] == 0 && ed_unpack7(rx_last + 11, rx_n - 12, buf, 256) == 256);
        assert(!memcmp(buf, (uint8_t *)&expected + off, 256));
    }
    request(ED_USER_CLEAR, (uint8_t[]){15,0}, 2); assert(rx_last[6] == 1 && bb_user_used(user));
    transport_req = 1; audio_blocks(1);
    request(ED_USER_CLEAR, (uint8_t[]){15,85}, 2); assert(rx_last[6] == 3);
    transport_req = 2; audio_blocks(1);
    request(ED_USER_CLEAR, (uint8_t[]){15,85}, 2); assert(!rx_last[6] && !bb_user_used(user));
    /* Real panel save, cancelled overwrite, double-confirm overwrite and clear. */
    enter_picker(); dial(EN_ALGO, 1); dial(EN_SELECT, -20); assert(bb_picker_user && bb_user_cursor == 0);
    check_bank_directions(1);
    screenshot(out, "beatbox-user-sets");
    dial(EN_ALGO, -1); check_bank_directions(0);
    dial(EN_ALGO, 1); check_bank_directions(1);
    tap_button(B_SAVE); assert(bb_user_used(0));
    tap_button(B_SAVE); assert(bb_picker_confirm == 1);
    check_bank_directions(1);
    expect_sets_text(5, 188, "SAVE again to replace", C_HI);
    dial(EN_SELECT, 1); assert(!bb_picker_confirm && !bb_user_used(1));
    dial(EN_SELECT, -1);
    tap_button(B_SAVE); tap_button(B_SAVE); assert(!bb_picker_confirm && bb_user_used(0));
    tap_button(B_EDIT); assert(bb_picker_confirm == 2 && bb_user_used(0));
    check_bank_directions(1);
    expect_sets_text(5, 188, "EDIT again to clear", C_HI);
    tap_button(B_EDIT); assert(!bb_user_used(0));
    tap_button(B_SCL); assert(!ui.sound_edit && !bb_user_used(0));
    /* Retired sample-write endpoints on the candidate regions cannot touch set data. */
    uint32_t bankhash = st_crc32(nor + 0xa0000, 3 * 0x14000);
    for (unsigned k = 0; k < 3; k++) {
        uint8_t a[6] = {k, 0, 4, 0, 0, 5};
        request(ED_SMP_BEGIN, a, 1); assert(rx_last[6] == 7);
        request(ED_SMP_WRITE, a, sizeof a); assert(rx_last[9] == 7);
        request(ED_SMP_END, a, 2); assert(rx_last[6] == 7);
        request(ED_SMP_ERASE, a, 1); assert(rx_last[6] == 7);
    }
    assert(bankhash == st_crc32(nor + 0xa0000, 3 * 0x14000));
    assert(legacy == st_crc32(nor + 0x97000, 8 * 4096) && cache == st_crc32(proj_slot, sizeof proj_slot));
    puts("16 native factory projects, USB list/recall, panel browse/cancel, blank user sets, save/read/load/clear, sample protection and legacy P1-P4 passed.");
    /* Hold SAVE, move, release: nothing destructive. Even a fast
     * second detent in one spin cannot acknowledge an overwrite. */
    go_home(); transport_req=2; audio_blocks(1);
    bb_factory_load(0); audio_blocks(1);
    uint32_t save_bit = 1u << panel.btn[B_SAVE];
    fm1_in.buttons = save_bit; ui_frame(); dial(EN_SELECT, -1);
    assert(bb_quick == Q_INIT);
    fm1_in.buttons = 0; ui_frame(); assert(song.g[G_BPM]==76);
    fm1_in.buttons = save_bit; ui_frame(); dial(EN_SELECT,-1);
    dial(EN_SELECT,1); assert(bb_quick==Q_INIT);
    fm1_ms += 300; dial(EN_SELECT,1); assert(bb_quick==Q_DONE);
    fm1_in.buttons=0; ui_frame();
    assert(beatbox_modes==0 && song.g[G_BPM]==100 && !song.playing);
    for(unsigned t=0;t<NTRK;t++){
        assert(!trk[t].p[P_AMODE] && !trk[t].p[P_REV] && !trk[t].p[P_DIST]);
        for(unsigned j=0;j<NSTEP;j++) assert(!trk_step_on(&trk[t],j));
    }
    assert(!bb_set_save(0,1,"Quick"));
    song.g[G_BPM]=111;
    fm1_in.buttons=save_bit; ui_frame(); dial(EN_SELECT,1);
    assert(bb_quick==Q_STORE && bb_quick_slot==0);
    fm1_ms+=300; dial(EN_SELECT,1);
    fm1_in.buttons=0; ui_frame();
    assert(!bb_user_load(0) && song.g[G_BPM]==111);
    tap_button(B_EDIT); assert(!bb_sound_bank);
    tap_button(B_EDIT); assert(bb_sound_bank==1);
    tap_button(B_EDIT); assert(bb_sound_bank==2);
    tap_button(B_ARP); assert(beatbox_mode(TSEL)==BB_ARP);
    tap_button(B_SEQ); assert(beatbox_mode(TSEL)==BB_SEQ);
    /* Two occupied legacy autosave sectors stay intact. Re-probe the
     * alternative A/B pair like a cold start and recover a working edit. */
    nor[0x9f000u] = 19; nor[0xfe000u] = 64;
    bb_resume_base = 0; bb_store_state[OBJ_AUTOSAVE] = 0;
    assert(bb_resume_storage() && bb_resume_base);
    song.g[G_BPM]=115;
    proj_capture(&snapshot);
    assert(!proj_st_save(OBJ_AUTOSAVE,&snapshot));
    song.g[G_BPM]=63;
    bb_resume_base=0; bb_store_state[OBJ_AUTOSAVE]=0;
    autosave_resume();
    assert(song.g[G_BPM]==115 && nor[0x9f000u]==19 && nor[0xfe000u]==64);
    assert(!bb_user_load(0) && song.g[G_BPM]==111);
    puts("Quick INIT, cancel, spin protection, overwrite, edit banks, ARP and SEQ passed.");
    return 0;
}
