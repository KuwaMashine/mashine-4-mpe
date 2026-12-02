/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercises the actual sequencer, voices, project serializer and Circuit 8 DSP. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <assert.h>
#define PROJ_HOST 1
static uint32_t trk_def_engine(uint32_t k) { return k == 1u; }
#include "../firmware/src/project.c"

static void blocks(uint32_t n)
{
    int32_t out[CTL * 2];
    while (n--) mix_block(out, CTL);
}

static uint32_t drum_fingerprint(unsigned lane)
{
    dsv_t v;
    int32_t out[CTL];
    unsigned long long energy = 0;
    uint32_t hash = 2166136261u;
    rng_state = 0x1234567u;
    ds_on(&v, DS_KITS[0].s, 0, LANE_NOTE[lane], 90);
    for (unsigned b = 0; b < 220; b++) {
        memset(out, 0, sizeof out);
        ds_render(&v, out, CTL);
        for (unsigned i = 0; i < CTL; i++) {
            energy += (unsigned long long)((int64_t)out[i] * out[i]);
            hash = (hash ^ (uint32_t)out[i]) * 16777619u;
        }
    }
    assert(energy > 0);
    return hash;
}

int main(void)
{
    unsigned i, lane, lanes = 0;
    static project_t saved, readback, foreign;
    host_tracks_init();
    for (i = 0; i < NPART; i++) host_preset(&trk[i], i == 1, 0);
    beatbox_player_defaults();
    assert(song.sel == 2 && !song.playing && beatbox_mode(&trk[1]) == BB_AUTO);
    assert(song.g[G_DRLVL] == 60 && trk[0].p[P_LEVEL] == 112 &&
           trk[1].p[P_LEVEL] == 82 && trk[2].p[P_LEVEL] == 92);
    for (i = 0; i < 16; i++) lanes |= dstep_mask(&TDRUM->dstep[i]);
    assert(lanes == 255);
    for (lane = 0; lane < 8; lane++) {
        assert(lane_of_note(LANE_NOTE[lane]) == lane);
        unsigned age = drums.age;
        drum_on(LANE_NOTE[lane], 90);
        assert(drums.age == age + 1);
        for (i = 0; i < NDRUM; i++)
            if (drums.v[i].age == drums.age)
                assert(drums.synth[i] && drums.ds[i].d == &drums.ds[i].circuit);
    }
    uint32_t hashes[8];
    for (lane = 0; lane < 8; lane++) {
        hashes[lane] = drum_fingerprint(lane);
        for (i = 0; i < lane; i++) assert(hashes[i] != hashes[lane]);
    }
    for (unsigned macro = P_E1; macro <= P_E4; macro++) {
        unsigned changes = 0;
        int original = TDRUM->p[macro];
        TDRUM->p[macro] = original > 32 ? 0 : 127;
        for (lane = 0; lane < 8; lane++) changes += drum_fingerprint(lane) != hashes[lane];
        assert(changes);
        TDRUM->p[macro] = original;
    }
    beatbox_set_running(&trk[1], 1);
    beatbox_set_running(&trk[0], 1);
    assert(transport_req == 1 && beatbox_gates == 3);
    blocks(1);
    assert(song.playing && trk[1].seq_n == 3 && trk[0].seq_n && !trk[2].seq_n);
    beatbox_set_running(&trk[1], 0);
    blocks(1);
    assert(!trk[1].seq_n && trk[0].seq_n && beatbox_mode(&trk[1]) == BB_AUTO);
    beatbox_set_running(TDRUM, 1);
    unsigned hit_count = drums.age;
    blocks(1000);
    assert(drums.age > hit_count);
    beatbox_set_mode(&trk[0], BB_ARP);
    input_on(&trk[0], 48, 90);
    input_on(&trk[0], 55, 90);
    blocks(900);
    assert(trk[0].arp_idx > 0 || trk[0].arp_note);
    beatbox_set_running(&trk[0], 0);
    blocks(1);
    assert(!trk[0].arp_note);
    beatbox_set_root(5);
    beatbox_set_scale(5);
    beatbox_set_mode(&trk[2], BB_ARP);
    assert(beatbox_running(&trk[2]));
    arp_add(&trk[2], 58); /* B-flat lies outside the F major pentatonic scale */
    uint32_t list[65], cnt;
    assert(arp_list(&trk[2], list, &cnt) >= 1 && cnt == 1 && list[0] == beatbox_scale_pitch(58) && list[0] != 58);
    beatbox_set_mode(&trk[2], BB_NOTES);
    assert(!beatbox_running(&trk[2]));

    step_t auto_step;
    for (i = 0; i < 64; i++) {
        beatbox_make_notes(&trk[1], &auto_step, i);
        for (unsigned j = 0; j < auto_step.n; j++) {
            assert(beatbox_scale_pitch(auto_step.note[j]) == auto_step.note[j]);
            assert(SCALE_MASK[5] & (1u << ((auto_step.note[j] + 12 - 5) % 12)));
        }
    }
    beatbox_set_running(&trk[1], 1);
    TDRUM->p[P_E1] = 127; TDRUM->p[P_E2] = 0; TDRUM->p[P_E3] = 91; TDRUM->p[P_E4] = 103;
    proj_capture(&saved);
    assert(proj_import(&readback, &saved, sizeof saved));
    foreign = saved; foreign.magic = 0x46554e35; foreign.sum = proj_sum(&foreign);
    assert(!proj_import(&readback, &foreign, sizeof foreign));
    beatbox_player_defaults();
    proj_apply(&saved, 1);
    assert(beatbox_root() == 5 && beatbox_scale() == 5 && beatbox_mode(&trk[0]) == BB_ARP && !beatbox_running(&trk[0]));
    assert(beatbox_running(&trk[1]) && beatbox_running(TDRUM) && TDRUM->p[P_E1] == 127 && TDRUM->p[P_E2] == 0 && TDRUM->p[P_E3] == 91 && TDRUM->p[P_E4] == 103);
    puts("PASS: eight synthesized drum voices, 16-step editable kit pattern, isolated backing switches, chord generator and arp, shared scale, Beatbox song recall and foreign project rejection.");
    return 0;
}
