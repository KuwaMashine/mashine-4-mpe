/* SPDX-License-Identifier: GPL-3.0-only
 * Single-threaded WebAssembly adapter for the Mashine 4 MPE firmware.
 * The audio worklet supplies its own clock and MIDI input, with no peripheral I/O. */
#include <stdint.h>
#include <stddef.h>
#include "felucca_tables.h"
#include "libc.c"
static struct { uint32_t notes, buttons; } fm1_in;
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
#include "core.h"
#include "cpu1.h"
static int cpu1_on(void) { return 0; }
static int cpu1_run(cpu1_job_t fn, uint32_t arg) { (void)fn; (void)arg; return 0; }
static int cpu1_wait(void) { return 0; }
static uint32_t cpu1_ticks(void) { return 0; }
#include "engines.c"
#include "drums.c"
#include "params.c"
#include "voice.c"
#include "slicer.c"
#include "fx.c"
#ifdef MASHINE_PANEL
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#include "usb.c"
#include "midi_uart.c"
#include "arranger.c"
#include "seq.c"
#include "../../web/panel-host.h"
#else
#define MQ 1024u
static uint32_t midi_in_q[MQ], mi_r, mi_w;
static uint8_t midi_in_lost;
static void midi_out_event(uint32_t pkt) { (void)pkt; }
#include "seq.c"
#define PROJ_HOST 1
static uint32_t trk_def_engine(uint32_t k) { return k == 1; }
#include "project.c"
#endif

#define API(name) __attribute__((export_name(name)))
static project_t incoming;
static int32_t output[2*CTL];
static uint32_t fraction;

API("project") void *web_project(void) { return &incoming; }
API("load") int web_load(void) {
    if (!proj_ok(&incoming)) return 0;
    cpu1_units = 0;
    for (unsigned i=0; i<G_COUNT; i++) song.g[i] = GP[i].def;
    song.master_q12 = 4096;
    song.sel = BB_LEAD;
    proj_apply(&incoming,1);
    part_ctl_reset();
    song.g[G_SYNC] = song.g[G_ROUTE] = song.g[G_MIDI] = 0;
    return 1;
}
API("render") int32_t *web_render(void) {
    mix_block(output,CTL);
    fraction += CTL * 1000u;
    fm1_ms += fraction / FS;
    fraction %= FS;
    return output;
}
API("frames") unsigned web_frames(void) { return CTL; }
API("root") unsigned web_root(void) { return beatbox_root(); }
API("scaleMask") unsigned web_scale(void) { return scale_mask(&trk[0]); }
API("midi") void web_midi(unsigned st,unsigned a,unsigned b) {
    if (st<0x80 || st>=0xf0 || a>127 || b>127) return;
    if (mi_w-mi_r>=MQ) { midi_in_lost=1; return; }
    midi_in_q[mi_w++ % MQ]=(st>>4)|(st<<8)|(a<<16)|(b<<24);
}
API("panic") void web_panic(void) {
    mi_r=mi_w;
    beatbox_mpe_panic();
    panic_req |= 1u << BB_LEAD;
}
API("play") void web_play(int running) { transport_req=running ? 1u : 2u; }
API("gate") void web_gate(unsigned lane,int on) {
    if (lane>=NTRK || lane==BB_LEAD) return;
    unsigned bit=1u<<lane;
    if (on) { if (!(beatbox_gates & bit)) trk[lane].seq_abs=SEQ_NONE; beatbox_gates|=bit; }
    else { beatbox_gates &= ~bit; beatbox_reset_req|=bit; }
}
API("tempo") void web_tempo(int bpm) { song.g[G_BPM]=(int16_t)clamp(bpm,40,240); }
API("xmod") void web_xmod(int value) { trk[BB_LEAD].p[P_E7]=(int16_t)clamp(value,0,127); }
API("mode") void web_mode(int arp) { beatbox_set_mode(&trk[BB_LEAD],arp ? BB_ARP : BB_NOTES); }
API("macro") void web_macro(unsigned index,int value) {
    track_t *t=&trk[BB_LEAD];
    if (index<4) {
        const engine_t *engine=ENGINES[t->eng_req];
        unsigned param=engine->macro[index];
        t->p[param]=(int16_t)clamp(value,engine->edit[param-P_E0].min,engine->edit[param-P_E0].max);
    }
}
API("leadValue") int web_lead_value(unsigned index) {
    const track_t *t=&trk[BB_LEAD];
    if (index<4) return t->p[ENGINES[t->eng_req]->macro[index]];
    if (index==4) return t->p[P_E7];
    if (index==5) return t->eng_req*16+t->preset;
    return beatbox_mode(t);
}
API("presetName") const char *web_preset_name(unsigned id) {
    if (id>=16*NENGINES) return "";
    return ENGINES[id/16]->presets[id%16].name;
}
API("preset") void web_preset(unsigned id) {
    if (id>=16*NENGINES) return;
    track_t *t=&trk[BB_LEAD];
    const engine_t *engine=ENGINES[id/16];
    const preset_t *patch=&engine->presets[id%16];
    static const uint8_t fx_defaults[]={0,24,28,36};
    web_panic();
    t->eng_req=id/16;
    t->preset=id%16;
    for (unsigned i=0;i<8;i++) t->p[P_E0+i]=patch->e[i];
    t->p[P_ATK]=patch->env[0]; t->p[P_DEC]=patch->env[1];
    t->p[P_SUS]=patch->env[2]; t->p[P_REL]=preset_release(engine,patch);
    t->p[P_ED_FLT]=patch->fenv; t->p[P_ED_FX]=preset_trim(id/16,id%16);
    t->p[P_VOICE]=patch->mono ? V_LEGATO : V_POLY;
    for (unsigned i=0;i<4;i++)
        t->p[P_DIST+i]=patch->fx[i] ? patch->fx[i]-1 : fx_defaults[i];
    preset_extras(t->p,patch);
    fm6_track_loaded(t);
}
API("step") int web_step(void) { return song.playing ? (int)((clk_beat%4u)*4u + clk_pos/(BEAT_U/4u)) : -1; }
API("pattern") unsigned web_pattern(unsigned lane) {
    if (lane>=NTRK) return 0;
    unsigned mask=0, base=(trk[lane].seq_idx / 16u)*16u;
    if (base>=NSTEP) base=0;
    for (unsigned i=0; i<16; i++) {
        const step_t *s=&trk[lane].step[base+i];
        if (lane==TRK_DRUM ? dstep_mask(&trk[lane].dstep[base+i]) : s->n && s->time==ST_NOTE)
            mask|=1u<<i;
    }
    return mask;
}
