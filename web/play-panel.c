/* SPDX-License-Identifier: GPL-3.0-only
 * Hardware panel, input, flash and musical state in the same instance.
 * No MIDI outputs or physical flash are exposed to this browser. */
#include <stdint.h>
#include "../firmware/hal/fm1_flash_id.h"
#define assert(c) do { if (!(c)) __builtin_trap(); } while (0)
#define FELUCCA_ARRANGER 1
#define FELUCCA_FLASH 1
#define FELUCCA_VERSION "Mashine 4 MPE 0.5.5-lab"
#define MASHINE_PANEL 1
static uint8_t nor[0x100000] __attribute__((aligned(4096)));
#define SMP_USER_XIP(k) ((const uint8_t *)nor + SMP_USER_OFF((uint32_t)(k)))
#define FM6_BANK_XIP(copy) ((const uint8_t *)nor + st_sector(OBJ_FM6BANK, copy) + ST_PAYLOAD_OFF)
#define ST_XIP_PTR(off) ((const uint8_t *)nor + (off))
#include "../site/play/engine.c"

API("flash") void *flash(void) { return nor; }
API("revision") int revision(void) { return fl_progs; }
API("boot") void boot(int saved) {
    if (!saved) memset(nor,255,sizeof nor);
    panel=PANEL_DEFAULT; layers_init(); palette_set(4);
    cpu1_units=0;
    project_new(); persist_boot(); bb_factory_load(0);
    song.master_q12=4096;
    usb.config=1;
}
API("buttons") void buttons(int role,int down) {
    if (role<0 || role>=NB) return;
    uint32_t bit=1u<<panel.btn[role];
    if (down) { edges_btn |= bit & ~fm1_in.buttons; fm1_in.buttons |= bit; }
    else fm1_in.buttons &= ~bit;
    ui_input();
}
API("dial") void dial(int role,int delta) {
    if (role<0 || role>=NE) return;
    encs[panel.enc[role]]=clamp(delta,-127,127);
    ui_input();
}
API("key") void key(unsigned lane,int down) {
    if (lane>=27) return;
    if (down) fm1_in.notes |= 1u<<lane;
    else fm1_in.notes &= ~(1u<<lane);
}
API("poll") void poll_panel(void) { ui_input(); ui_leds(); }
API("draw") uint16_t *draw(void) { ui_draw(); return screen; }
API("factory") int factory(unsigned slot) { return (int)bb_factory_load(slot); }
API("initSet") void init_set(void) { bb_init_set(); }
API("exportSet") void *export_set(void) { proj_capture(&incoming); return &incoming; }
API("importSet") int import_set(void) {
    if (!proj_ok(&incoming)) return 0;
    project_apply(&incoming); go_home(); return 1;
}
API("notesOff") void notes_off(void) { bb_notes_off(); }
API("stopAll") void stop_all(void) {
    fm1_in.notes=fm1_in.buttons=edges_btn=0;
    bb_quick=Q_DONE; bb_quick_input(); bb_quick=Q_IDLE;
    transport_req=2; web_panic(); panic_req=15;
}
API("part") void part(unsigned lane) {
    if (lane>=NTRK) return;
    go_home(); beatbox_open_edit(BB_SETUP_SCREEN); track_select(lane); ui.force=1;
}
API("method") void method(unsigned lane,int value) {
    part(lane); beatbox_set_mode(TSEL,value);
}
API("patch") void patch(unsigned lane,unsigned id) {
    if (lane>=NPART || id>=16*NENGINES) return;
    if (ui.home && !ui.sound_edit && lane==BB_LEAD) {
        ui.edit_target=BB_LEAD; ui.edit_target_valid=1;
    } else { part(lane); beatbox_open_edit(BB_SOUND_SCREEN); }
    if (TSEL->eng_req!=id/16) set_engine(id/16);
    apply_preset(id%16); ui.force=1;
}
API("param") void param(unsigned index,int value) {
    if(index==0) beatbox_set_root(clamp(value,0,11));
    if(index==1) beatbox_set_scale(clamp(value,0,NSCALES-1));
    if(index==2) song.g[G_BPM]=(int16_t)clamp(value,40,240);
    if(index==3 && !is_drum(TSEL)) TSEL->p[P_AHOLD]=!!value;
    ui.force=1;
}
API("field") int field(int i,unsigned lane) {
    track_t *t=&trk[lane%NTRK];
    switch(i) {
    case 0: return song.sel;
    case 1: return beatbox_mode(t);
    case 2: return beatbox_running(t);
    case 3: return t->eng_req*16+t->preset;
    case 4: return beatbox_scale();
    case 5: return song.g[G_BPM];
    case 6: return ui.home ? ui.sound_edit : -1;
    case 7: return bb_sound_bank;
    case 8: return t->p[P_AHOLD];
    case 9: return trk_len(t);
    case 10: return song.playing;
    case 11: return bb_picker_user ? -1 : bb_factory_cursor;
    case 12: return bb_quick;
    case 13: return t->seq_idx;
    case 14: return ui.layer==LY_MIX;
    case 15: return bb_silence(lane%NTRK);
    default: return 0;
    }
}
API("scaleName") const char *scale_name(unsigned i) { return i<NSCALES?N_SCALE[i]:0; }
API("workName") const char *work_name(void) {return bb_work_name;}
API("knobName") const char *knob_name(unsigned k) {
    int16_t *v;
    return beatbox_sound_control(k%4,&v)->label;
}
API("cell") int cell(unsigned part,unsigned x) {
    if (part>=4 || x>=NSTEP) return -1;
    if (part==3) return dstep_mask(&trk[part].dstep[x]);
    step_t *s=&trk[part].step[x];
    if(s->time==ST_TIE) return -2;
    return s->time==ST_NOTE && s->n ? s->note[0]+128*(s->n-1) : -1;
}
API("paint") void paint(unsigned part,unsigned x,int lane,int pitch,int shape) {
    if(part>=4 || x>=trk_len(&trk[part]) || lane<0 || lane>=8) return;
    track_t *t=&trk[part];
    undo_mark(t,(undo_sess+=4u)|3u);
    if(part==3){
        dstep_t *d=&t->dstep[x];
        dstep_set(d,lane,dstep_mask(d)&(1u<<lane)?0:LV_NORM,0);
    } else {
        step_t *s=&t->step[x];
        memset(s,0,sizeof *s);
        s->time=shape==3?ST_TIE:shape==4?ST_REST:ST_NOTE;
        if(s->time==ST_NOTE){
            int root=clamp(pitch,0,120);
            s->vel=84; s->n=shape ? 3 : 1;
            s->note[0]=root;
            if(shape) {s->note[1]=root+(shape==1?3:4);s->note[2]=root+7;}
        }
    }
    beatbox_set_mode(t,BB_SEQ); ui.force=1;
}
