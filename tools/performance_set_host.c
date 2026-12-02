/* Host-only author and audition tool, compiled by build_performance_sets.py.
 * The native project writer, importer, clock, MPE routing and DSP run unchanged. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <assert.h>
#define PROJ_HOST 1
static uint32_t trk_def_engine(uint32_t k) { return k == 1; }
#include "project.c"

static void note_cell(unsigned part, unsigned pos, unsigned length, unsigned vel,
                      unsigned count, const uint8_t *pitches)
{
    track_t *t = &trk[part];
    step_t *s = &t->step[pos - 1];
    assert(pos && length && pos + length - 1 <= trk_len(t));
    assert(s->time == ST_REST && count > 0 && count <= 4);
    s->time = ST_NOTE;
    s->vel = vel;
    s->n = count;
    memcpy(s->note, pitches, count);
    for (unsigned i = 1; i < length; i++) {
        assert(t->step[pos - 1 + i].time == ST_REST);
        t->step[pos - 1 + i].time = ST_TIE;
    }
}

static void patch_by_name(unsigned part, const char *name)
{
    for (unsigned e = 0; e < NENGINES; e++)
        for (unsigned p = 0; p < ENGINES[e]->npresets; p++)
            if (!strcmp(ENGINES[e]->presets[p].name, name)) {
                host_preset(&trk[part], e, p);
                return;
            }
    fprintf(stderr, "Missing native instrument %s\n", name);
    exit(2);
}

#include "performance_scores.h"

static void author(const char *filename, unsigned slot)
{
    project_t project;
    host_tracks_init();
    beatbox_player_defaults();
    beatbox_set_mode(&trk[1], BB_SEQ);
    for (unsigned i = 0; i < NTRK; i++)
        steps_clear(&trk[i]);
    set_score(slot);
    proj_capture(&project);
    assert(proj_ok(&project) && project.sel == 2);
    FILE *f = fopen(filename, "wb");
    assert(f && fwrite(&project, sizeof project, 1, f) == 1 && !fclose(f));
}

static const char *sound_name(unsigned i)
{
    track_t *t = &trk[i];
    const engine_t *e = ENGINES[t->eng_req];
    return e->presets[t->preset].name;
}

static void audition(const char *filename, int solo, unsigned bars)
{
    project_t p, imported, saved;
    FILE *f = fopen(filename, "rb");
    assert(f && fread(&p, sizeof p, 1, f) == 1 && fgetc(f) == EOF && !fclose(f));
    assert(proj_ok(&p) && proj_import(&imported, &p, sizeof p));
    host_tracks_init();
    /* Machine-local settings are intentionally untouched by project recall. Supply the
       captured values, so comparing the entire saved image verifies this round trip. */
    for (unsigned i = 0; i < PROJ_NG; i++)
        song.g[i] = p.g[i];
    proj_apply(&imported, 1);
    song.sel = p.sel;
    proj_capture(&saved);
    assert(!memcmp(&saved, &p, sizeof p));
    assert(song.sel == 2);
    if (solo >= 0)
        for (unsigned i = 0; i < NTRK; i++)
            trk[i].p[P_MUTE] = (i != (unsigned)solo);
    /* Full mix is backing only. For part 4 use three simultaneous member fingers
       to exercise NOTES or ARP at the actual project tempo and mode. */
    unsigned frames = (uint64_t)FS * 60u * 4 * bars / song.g[G_BPM] / CTL;
    unsigned drum_before = drums.age, beat_parts = 0, peak = 0;
    double power = 0;
    int32_t audio[CTL*2];
    transport_req = 1;
    for (unsigned b = 0; b < frames; b++) {
        if (solo == 2 && b == 8) {
            unsigned root = trk[0].p[P_ROOT] + 60;
            for (unsigned i = 0; i < 3; i++) {
                beatbox_mpe_event(i+1, 0x90, beatbox_scale_pitch(root + i*4), 91);
                beatbox_mpe_event(i+1, 0xD0, 72, 0);
            }
        }
        if (solo == 2 && b == frames / 2)
            beatbox_mpe_event(0, 0xB0, 123, 0);
        mix_block(audio, CTL);
        for (unsigned i = 0; i < 2; i++)
            if (trk[i].seq_n) beat_parts |= 1u << i;
        for (unsigned j = 0; j < CTL * 2; j++) {
            unsigned v = (unsigned)abs(audio[j]);
            if (v > peak) peak = v;
            power += (double)audio[j] * audio[j];
        }
    }
    /* A frozen working jam may intentionally mute an accompaniment or use AUTO/ARP. */
    assert(song.playing && peak > 0);
    double rms = 10 * log10(power / ((double)frames * CTL * 2 * 32768 * 32768));
    printf("{\"rms_dbfs\":%.2f,\"peak_dbfs\":%.2f,\"drum_triggers\":%u,\"observed_parts\":%u,"
           "\"bpm\":%d,\"length\":%u,\"lead_mode\":%u,\"sounds\":[\"%s\",\"%s\",\"%s\"],"
           "\"levels\":[%d,%d,%d,%d]}\n",
           rms, 20*log10((double)peak/32768), drums.age-drum_before, beat_parts,
           song.g[G_BPM], trk_len(&trk[0]), (unsigned)beatbox_mode(&trk[2]),
           sound_name(0), sound_name(1), sound_name(2), trk[0].p[P_LEVEL], trk[1].p[P_LEVEL],
           trk[2].p[P_LEVEL], song.g[G_DRLVL]);
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "write"))
        author(argv[2], (unsigned)atoi(argv[3]));
    else if (argc == 5 && !strcmp(argv[1], "render"))
        audition(argv[2], atoi(argv[3]), (unsigned)atoi(argv[4]));
    else
        return 2;
    return 0;
}
