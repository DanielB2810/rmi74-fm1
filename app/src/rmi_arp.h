/* SPDX-License-Identifier: MPL-2.0 */
/* Note routing, the arpeggiator (Up, Random), Hold, the split and MIDI clock. All in the audio interrupt. */
#pragma once
#include <stdint.h>

void rmi_arp_reset(void);
void rmi_key_on(int note);
void rmi_key_off(int note);
void rmi_midi_clock(void);               /* F8 */
void rmi_midi_transport(int status);     /* FA start, FB continue, FC stop */
void rmi_arp_run(uint32_t n);            /* n samples have passed */
uint32_t rmi_arp_count(void);            /* notes in the chord */
uint32_t rmi_arp_steps(void);            /* steps played since reset */
int rmi_arp_external(void);              /* following MIDI clock */
