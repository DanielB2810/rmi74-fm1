/* SPDX-License-Identifier: MPL-2.0 */
/* RMI-74 sound: two 16-harmonic digital generators, sync, phase FM, AM, noise, two ADSRs, LFO, glide and a
 * 4-pole filter with low/band/high-pass outputs. Two monophonic voices: A drives both generators, or with the
 * split active A is generator 1 and B generator 2. Fixed point in the audio path, 44.1 kHz. */
#pragma once
#include <stdint.h>
#include "rmi_patch.h"

#define RMI_TABLE 128

enum { RMI_VOICE_A, RMI_VOICE_B };

void rmi_dsp_init(void);
void rmi_dsp_apply(const rmi_patch_t *p);        /* main loop: tables and parameters */
/* audio interrupt */
const rmi_patch_t *rmi_dsp_patch(void);
int rmi_split_active(const rmi_patch_t *p);
void rmi_voice_on(int v, int note);
void rmi_voice_off(int v, int note);
void rmi_all_off(void);
void rmi_pitch_bend(int bend14);                 /* +/- 2 semitones */
void rmi_dsp_render(int32_t *mono, uint32_t n);  /* Q15 range */
/* state, for the screen and tests */
int rmi_note(int v);                             /* -1: none */
int32_t rmi_pitch_q16(int v);
