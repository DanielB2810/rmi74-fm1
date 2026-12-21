/* SPDX-License-Identifier: MPL-2.0 */
/* Screen pages that use the platform's drawing. rmi_ui.c is #included by app.c (unity build),
 * because the drawing functions are file-local to it. */
#pragma once
#include <stdint.h>
#include "rmi_fx_mistress.h"

#include "rmi_patch.h"

/* what the four knobs of a panel page edit: a P_* id, or one of these */
enum { UI_NONE = -1, UI_HARM = -2, UI_LEVEL = -3, UI_VOL = -4, UI_VOL2 = -5 };

#define UI_PAGES 11

typedef struct {
    const char *title;
    uint8_t tab;                       /* OSC MOD FILTER ENV LFO SEQ */
    int8_t id[4];
} rmi_ui_page_t;

extern const rmi_ui_page_t RMI_PAGE[UI_PAGES];

typedef struct {
    const rmi_patch_t *patch;
    uint8_t gen, harm, page, slot, dirty, saving;
} rmi_panel_t;

void rmi_ui_value(const rmi_patch_t *p, int id, char *out);       /* a parameter as text, 8 bytes */
void rmi_ui_draw_panel(const rmi_panel_t *v);                     /* the whole 1974 panel */

enum { MST_KNOB_RATE, MST_KNOB_RANGE, MST_KNOB_COLOR };

/* K1/K2/K3 knobs, K4 sweep or still, PLAY on/off. Returns 1 when a parameter changed. */
int rmi_ui_mistress_input(rmi_mistress_params_t *p, uint8_t *sel, uint32_t pressed);
void rmi_ui_draw_mistress_pedal(const rmi_mistress_params_t *p, uint8_t sel);
void rmi_ui_draw_mistress_curve(const rmi_mistress_params_t *p);   /* the moving comb, top strip only */
