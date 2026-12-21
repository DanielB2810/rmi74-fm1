/* SPDX-License-Identifier: MPL-2.0 */
/* The patch: every sound setting, its range, and the factory sounds. */
#pragma once
#include <stdint.h>
#include "rmi_fx_mistress.h"

#define RMI_NGEN    2
#define RMI_NHARM   16
#define RMI_NPRESET 5
#define RMI_STEPS   8
#define RMI_SLOTS   8

enum { RMI_CLARINET, RMI_FLUTE, RMI_HORN, RMI_REED, RMI_PULSE };

typedef struct {
    uint8_t harm[RMI_NHARM];     /* 0..RMI_STEPS */
    uint8_t presets;             /* bit n = preset n */
    uint8_t level;               /* 0..RMI_STEPS */
} rmi_gen_t;

/* every field after gen[] is one byte and has a row in RMI_PARAM */
typedef struct {
    rmi_gen_t gen[RMI_NGEN];
    int8_t bits;                                   /* 8 or 10 */
    int8_t semi2, cents2, sync;                    /* generator 2 */
    int8_t fm, fm_env, am, pitch_env;              /* cross modulation */
    int8_t bite, glide, legato;                    /* bite: decay of the FM and pitch envelope */
    int8_t noise, pink, nmod, nrate;               /* noise and stepped noise modulation */
    int8_t cutoff, reso, filt_env, fmode;          /* fmode: 0 LP .. 64 BP .. 127 HP */
    int8_t aa, ad, as, ar;                         /* amplifier ADSR */
    int8_t fa, fd, fs, fr;                         /* filter ADSR */
    int8_t lfo_rate, vib, sweep, trem;
    int8_t arp_on, arp_mode, arp_rate, hold;
    int8_t split, split_note, clock_int;
    rmi_mistress_params_t flanger;
} rmi_patch_t;

enum {
    P_BITS, P_SEMI, P_CENTS, P_SYNC, P_FM, P_FMENV, P_AM, P_PENV, P_BITE, P_GLIDE, P_LEGATO,
    P_NOISE, P_PINK, P_NMOD, P_NRATE, P_CUTOFF, P_RESO, P_FENV, P_FMODE,
    P_AA, P_AD, P_AS, P_AR, P_FA, P_FD, P_FS, P_FR, P_LRATE, P_VIB, P_SWEEP, P_TREM,
    P_ARP, P_ARPMODE, P_ARPRATE, P_HOLD, P_SPLIT, P_SPLITNOTE, P_CLOCK,
    P_FLON, P_FLRATE, P_FLRANGE, P_FLCOLOR, P_FLSTILL, P_COUNT
};

typedef struct {
    uint16_t off;
    int8_t min, max;
    const char *name;
} rmi_param_t;

extern const rmi_param_t RMI_PARAM[P_COUNT];
extern const char *const RMI_SLOT_NAME[RMI_SLOTS];

int rmi_get(const rmi_patch_t *p, int id);
int rmi_step(rmi_patch_t *p, int id, int detents);   /* 1 if the value changed */
int rmi_patch_valid(const rmi_patch_t *p);
void rmi_init_patch(rmi_patch_t *p);
void rmi_load_oxygene4_solo_patch(rmi_patch_t *p);
void rmi_factory_patch(rmi_patch_t *p, int slot);    /* 0..7 */
