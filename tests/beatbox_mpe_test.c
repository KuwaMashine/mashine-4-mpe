/* SPDX-License-Identifier: GPL-3.0-only */
/* USB endpoint packets and the DIN UART byte parser both reach the real event and voice engine. */
#define main hostsim_main
#include "hostsim.c"
#undef main

enum { LEAD = 2 };
static unsigned failures;
static int use_din;

static void expect(int ok, const char *what)
{
    if (!ok) {
        printf("  FAIL %s\n", what);
        failures++;
    }
}

static void block(void)
{
    int32_t out[CTL * 2];
    mix_block(out, CTL);
}

static void packet(unsigned status, unsigned a, unsigned b)
{
    if (use_din) {
        um_byte(status);
        um_byte(a);
        if (um_len(status) == 2)
            um_byte(b);
    } else {
        uint8_t bytes[] = {(uint8_t)(status >> 4), (uint8_t)status, (uint8_t)a, (uint8_t)b};
        expect(ep1_take(bytes, sizeof bytes), "USB endpoint accepted a packet");
    }
    block();
}

static voice_t *held(unsigned part, unsigned member, unsigned note)
{
    for (unsigned i = 0; i < NVOICE; i++) {
        voice_t *v = &trk[part].v[i];
        if (v->active && v->gate && v->member == member && v->note == note)
            return v;
    }
    return NULL;
}

static unsigned gates(unsigned part)
{
    unsigned n = 0;
    for (unsigned i = 0; i < NVOICE; i++)
        n += !!(trk[part].v[i].active && trk[part].v[i].gate);
    return n;
}

static void fresh(void)
{
    host_tracks_init();
    for (unsigned i = 0; i < NPART; i++) {
        host_preset(&trk[i], i == 1 ? 1 : 0, 0);
        trk[i].p[P_VOICE] = V_POLY;
    }
    beatbox_player_defaults();
    block();
}

static void all_channels(void)
{
    for (unsigned member = 1; member < 16; member++) {
        unsigned note = 43 + member;
        packet(0x90 | member, note, 89);
        voice_t *v = held(LEAD, member, note);
        if (!v) {
            printf("  FAIL channel %u note-on did not reach a tagged lead voice\n", member + 1);
            failures++;
        }
        packet(0xE0 | member, 0, 68);
        packet(0xD0 | member, 96, 0);
        packet(0xB0 | member, 74, 100);
        if (v)
            expect(v->member_bend == 512 && v->member_pressure == 96 && v->member_slide == 36,
                   "member pitch, pressure and slide reach its own voice");
        if (use_din && member == 15) {
            /* Running-status note-on with velocity zero; F8 may occur between its data bytes. */
            um_byte(0x9F); um_byte(note); um_byte(30); block();
            um_byte(note); um_byte(0xF8); um_byte(0); block();
        } else {
            packet((member & 1 ? 0x80 : 0x90) | member, note, 0);
        }
        expect(!gates(LEAD), "explicit note-off / zero-velocity note-on releases the live gate");
    }
    expect(!gates(0) && !gates(1) && !beatbox_drum_held, "MPE leaves backing parts alone");
}

static void drum_edit(void)
{
    song.sel = TRK_DRUM;
    packet(0x99, 36, 100);  /* Human channel 10, conventionally drums on non-MPE instruments. */
    expect(held(LEAD, 9, 36) && !beatbox_drum_held && !drums.hits, "channel 10 plays lead during drum edit");
    packet(0x91, 65, 80);
    expect(held(LEAD, 1, 65) && !beatbox_drum_held && !drums.hits, "lower member also stays on lead in drum edit");
    song.sel = 0;
    packet(0x89, 36, 0); packet(0x81, 65, 0);
    expect(!gates(LEAD), "changing edit track before liftoff preserves note ownership");
    packet(0x90, 40, 88);
    expect(held(0, 0, 40) != NULL, "ordinary channel 1 note still reaches bass");
    packet(0xE0, 0, 65); packet(0xD0, 76, 0); packet(0xB0, 64, 127);
    expect(bb_touch[0].bend == 128 && bb_touch[0].pressure == 76 && bb_pedal &&
           !part_ctl[0].bend && !part_ctl[0].at && !part_ctl[0].sus,
           "manager bend, pressure and pedal apply to lead independently of channel 1 bass notes");
    packet(0x80, 40, 0);
    expect(!gates(0), "ordinary channel 1 note releases bass even with the lead manager pedal down");
}

static void equal_and_reuse(void)
{
    song.sel = 1;
    packet(0x91, 60, 90); packet(0x9F, 60, 91);
    voice_t *a = held(LEAD, 1, 60), *b = held(LEAD, 15, 60);
    expect(a && b && a != b, "same pitch on two member channels has separate gates");
    if (!a || !b) return;
    packet(0xE1, 0, 68); packet(0xD1, 95, 0); packet(0xB1, 74, 100);
    expect(a->member_bend == 512 && a->member_pressure == 95 && a->member_slide == 36 &&
           !b->member_bend && !b->member_pressure && !b->member_slide, "expression isolated for coincident pitches");
    trk_note_on1(&trk[LEAD], 60, 70);  /* Sequencer / panel voice on the exact same pitch. */
    trk_note_off1(&trk[LEAD], 60);
    expect(!held(LEAD, 0, 60) && a->gate && b->gate, "ending internal gate leaves both member voices intact");
    packet(0x91, 67, 90);             /* A member is reassigned before its old NoteOff arrives. */
    packet(0x81, 60, 0);
    expect(!held(LEAD, 1, 60) && held(LEAD, 1, 67) && held(LEAD, 15, 60),
           "late note-off for reused channel cannot kill replacement or other finger");
    packet(0x9F, 60, 0);
    expect(held(LEAD, 1, 67) && !held(LEAD, 15, 60), "last matching finger releases independently");
    trk_note_on1(&trk[LEAD], 67, 80);
    packet(0x81, 67, 0);
    expect(held(LEAD, 0, 67) && !held(LEAD, 1, 67), "ending member gate leaves same-pitch backing gate intact");
    trk_note_off1(&trk[LEAD], 67);
    expect(!gates(LEAD), "reassignment finishes with no lead gate");
}

static void pedal_and_panic(void)
{
    packet(0x91, 59, 90); packet(0x92, 62, 92);
    packet(0xB0, 64, 127); packet(0x81, 59, 0);
    voice_t *s = held(LEAD, 1, 59);
    expect(s && s->sus, "manager pedal holds the released member");
    packet(0xB1, 120, 0);
    expect(!held(LEAD, 1, 59) && held(LEAD, 2, 62), "member All Sound Off clears only its sustained note");
    packet(0x82, 62, 0); packet(0xB0, 64, 0);
    expect(!gates(LEAD), "pedal up releases remaining sustained member");
    packet(0x91, 60, 90); packet(0x92, 62, 90);
    packet(0xB1, 64, 127); packet(0xB0, 64, 127);
    packet(0x81, 60, 0); packet(0x82, 62, 0); packet(0xB0, 64, 0);
    expect(held(LEAD, 1, 60) && !held(LEAD, 2, 62), "member pedal is independent after manager pedal rises");
    packet(0xB1, 64, 0);
    expect(!gates(LEAD), "releasing the final member pedal ends its sustained note");
    for (unsigned cc = 120; cc <= 123; cc += 3) {
        packet(0x91, 60, 90); packet(0x9F, 60, 90);
        packet(0xB0, 64, 127); packet(0x81, 60, 0);
        packet(0xB0, cc, 0);
        expect(!gates(LEAD), "manager panic clears sustained and physically held members");
        packet(0x8F, 60, 0);                 /* late release after panic */
    }
}

static void full_input_queue(void)
{
    const unsigned controls[] = {64, 123};
    for (unsigned i = 0; i < NELEM(controls); i++) {
        unsigned cc = controls[i];
        packet(0x91, 59, 90); packet(0xB0, 64, 127); packet(0x81, 59, 0);
        expect(held(LEAD, 1, 59) != NULL, "member is sustained before congestion");
        if (cc == 123) packet(0x92, 65, 90);

        /* Ordinary controller traffic can use all slots, including the reserve for liftoffs. */
        for (unsigned j = 0; j < MQ; j++) { um_byte(0xB7); um_byte(1); um_byte(28); }
        expect(mi_w - mi_r == MQ, "shared input ring reached capacity");
        if (use_din) {
            um_byte(0xB0); um_byte(cc); um_byte(0);
            expect(midi_in_lost != 0, "lost DIN pedal-up or panic requests gate recovery");
            block();
        } else {
            uint8_t release[] = {11, 0xB0, (uint8_t)cc, 0};
            expect(!ep1_take(release, sizeof release), "USB NAKs the packet while the input ring is full");
            block();
            expect(ep1_take(release, sizeof release), "USB accepts the identical pedal-up or panic on retry");
            block();
        }
        expect(!gates(LEAD), "saturated input does not strand a sustained or panicked member");
    }
    if (use_din) {
        packet(0x91, 59, 90); packet(0x92, 62, 90);
        for (unsigned j = 0; j < MQ; j++) { um_byte(0xD7); um_byte(28); }
        expect(mi_w - mi_r < MQ, "DIN expression flood leaves space for note-off");
        um_byte(0x81); um_byte(59); um_byte(0);
        expect(!midi_in_lost, "note-off during an expression flood is accepted without panic");
        block();
        expect(!held(LEAD, 1, 59) && held(LEAD, 2, 62), "liftoff during expression flood preserves the other finger");
        packet(0x82, 62, 0);
    }
}

static void latches(void)
{
    trk[LEAD].p[P_AHOLD] = 1;                 /* The instrument's native keyboard hold. */
    packet(0x91, 60, 90); packet(0x81, 60, 0);
    expect(!gates(LEAD) && !kh_any(&trk[LEAD]), "MPE liftoff bypasses panel keyboard HOLD");
    trk[LEAD].p[P_AHOLD] = 0; block();
    expect(!gates(LEAD), "releasing panel HOLD leaves no tagged voice behind");
    beatbox_set_mode(&trk[LEAD], BB_ARP);
    trk[LEAD].p[P_AHOLD] = 1; block();
    packet(0x99, 64, 96);
    expect(bb_arp_n == 1 && !trk[LEAD].nheld, "finger feeds the lead arp independently of panel latch");
    packet(0x89, 64, 0);
    expect(!gates(LEAD) && !trk[LEAD].nheld, "no arp-held member survives finger release");
}

static void mono_and_steal(void)
{
    trk[LEAD].p[P_VOICE] = V_LEGATO;
    packet(0x91, 60, 90); packet(0xE1, 0, 68); packet(0xD1, 71, 0); packet(0xB1, 74, 83);
    packet(0xE2, 0, 61); packet(0xD2, 84, 0); packet(0xB2, 74, 43); packet(0x92, 67, 112);
    voice_t *priority = held(LEAD, 2, 67);
    expect(gates(LEAD) == 1 && priority && priority->vel == 90 && priority->member_bend == -384 &&
           priority->member_pressure == 84 && priority->member_slide == -21,
           "LEGATO keeps first strike velocity while the priority finger supplies bend, pressure and slide");
    packet(0x82, 67, 0);
    voice_t *fallback = held(LEAD, 1, 60);
    expect(fallback && fallback->vel == 90 && fallback->member_bend == 512 && fallback->member_pressure == 71 &&
           fallback->member_slide == 19 && !held(LEAD, 2, 67),
           "legato fallback restores the original finger's pitch, channel and expression");
    packet(0x81, 60, 0);
    expect(!gates(LEAD), "legato note priority does not leave a held predecessor");
    trk[LEAD].p[P_VOICE] = V_POLY;
    for (unsigned member = 1; member < 16; member++)
        packet(0x90 | member, 48 + member, 85);
    expect(gates(LEAD) > 0 && gates(LEAD) <= NVOICE, "15 finger channels stay within the physical voice budget");
    for (unsigned member = 1; member < 16; member++)
        packet(0x80 | member, 48 + member, 0);
    expect(!gates(LEAD), "all note-offs after voice stealing leave no audible gates");
}

static unsigned dry_peak(unsigned nblocks)
{
    unsigned peak = 0;
    int32_t out[CTL * 2];
    for (unsigned b = 0; b < nblocks; b++) {
        mix_block(out, CTL);
        for (unsigned i = 0; i < CTL * 2; i++) {
            unsigned amplitude = (unsigned)abs(out[i]);
            if (amplitude > peak) peak = amplitude;
        }
    }
    return peak;
}

static void audible_release(void)
{
    track_t *t = &trk[LEAD];
    t->p[P_AHOLD] = 1;                       /* Known regression: a true sustained tone until the next note. */
    t->p[P_REL] = 0;
    for (unsigned i = P_DIST; i <= P_REV; i++) t->p[i] = 0;
    packet(0x91, 62, 110);
    unsigned sounding = dry_peak(FS / CTL / 4u);
    packet(0x81, 62, 0);
    dry_peak(FS / CTL);
    unsigned after = dry_peak(FS / CTL / 4u);
    printf("  dry digital peak at note-on %u, one second after liftoff %u\n", sounding, after);
    expect(sounding > 30 && after * 100u <= sounding, "dry output falls at least 40 dB without another MIDI event");
}

int main(void)
{
    static const struct { const char *name; void (*test)(void); } cases[] = {
        {"all 15 members", all_channels}, {"edit focus and ch10", drum_edit},
        {"equal pitch and reuse", equal_and_reuse}, {"sustain and panic", pedal_and_panic},
        {"full input queue", full_input_queue},
        {"keyboard and arp hold", latches}, {"legato and stealing", mono_and_steal},
        {"audible release", audible_release}
    };
    unsigned failed = 0;
    /* Each run starts from power-on state, even when a previous case has exposed a stuck voice. */
    for (use_din = 0; use_din < 2; use_din++) {
        for (unsigned k = 0; k < NELEM(cases); k++) {
            fflush(stdout);
            pid_t child = fork();
            if (child < 0) return 2;
            if (!child) {
                fresh();
                cases[k].test();
                printf("%s %s: %s\n", use_din ? "DIN" : "USB", cases[k].name, failures ? "FAIL" : "PASS");
                fflush(stdout);
                _exit(failures != 0);
            }
            int status;
            if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status))
                failed++;
        }
    }
    return failed != 0;
}
