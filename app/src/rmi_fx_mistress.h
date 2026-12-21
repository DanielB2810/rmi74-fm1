/* SPDX-License-Identifier: MPL-2.0 */
/* BBD-style flanger, mono, fixed point, 44.1 kHz. Shown on the FM-1 as "MISTRESS FLANGER". */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define RMI_MST_FS 44100

typedef struct {
    bool enabled;        /* false = bypass, the signal is untouched */
    uint8_t rate;        /* 0..127: triangle LFO, ~0.1 .. ~8 Hz */
    uint8_t range;       /* 0..127: sweep depth, or the comb position with filter_matrix */
    uint8_t color;       /* 0..127: feedback */
    bool filter_matrix;  /* LFO stopped, range sets a fixed comb */
} rmi_mistress_params_t;

void rmi_mistress_init(void);
void rmi_mistress_set(const rmi_mistress_params_t *p);   /* main loop */
void rmi_mistress_reset(void);                           /* clear the delay line */
void rmi_mistress_process(int32_t *io, uint32_t n);      /* audio interrupt, Q15 samples */
uint32_t rmi_mistress_delay_q16(void);                   /* current delay in samples, for the screen */
