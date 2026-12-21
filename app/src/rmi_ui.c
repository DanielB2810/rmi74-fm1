/* SPDX-License-Identifier: MPL-2.0 */
/* The panel (three zones) and the "MISTRESS FLANGER" page. */
#include "rmi_ui.h"

#define UI_NIGHT RGB(18, 16, 44)
#define UI_PANEL RGB(38, 34, 78)
#define UI_CREAM RGB(244, 232, 200)
#define UI_CORAL RGB(255, 112, 90)
#define UI_MUTED RGB(128, 122, 170)

/* 13 positions of a 270 degree knob, unit vector * 100 */
static const int8_t KNOB_X[13] = {-71, -92, -100, -92, -71, -38, 0, 38, 71, 92, 100, 92, 71};
static const int8_t KNOB_Y[13] = {71, 38, 0, -38, -71, -92, -100, -92, -71, -38, 0, 38, 71};

static void ui_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y, x = 0;
    for (y = -r; y <= r; y++) {
        while ((x + 1) * (x + 1) + y * y <= r * r)
            x++;
        while (x && x * x + y * y > r * r)
            x--;
        cv_rect(cx - x, cy + y, 2 * x + 1, 1, c);
    }
}

static void ui_centred(int32_t cx, int32_t y, const char *s, uint16_t c)
{
    cv_text(cx - text_w(&FONT_XS, s) / 2, y, &FONT_XS, s, c);
}

static void ui_knob(int32_t cx, int32_t cy, uint8_t v, const char *label, int selected)
{
    int32_t i, k = v * 12 / 127, f = v * 12 % 127, x, y;
    for (i = 0; i < 13; i++)
        cv_rect(cx + KNOB_X[i] * 33 / 100 - 1, cy + KNOB_Y[i] * 33 / 100 - 1, 2, 2,
                i <= k ? UI_CORAL : UI_MUTED);
    if (selected)
        ui_disc(cx, cy, 28, UI_CORAL);
    ui_disc(cx, cy, 25, UI_NIGHT);
    ui_disc(cx, cy, 23, UI_CREAM);
    x = k < 12 ? KNOB_X[k] + (KNOB_X[k + 1] - KNOB_X[k]) * f / 127 : KNOB_X[12];
    y = k < 12 ? KNOB_Y[k] + (KNOB_Y[k + 1] - KNOB_Y[k]) * f / 127 : KNOB_Y[12];
    cv_line(cx, cy, cx + x * 20 / 100, cy + y * 20 / 100, UI_NIGHT);
    cv_line(cx + 1, cy, cx + 1 + x * 20 / 100, cy + y * 20 / 100, UI_NIGHT);
    ui_disc(cx, cy, 4, UI_NIGHT);
    ui_centred(cx, cy + 34, label, selected ? UI_CORAL : UI_CREAM);
}

/* The comb's response over 0..5.5 kHz for the delay now playing (dry + delayed: peaks and notches) */
void rmi_ui_draw_mistress_curve(const rmi_mistress_params_t *p)
{
    uint32_t d = rmi_mistress_delay_q16() >> 8;          /* samples * 256 */
    int32_t x, last = 0;
    cv_begin(240, 56, UI_NIGHT);
    cv_text(8, 2, &FONT_B, "MISTRESS FLANGER", UI_CREAM);
    cv_text(196, 4, &FONT_XS, p->enabled ? "ON" : "OFF", p->enabled ? UI_CORAL : UI_MUTED);
    for (x = 0; x < 224; x++) {
        /* cycles = f * delay, f = x * 5512 / 224 Hz; 16 bit fraction */
        uint32_t cyc = (uint32_t)x * d * 256u / 1792u;
        int32_t t = (int32_t)(cyc & 0xFFFFu) - 32768;    /* 0 at a notch */
        int32_t a = t < 0 ? -t : t;                      /* 32768 at a peak */
        int32_t h = 32768 - (((32768 - a) >> 1) * ((32768 - a) >> 1) >> 13);
        int32_t y = p->enabled ? 52 - (a > 16384 ? a : h < 0 ? 0 : h / 2) / 1150 : 38;
        if (x)
            cv_line(8 + x - 1, last, 8 + x, y, p->enabled ? UI_CORAL : UI_MUTED);
        last = y;
    }
    cv_blit(0, 0);
}

void rmi_ui_draw_mistress_pedal(const rmi_mistress_params_t *p, uint8_t sel)
{
    rmi_ui_draw_mistress_curve(p);

    cv_begin(240, 96, UI_PANEL);
    ui_knob(42, 40, p->rate, "SPEED  K1", sel == MST_KNOB_RATE);
    ui_knob(120, 40, p->range, p->filter_matrix ? "TUNE  K2" : "DEPTH  K2", sel == MST_KNOB_RANGE);
    ui_knob(198, 40, p->color, "EDGE  K3", sel == MST_KNOB_COLOR);
    cv_blit(0, 56);

    cv_begin(240, 88, UI_NIGHT);
    cv_text(8, 4, &FONT_XS, "K4 MOTION", UI_MUTED);
    cv_rect(8, 22, 110, 26, p->filter_matrix ? UI_PANEL : UI_CREAM);
    cv_rect(122, 22, 110, 26, p->filter_matrix ? UI_CREAM : UI_PANEL);
    ui_centred(63, 28, "SWEEP", p->filter_matrix ? UI_MUTED : UI_NIGHT);
    ui_centred(177, 28, "STILL", p->filter_matrix ? UI_NIGHT : UI_MUTED);
    cv_rect(8, 56, 224, 28, p->enabled ? UI_CORAL : UI_PANEL);
    ui_centred(120, 63, p->enabled ? "PLAY: ACTIVE" : "PLAY: BYPASS", p->enabled ? UI_NIGHT : UI_CREAM);
    cv_blit(0, 152);
}

int rmi_ui_mistress_input(rmi_mistress_params_t *p, uint8_t *sel, uint32_t pressed)
{
    uint8_t *const val[3] = {&p->rate, &p->range, &p->color};
    int32_t e, k, changed = 0;
    for (k = 0; k < 3; k++)
        if ((e = plat_enc(EN_K1 + k)) != 0) {
            *val[k] = (uint8_t)clamp(*val[k] + e * 3, 0, 127);
            *sel = (uint8_t)k;
            changed = 1;
        }
    if ((e = plat_enc(EN_K4)) != 0) {
        p->filter_matrix = e > 0;
        changed = 1;
    }
    if (pressed >> B_PLAY & 1u) {
        p->enabled = !p->enabled;
        changed = 1;
    }
    return changed;
}

/* ------------------------------------------------------------------- panel --- */
#define UI_SILVER RGB(200, 204, 208)

const rmi_ui_page_t RMI_PAGE[UI_PAGES] = {
    {"HARMONICS", 0, {UI_HARM, UI_LEVEL, UI_VOL, P_BITS}},
    {"GENERATOR 2", 0, {P_SEMI, P_CENTS, P_SYNC, UI_VOL2}},
    {"CROSS MOD", 1, {P_FM, P_AM, P_FMENV, P_PENV}},
    {"NOISE", 1, {P_NOISE, P_PINK, P_NMOD, P_NRATE}},
    {"FILTER", 2, {P_CUTOFF, P_RESO, P_FENV, P_FMODE}},
    {"AMP ENVELOPE", 3, {P_AA, P_AD, P_AS, P_AR}},
    {"FILTER ENVELOPE", 3, {P_FA, P_FD, P_FS, P_FR}},
    {"LFO", 4, {P_LRATE, P_VIB, P_SWEEP, P_TREM}},
    {"GLIDE AND BITE", 4, {P_GLIDE, P_LEGATO, P_BITE, UI_NONE}},
    {"ARPEGGIATOR", 5, {P_ARP, P_ARPMODE, P_ARPRATE, P_HOLD}},
    {"SPLIT AND CLOCK", 5, {P_SPLIT, P_SPLITNOTE, P_CLOCK, UI_NONE}},
};

static void ui_number(char *d, int v)
{
    if (v < 0) {
        *d++ = '-';
        v = -v;
    }
    if (v >= 100)
        *d++ = (char)('0' + v / 100);
    if (v >= 10)
        *d++ = (char)('0' + v / 10 % 10);
    *d++ = (char)('0' + v % 10);
    *d = 0;
}

static void ui_text(char *d, const char *s)
{
    while ((*d++ = *s++) != 0) {}
}

void rmi_ui_value(const rmi_patch_t *p, int id, char *out)
{
    static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int v = rmi_get(p, id);
    switch (id) {
    case P_SYNC: case P_LEGATO: case P_ARP: case P_HOLD: case P_SPLIT:
        ui_text(out, v ? "ON" : "OFF");
        break;
    case P_PINK:
        ui_text(out, v ? "PINK" : "WHITE");
        break;
    case P_ARPMODE:
        ui_text(out, v ? "RANDOM" : "UP");
        break;
    case P_CLOCK:
        ui_text(out, v ? "INT" : "AUTO");
        break;
    case P_SPLITNOTE:
        ui_text(out, NOTE[v % 12]);
        while (*out)
            out++;
        ui_number(out, v / 12 - 1);
        break;
    default:
        ui_number(out, v);
        break;
    }
}

static void ui_sliders(const rmi_panel_t *v)     /* zone 1: y 0..109 */
{
    uint32_t g, h;
    cv_begin(240, 110, C_BLACK);
    for (g = 0; g < RMI_NGEN; g++) {
        int32_t x0 = g ? 124 : 4;
        cv_text(x0, 1, &FONT_XS, g ? "GEN 2" : "GEN 1", v->gen == g ? C_WHITE : RGB(120, 120, 120));
        for (h = 0; h < RMI_NHARM; h++) {
            int32_t x = x0 + (int32_t)h * 7 + 3;
            int32_t y = 100 - v->patch->gen[g].harm[h] * 10;
            int sel = v->page == 0 && v->gen == g && v->harm == h;
            cv_rect(x, 20, 1, 83, RGB(150, 150, 150));
            cv_rect(x - 2, y - 2, 5, 5, sel ? RGB(255, 190, 0) : C_WHITE);
        }
        cv_rect(x0, 60, 112, 1, C_WHITE);
    }
    cv_blit(0, 0);
}

static void ui_switches(const rmi_panel_t *v)    /* zone 2: y 110..144 */
{
    static const uint8_t ON[RMI_NPRESET][3] = {
        {230, 40, 30}, {255, 130, 0}, {250, 210, 0}, {30, 100, 230}, {30, 170, 70}};
    static const char *const LAMP[7] = {"SYNC", "FM", "AM", "NOISE", "ARP", "HOLD", "SPLIT"};
    static const uint8_t LX[7] = {4, 42, 66, 92, 138, 168, 204};
    const rmi_patch_t *p = v->patch;
    int lit[7] = {p->sync, p->fm || p->fm_env, p->am, p->noise, p->arp_on, p->hold, rmi_split_active(p)};
    uint32_t g, i;
    cv_begin(240, 35, C_BLACK);
    for (g = 0; g < RMI_NGEN; g++)
        for (i = 0; i < RMI_NPRESET; i++) {
            int32_t x = (g ? 124 : 4) + (int32_t)i * 23;
            const uint8_t *c = ON[i];
            int on = p->gen[g].presets >> i & 1u;
            cv_rect(x, 2, 19, 16, on ? RGB(c[0], c[1], c[2]) : RGB(c[0] / 3, c[1] / 3, c[2] / 3));
            cv_rect(x, on ? 2 : 16, 19, 2, on ? C_WHITE : C_BLACK);
            cv_rect(x, on ? 16 : 2, 19, 2, RGB(70, 70, 70));
        }
    for (i = 0; i < 7u; i++)
        cv_text(LX[i], 20, &FONT_XS, LAMP[i], lit[i] ? RGB(255, 190, 0) : RGB(90, 90, 90));
    cv_blit(0, 110);
}

static void ui_small_knob(int32_t cx, int32_t cy, int v, int lo, int hi)
{
    int32_t t = (v - lo) * 127 / (hi - lo), k = t * 12 / 127, f = t * 12 % 127;
    int32_t x = k < 12 ? KNOB_X[k] + (KNOB_X[k + 1] - KNOB_X[k]) * f / 127 : KNOB_X[12];
    int32_t y = k < 12 ? KNOB_Y[k] + (KNOB_Y[k + 1] - KNOB_Y[k]) * f / 127 : KNOB_Y[12];
    ui_disc(cx, cy, 13, C_BLACK);
    cv_line(cx, cy, cx + x * 11 / 100, cy + y * 11 / 100, C_WHITE);
}

static void ui_controls(const rmi_panel_t *v)    /* zone 3: y 145..239 */
{
    static const char *const TAB[6] = {"OSC", "MOD", "FILT", "ENV", "LFO", "SEQ"};
    const rmi_ui_page_t *pg = &RMI_PAGE[v->page];
    const rmi_patch_t *p = v->patch;
    char t[24];
    uint32_t i;
    cv_begin(240, 95, UI_SILVER);
    for (i = 0; i < 6u; i++) {
        int32_t x = 3 + (int32_t)i * 39;
        cv_rect(x, 2, 40, 17, C_BLACK);
        if (pg->tab != i)
            cv_rect(x + 1, 3, 38, 15, UI_SILVER);
        ui_centred(x + 20, 3, TAB[i], pg->tab == i ? C_WHITE : C_BLACK);
    }
    ui_centred(120, 20, pg->title, C_BLACK);
    for (i = 0; i < 4u; i++) {
        int32_t cx = 30 + (int32_t)i * 60;
        int id = pg->id[i], val, lo = 0, hi = 127;
        const char *name;
        if (id == UI_NONE)
            continue;
        if (id >= 0) {
            val = rmi_get(p, id);
            lo = RMI_PARAM[id].min;
            hi = RMI_PARAM[id].max;
            name = RMI_PARAM[id].name;
            rmi_ui_value(p, id, t);
        } else {
            val = id == UI_HARM ? v->harm + 1 : id == UI_LEVEL ? p->gen[v->gen].harm[v->harm]
                  : p->gen[id == UI_VOL2 ? 1 : v->gen].level;
            lo = id == UI_HARM ? 1 : 0;
            hi = id == UI_HARM ? RMI_NHARM : RMI_STEPS;
            name = id == UI_HARM ? "HARM" : id == UI_LEVEL ? "LEVEL" : "VOLUME";
            ui_number(t, val);
        }
        ui_small_knob(cx, 50, val, lo, hi);
        ui_centred(cx, 63, name, C_BLACK);
        ui_centred(cx, 76, t, C_BLACK);
    }
    cv_blit(0, 145);
}

/* the slot line sits over zone 1's top edge, between the generator names */
static void ui_slot(const rmi_panel_t *v)
{
    char t[8];
    ui_number(t, v->slot + 1);
    cv_begin(132, 17, v->saving ? RGB(230, 40, 30) : C_BLACK);
    cv_text(2, 1, &FONT_XS, t, C_WHITE);
    cv_text(12, 1, &FONT_XS, v->saving ? "SAVE TO?" : RMI_SLOT_NAME[v->slot], C_WHITE);
    if (v->dirty)
        cv_text(122, 1, &FONT_XS, "*", RGB(255, 190, 0));
    cv_blit(54, 0);
}

void rmi_ui_draw_panel(const rmi_panel_t *v)
{
    ui_sliders(v);
    ui_slot(v);
    ui_switches(v);
    ui_controls(v);
}
