/* SPDX-License-Identifier: MPL-2.0 */
#include "rmi_arp.h"
#include "rmi_dsp.h"
#include "fastmath.h"

#define CHORD    16u
#define LOST     22050u                  /* 0.5 s without F8: back to the internal clock */

static uint8_t chord[CHORD];             /* ascending */
static uint32_t count;
static uint8_t down[128], direct[128];   /* keys down in the chord; where a direct note went (voice + 1) */
static uint32_t ndown, left, gate_left, steps, ticks, since_clock = LOST;
static int playing = -1, last = -1, stopped;
static uint32_t rnd = 0x2600u;

static void release(void)
{
    if (playing >= 0)
        rmi_voice_off(RMI_VOICE_A, playing);
    playing = -1;
}

void rmi_arp_reset(void)
{
    uint32_t i;
    release();
    for (i = 0; i < 128u; i++)
        down[i] = direct[i] = 0;
    count = ndown = left = gate_left = steps = ticks = 0;
    last = -1;
}

static void chord_add(int note)
{
    uint32_t i, j;
    for (i = 0; i < count && chord[i] < note; i++) {}
    if (i < count && chord[i] == note)
        return;
    if (count == CHORD)
        return;
    for (j = count; j > i; j--)
        chord[j] = chord[j - 1];
    chord[i] = (uint8_t)note;
    count++;
}

static void chord_remove(int note)
{
    uint32_t i, j = 0;
    for (i = 0; i < count; i++)
        if (chord[i] != note)
            chord[j++] = chord[i];
    count = j;
}

void rmi_key_on(int note)
{
    const rmi_patch_t *p = rmi_dsp_patch();
    note &= 127;
    if (p->arp_on && (!p->split || note < p->split_note)) {
        if (p->hold && !ndown)
            count = 0;                   /* a new chord replaces the latched one */
        if (!count) {
            left = 0;                    /* start at once */
            last = -1;
        }
        if (!down[note]) {
            down[note] = 1;
            ndown++;
        }
        chord_add(note);
    } else {
        int v = p->arp_on ? RMI_VOICE_B : RMI_VOICE_A;
        direct[note] = (uint8_t)(v + 1);
        rmi_voice_on(v, note);
    }
}

void rmi_key_off(int note)
{
    note &= 127;
    if (down[note]) {
        down[note] = 0;
        ndown--;
        if (!rmi_dsp_patch()->hold)
            chord_remove(note);
    } else if (direct[note]) {
        rmi_voice_off(direct[note] - 1, note);
        direct[note] = 0;
    }
}

static int next_note(const rmi_patch_t *p)
{
    uint32_t i;
    if (p->arp_mode) {                   /* random, never the same twice in a row */
        rnd = rnd * 1103515245u + 12345u;
        i = (rnd >> 16) % count;
        if (chord[i] == last && count > 1u)
            i = (i + 1u) % count;
    } else {                             /* up */
        for (i = 0; i < count && chord[i] <= last; i++) {}
        if (i == count)
            i = 0;
    }
    return chord[i];
}

static void step(const rmi_patch_t *p, uint32_t gate_samples)
{
    release();
    if (!count)
        return;
    playing = last = next_note(p);
    rmi_voice_on(RMI_VOICE_A, playing);
    gate_left = gate_samples;
    steps++;
}

/* clock ticks per step, by the rate knob: 1/4, 1/8, 1/8 triplet, 1/16 */
static uint32_t division(int rate) { return rate < 32 ? 24u : rate < 64 ? 12u : rate < 96 ? 8u : 6u; }

void rmi_midi_clock(void)
{
    const rmi_patch_t *p = rmi_dsp_patch();
    uint32_t period = since_clock;
    since_clock = 0;
    if (!p->arp_on || p->clock_int || stopped)
        return;
    if (ticks++ % division(p->arp_rate) == 0u) {
        uint32_t len = period < LOST ? period * division(p->arp_rate) / 2u : 2000u;
        step(p, len);
    }
}

void rmi_midi_transport(int status)
{
    if (status == 0xFA) {                /* start: from the bottom, on the first tick */
        ticks = 0;
        last = -1;
        release();
        stopped = 0;
    } else if (status == 0xFB) {
        stopped = 0;
    } else {
        release();
        stopped = 1;
    }
}

int rmi_arp_external(void) { return since_clock < LOST && !rmi_dsp_patch()->clock_int; }

void rmi_arp_run(uint32_t n)
{
    const rmi_patch_t *p = rmi_dsp_patch();
    uint32_t i, j;

    if (since_clock < LOST) {
        since_clock += n;
        if (since_clock >= LOST)
            stopped = 0;                 /* the clock is gone, and with it its Stop */
    }
    if (!p->hold) {                      /* Hold switched off: keep only what is still down */
        for (i = 0, j = 0; i < count; i++)
            if (down[chord[i]])
                chord[j++] = chord[i];
        count = j;
    }
    if (playing >= 0) {
        if (gate_left <= n || !count || !p->arp_on)
            release();
        else
            gate_left -= n;
    }
    if (!p->arp_on || !count || rmi_arp_external() || (stopped && !p->clock_int))
        return;
    if (left <= n) {
        /* 1 .. 25 steps a second */
        uint32_t len = (uint32_t)(44100.0f / fm_exp2f((float)p->arp_rate * (4.64f / 127.0f)));
        left += len - n;
        step(p, len / 2u);
    } else {
        left -= n;
    }
}

uint32_t rmi_arp_count(void) { return count; }
uint32_t rmi_arp_steps(void) { return steps; }
