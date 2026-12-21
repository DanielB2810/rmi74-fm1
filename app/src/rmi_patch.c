/* SPDX-License-Identifier: MPL-2.0 */
#include <stddef.h>
#include "rmi_patch.h"

#define P(field, lo, hi, name) {(uint16_t)offsetof(rmi_patch_t, field), lo, hi, name}

const rmi_param_t RMI_PARAM[P_COUNT] = {
    P(bits, 8, 10, "BITS"), P(semi2, -24, 24, "SEMI"), P(cents2, -50, 50, "DETUNE"), P(sync, 0, 1, "SYNC"),
    P(fm, 0, 127, "FM"), P(fm_env, 0, 127, "FM ENV"), P(am, 0, 127, "AM"), P(pitch_env, 0, 24, "P.ENV"),
    P(bite, 0, 127, "BITE DEC"), P(glide, 0, 127, "GLIDE"), P(legato, 0, 1, "LEGATO"),
    P(noise, 0, 127, "NOISE"), P(pink, 0, 1, "COLOUR"), P(nmod, 0, 127, "N.MOD"), P(nrate, 0, 127, "N.RATE"),
    P(cutoff, 0, 127, "CUTOFF"), P(reso, 0, 127, "RESO"), P(filt_env, 0, 127, "ENV AMT"), P(fmode, 0, 127, "LP-HP"),
    P(aa, 0, 127, "ATTACK"), P(ad, 0, 127, "DECAY"), P(as, 0, 127, "SUSTAIN"), P(ar, 0, 127, "RELEASE"),
    P(fa, 0, 127, "ATTACK"), P(fd, 0, 127, "DECAY"), P(fs, 0, 127, "SUSTAIN"), P(fr, 0, 127, "RELEASE"),
    P(lfo_rate, 0, 127, "RATE"), P(vib, 0, 127, "VIBRATO"), P(sweep, 0, 127, "SWEEP"), P(trem, 0, 127, "TREMOLO"),
    P(arp_on, 0, 1, "ARP"), P(arp_mode, 0, 1, "MODE"), P(arp_rate, 0, 127, "RATE"), P(hold, 0, 1, "HOLD"),
    P(split, 0, 1, "SPLIT"), P(split_note, 48, 84, "SPLIT AT"), P(clock_int, 0, 1, "CLOCK"),
    P(flanger.enabled, 0, 1, "FLANGER"), P(flanger.rate, 0, 127, "SPEED"), P(flanger.range, 0, 127, "DEPTH"),
    P(flanger.color, 0, 127, "EDGE"), P(flanger.filter_matrix, 0, 1, "STILL"),
};

const char *const RMI_SLOT_NAME[RMI_SLOTS] = {
    "LEAD", "ARPEGGIO", "BRASS", "ORGAN", "FLUTE", "CLARINET", "BASS", "STRINGS"};

static int8_t *field(const rmi_patch_t *p, int id) { return (int8_t *)((uintptr_t)p + RMI_PARAM[id].off); }

int rmi_get(const rmi_patch_t *p, int id) { return *field(p, id); }

int rmi_step(rmi_patch_t *p, int id, int detents)
{
    const rmi_param_t *d = &RMI_PARAM[id];
    int old = rmi_get(p, id), v;
    int span = d->max - d->min;
    if (id == P_BITS)
        v = detents > 0 ? 10 : 8;
    else if (span == 1)
        v = detents > 0 ? 1 : 0;
    else
        v = old + detents * (span > 100 ? 3 : 1);
    v = v < d->min ? d->min : v > d->max ? d->max : v;
    *field(p, id) = (int8_t)v;
    return v != old;
}

int rmi_patch_valid(const rmi_patch_t *p)
{
    int g, h, i;
    for (g = 0; g < RMI_NGEN; g++) {
        if (p->gen[g].level > RMI_STEPS || p->gen[g].presets >= 1u << RMI_NPRESET)
            return 0;
        for (h = 0; h < RMI_NHARM; h++)
            if (p->gen[g].harm[h] > RMI_STEPS)
                return 0;
    }
    for (i = 0; i < P_COUNT; i++)
        if (rmi_get(p, i) < RMI_PARAM[i].min || rmi_get(p, i) > RMI_PARAM[i].max)
            return 0;
    return p->bits == 8 || p->bits == 10;
}

void rmi_init_patch(rmi_patch_t *p)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < sizeof *p; i++)
        b[i] = 0;
    p->gen[0].presets = 1u << RMI_CLARINET;
    p->gen[0].level = 8;
    p->gen[1].presets = 1u << RMI_FLUTE;
    p->gen[1].level = 4;
    p->bits = 8;
    p->bite = 35;
    p->legato = 1;
    p->nrate = 60;
    p->cutoff = 110;
    p->reso = 10;
    p->aa = 8;
    p->ad = 60;
    p->as = 127;
    p->ar = 40;
    p->fa = 8;
    p->fd = 60;
    p->fs = 80;
    p->fr = 50;
    p->lfo_rate = 90;
    p->arp_rate = 70;
    p->split = 1;
    p->split_note = 60;
    p->flanger.rate = 30;
    p->flanger.range = 80;
    p->flanger.color = 70;
}

/* plain everyday sounds: a generator pair, a filter and an envelope each; the flanger starts off */
void rmi_factory_patch(rmi_patch_t *p, int slot)
{
    rmi_init_patch(p);
    switch (slot) {
    case 0:                              /* lead */
        p->gen[0].presets = 1u << RMI_REED;
        p->gen[1].presets = 1u << RMI_PULSE;
        p->gen[1].level = 4;
        p->bits = 10;
        p->cents2 = 6;
        p->glide = 30;
        p->cutoff = 90;
        p->reso = 35;
        p->filt_env = 20;
        p->vib = 16;
        break;
    case 1:                              /* arpeggio: short notes, held */
        p->gen[0].presets = 1u << RMI_PULSE;
        p->gen[1].level = 6;
        p->cutoff = 62;
        p->reso = 70;
        p->filt_env = 50;
        p->ad = 50;
        p->as = 0;
        p->fd = 45;
        p->fs = 0;
        p->arp_on = 1;
        p->arp_rate = 90;
        p->hold = 1;
        break;
    case 2:                              /* brass */
        p->gen[0].presets = 1u << RMI_HORN;
        p->gen[1].presets = 1u << RMI_HORN;
        p->gen[1].level = 6;
        p->cents2 = 7;
        p->bits = 10;
        p->cutoff = 58;
        p->reso = 25;
        p->filt_env = 55;
        p->aa = 40;
        p->fa = 52;
        p->fs = 80;
        p->vib = 10;
        break;
    case 3:                              /* organ */
        p->gen[0].presets = 0;
        p->gen[0].harm[0] = 8;
        p->gen[0].harm[1] = 7;
        p->gen[0].harm[2] = 6;
        p->gen[0].harm[3] = 5;
        p->gen[0].harm[5] = 4;
        p->gen[0].harm[7] = 3;
        p->semi2 = 12;
        p->legato = 0;
        p->cutoff = 118;
        p->aa = 4;
        p->ar = 20;
        break;
    case 4:                              /* flute */
        p->gen[0].presets = 1u << RMI_FLUTE;
        p->gen[1].level = 0;
        p->bits = 10;
        p->aa = 35;
        p->cutoff = 100;
        p->vib = 20;
        break;
    case 5:                              /* clarinet */
        p->gen[1].level = 0;
        p->bits = 10;
        p->aa = 22;
        p->cutoff = 95;
        break;
    case 6:                              /* bass: generator 2 an octave down */
        p->gen[0].presets = 1u << RMI_HORN;
        p->gen[1].presets = 1u << RMI_PULSE;
        p->gen[1].level = 5;
        p->semi2 = -12;
        p->cutoff = 52;
        p->reso = 40;
        p->filt_env = 40;
        p->fd = 48;
        p->fs = 20;
        p->ar = 30;
        break;
    case 7:                              /* strings */
        p->gen[0].presets = 1u << RMI_REED;
        p->gen[1].presets = 1u << RMI_REED;
        p->gen[1].level = 8;
        p->semi2 = 12;
        p->cents2 = 9;
        p->bits = 10;
        p->aa = 68;
        p->ar = 75;
        p->cutoff = 80;
        p->vib = 14;
        break;
    default:
        break;
    }
}
