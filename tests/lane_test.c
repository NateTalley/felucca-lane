/* SPDX-License-Identifier: GPL-3.0-only */
/* The ARP's rhythm LANE (ARP 3 > LANE, firmware/src/seq.c arp_lane_fire) against the real keyboard, arp and voice
 * code: with LANE on the arp plays the rhythm of the track's steps. NOTE steps take the next note of the arp, REST
 * steps nothing (the place in the notes stays), TIE steps hold the note before, ACC plays at 127, RATCH on one step
 * plays the same note again, RATCH on a NOTE with TIE steps after it is a tuplet (x3 over two steps: a triplet) that
 * walks on through the notes; the track's own steps play nothing meanwhile; LANE OFF plays as before.
 * Run by tests/run_tests.sh (needs build/gen from one firmware build). */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

#define K_C4 7u                                   /* keys from F3 (0): C4 7, E4 11, G4 14 */
#define K_E4 11u
#define K_G4 14u
#define TICK 32u

static uint32_t per;                              /* the arp's step in samples */

static void pat(track_t *t, uint32_t i, uint32_t time, uint32_t flags)
{
    t->step[i] = (step_t){{60}, (uint8_t)(time == ST_NOTE), (uint8_t)time, (uint8_t)flags, 0};
}
/* C E G held on track 0, MODE UP, 1/16, GATE 50 %, LANE on, a lane of len REST steps */
static track_t *reset(uint32_t len)
{
    track_t *t = &trk[0];
    uint32_t i;
    ui_power_on();
    fm1_in.notes = kb_prev = 0; mo_w = mo_r = 0; usb.config = 1;
    t->p[P_VOICE] = V_POLY; t->p[P_SCALE] = 1; t->p[P_ROOT] = 0; t->p[P_CHRD] = 0;
    events_block(CTL);
    t->p[P_AMODE] = AM_UP; t->p[P_ARATE] = 2; t->p[P_AOCT] = 1; t->p[P_AGATE] = 64;
    t->p[P_ASWING] = 0; t->p[P_APROB] = 127; t->p[P_AHOLD] = 0; t->p[P_AORDER] = 0;
    t->p[P_ALANE] = 1; t->p[P_SLEN] = (int16_t)len;
    for (i = 0; i < NSTEP; i++) pat(t, i, ST_REST, 0);
    per = div_samples(2);
    return t;
}
static void chord_down(void) { key_down(K_C4); key_down(K_E4); key_down(K_G4); }
/* n samples on, in small blocks; returns the notes the arp started (arp_idx counts them) */
static uint32_t run(track_t *t, uint32_t n)
{
    uint32_t was = t->arp_idx, i;
    for (i = 0; i < n; i += TICK) arp_step(t, TICK, TICK);
    return t->arp_idx - was;
}

static int rests(void)
{
    int bad = 0;
    track_t *t = reset(4);
    static const uint8_t WANT[8] = {60, 0, 64, 67, 60, 0, 64, 67};
    uint32_t i, ok = 1;
    pat(t, 0, ST_NOTE, 0); pat(t, 2, ST_NOTE, 0); pat(t, 3, ST_NOTE, 0);   /* N R N N */
    chord_down();
    arp_step(t, TICK, TICK);                      /* the first key: step 1 now */
    for (i = 0; i < 8u; i++) {
        if (t->arp_ls != (i & 3u) || t->arp_note != WANT[i]) {
            printf("  step %u: lane step %u note %u, want %u\n", i, t->arp_ls, t->arp_note, WANT[i]);
            ok = 0;
        }
        run(t, per);
    }
    bad += check("N R N N over C E G: C - E G, the rest keeps the place in the notes", (int)ok);
    return bad;
}

static int ties_accents(void)
{
    int bad = 0;
    track_t *t = reset(4);
    pat(t, 0, ST_NOTE, SF_ACCENT); pat(t, 1, ST_TIE, 0); pat(t, 3, ST_NOTE, 0);   /* N(acc) T R N */
    chord_down();
    arp_step(t, TICK, TICK);
    bad += check("ACC: velocity 127", t->arp_note == 60 && t->m_vel == 127u);
    run(t, per);
    bad += check("TIE: the note sounds on through it", t->arp_ls == 1u && t->arp_note == 60);
    run(t, per);
    bad += check("  and ends before the REST after it", t->arp_ls == 2u && !t->arp_note);
    run(t, per);
    bad += check("  the next NOTE: the arp's next note, velocity 100", t->arp_note == 64 && t->m_vel == 100u);
    return bad;
}

static int ratchets(void)
{
    int bad = 0;
    track_t *t = reset(4);
    uint32_t n;
    pat(t, 0, ST_NOTE, 1u << SF_RATCH_SH); pat(t, 1, ST_NOTE, 0);   /* x2, N */
    chord_down();
    arp_step(t, TICK, TICK);
    bad += check("RATCH x2 on one step: one more hit to come, the same note", t->arp_subn == 1u && !(t->arp_fl & ARP_ADV) && t->arp_note == 60);
    n = run(t, per * 5u / 8u);
    bad += check("  its second hit: C again, no new note of the arp", !n && !t->arp_subn && t->arp_note == 60);
    run(t, per * 3u / 8u + 4u * TICK);
    bad += check("  the next step: E", t->arp_ls == 1u && t->arp_note == 64);

    t = reset(4);
    pat(t, 0, ST_NOTE, 2u << SF_RATCH_SH); pat(t, 1, ST_TIE, 0); pat(t, 2, ST_NOTE, 0);   /* x3 over two steps, N */
    chord_down();
    arp_step(t, TICK, TICK);
    bad += check("a triplet (x3, LEN 2): two more hits, walking on", t->arp_subn == 2u && (t->arp_fl & ARP_ADV) && t->arp_skip == 1u &&
                 t->arp_note == 60);
    n = run(t, per * 2u / 3u + TICK);
    bad += check("  a third of the two steps on: E", n == 1u && t->arp_note == 64);
    n = run(t, per * 2u / 3u);
    bad += check("  two thirds: G (the TIE step passed without a note of its own)", n == 1u && t->arp_note == 67 && t->arp_ls == 1u);
    n = run(t, per * 2u / 3u + 4u * TICK);
    bad += check("  the step after the triplet: C again", n == 1u && t->arp_ls == 2u && t->arp_note == 60);
    return bad;
}

static int off_and_steps(void)
{
    int bad = 0;
    track_t *t = reset(4);
    uint32_t i, ok = 1;
    static const uint8_t WANT[4] = {60, 64, 67, 60};
    t->p[P_ALANE] = 0;                            /* LANE OFF: every step a note, whatever the pattern holds */
    chord_down();
    arp_step(t, TICK, TICK);
    for (i = 0; i < 4u; i++) {
        ok &= t->arp_note == WANT[i];
        run(t, per);
    }
    bad += check("LANE OFF: the arp as before (C E G C over a pattern of rests)", (int)ok);

    t = reset(4);
    pat(t, 0, ST_NOTE, 0);
    seq_step(t, &t->step[0], 0, per, 0);
    bad += check("LANE on: the track's own steps play nothing", !t->seq_n);
    t->p[P_ALANE] = 0;
    seq_step(t, &t->step[0], 0, per, 0);
    bad += check("  LANE OFF: they play", t->seq_n == 1u);
    return bad;
}

int main(void)
{
    int bad = rests() + ties_accents() + ratchets() + off_and_steps();
    printf("%s\n", bad ? "LANE TEST FAILED" : "rhythm lane test passed");
    return bad != 0;
}
