/* SPDX-License-Identifier: MPL-2.0 */
/* RMI-74: controls, MIDI, the eight patch slots, name plate and screens. */
#include "rmi_dsp.h"
#include "rmi_arp.h"
#include "rmi_ui.c"

#define SET_MAGIC  0x524D4934u           /* "RMI4" */
#define SPLASH_MS  2000u
#define POPUP_MS   900u
#define EVQ        64u
#define CHUNK      64u                   /* the arpeggiator's time step: 1.5 ms */

typedef struct {                         /* one store object: the eight slots */
    uint32_t magic;
    uint8_t slot;
    int8_t octave;
    uint8_t rsv[2];
    rmi_patch_t patch[RMI_SLOTS];
} bank_t;

_Static_assert(sizeof(bank_t) <= PLAT_STORE_MAX, "the bank must fit one store object");

static bank_t bank;
static rmi_patch_t edit;                 /* what plays and is edited */
static uint8_t set_dirty;

static struct {
    uint32_t keys, btn, splash_t0, popup_until, curve_t;
    uint8_t gen, harm, redraw, flanger_page, knob, page, saving, dest;
    int8_t key_note[NKEYS];
    char msg[2][24];
} ui;

/* ---------------------------------------------- events: main loop -> audio --- */
enum { EV_OFF, EV_ON, EV_RESET };
static volatile uint16_t evq[EVQ];
static volatile uint32_t ev_head, ev_tail;

static void post(int kind, int note)
{
    uint32_t h = ev_head;
    if (h - ev_tail >= EVQ)
        return;
    evq[h % EVQ] = (uint16_t)(kind << 8 | note);
    ev_head = h + 1u;
}

static void silence(void)
{
    rmi_arp_reset();
    rmi_all_off();
}

static void events_in(void)              /* audio interrupt */
{
    uint32_t pkt;
    int port;
    while (ev_tail != ev_head) {
        uint16_t e = evq[ev_tail % EVQ];
        ev_tail++;
        if (e >> 8 == EV_ON)
            rmi_key_on(e & 127);
        else if (e >> 8 == EV_OFF)
            rmi_key_off(e & 127);
        else
            silence();
    }
    while (plat_midi_in(&pkt, &port)) {  /* USB and TRS */
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st >= 0xF8u) {
            if (st == 0xF8u)
                rmi_midi_clock();
            else if (st == 0xFAu || st == 0xFBu || st == 0xFCu)
                rmi_midi_transport((int)st);
            continue;
        }
        switch (st & 0xF0u) {
        case 0x90u:
            if (d2)
                rmi_key_on((int)d1);
            else
                rmi_key_off((int)d1);
            break;
        case 0x80u:
            rmi_key_off((int)d1);
            break;
        case 0xE0u:
            rmi_pitch_bend((int)(d1 | d2 << 7));
            break;
        case 0xB0u:
            if (d1 == 120u || d1 == 123u)
                silence();
            break;
        default:
            break;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static int32_t mono[APP_BLOCK];
    uint32_t i, m = n > APP_BLOCK ? APP_BLOCK : n;
    events_in();
    for (i = 0; i < m; i += CHUNK) {
        uint32_t c = m - i < CHUNK ? m - i : CHUNK;
        rmi_arp_run(c);
        rmi_dsp_render(mono + i, c);
    }
    rmi_mistress_process(mono, m);
    for (i = 0; i < n; i++) {
        int32_t v = i < m ? (mono[i] * (int32_t)master_q12) >> 5 : 0;    /* to 24-bit */
        lr[2 * i] = v;
        lr[2 * i + 1] = v;
    }
}

void app_panic(void) { silence(); }

/* ------------------------------------------------------------- patches --- */
static void apply(void) { rmi_dsp_apply(&edit); }

static void changed(void)
{
    set_dirty = 1;
    ui.redraw = 1;
    apply();
}

static void defaults(void)
{
    int i;
    bank.magic = SET_MAGIC;
    bank.slot = 0;
    bank.octave = 0;
    bank.rsv[0] = bank.rsv[1] = 0;
    for (i = 0; i < RMI_SLOTS; i++)
        rmi_factory_patch(&bank.patch[i], i);
}

static int valid(void)
{
    int i;
    if (bank.magic != SET_MAGIC || bank.slot >= RMI_SLOTS || bank.octave < -2 || bank.octave > 2)
        return 0;
    for (i = 0; i < RMI_SLOTS; i++)
        if (!rmi_patch_valid(&bank.patch[i]))
            return 0;
    return 1;
}

void app_init(void)
{
    rmi_mistress_init();
    rmi_dsp_init();
    if (plat_store_load(OBJ_SETTINGS, &bank, sizeof bank) != (int)sizeof bank || !valid())
        defaults();
    edit = bank.patch[bank.slot];
    apply();
}

/* -------------------------------------------------------------------- splash --- */
static void centred(int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text((int32_t)(cv_w - (uint32_t)text_w(f, s)) / 2, y, f, s, c);
}

/* square-cut 1970s letters: rectangles {x, y, w, h} on a 44 x 48 cell */
static void letter(int32_t x0, int32_t y0, const uint8_t (*r)[4], uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        lcd_fill((uint32_t)(x0 + r[i][0]), (uint32_t)(y0 + r[i][1]), r[i][2], r[i][3], C_BLACK);
}

void app_splash(void)
{
    static const uint8_t R[][4] = {
        {0, 0, 11, 48}, {11, 0, 33, 10}, {33, 10, 11, 12}, {11, 22, 33, 9}, {25, 31, 11, 8}, {31, 39, 13, 9}};
    static const uint8_t M[][4] = {
        {0, 0, 11, 48}, {43, 0, 11, 48}, {11, 0, 8, 14}, {35, 0, 8, 14}, {19, 8, 16, 18}};
    static const uint8_t I[][4] = {{0, 0, 13, 48}};
    const uint16_t silver = RGB(200, 204, 208);

    ui.splash_t0 = plat_ms();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    lcd_fill(4, 50, 232, 140, silver);
    /* double black frame */
    lcd_fill(9, 55, 222, 3, C_BLACK);
    lcd_fill(9, 182, 222, 3, C_BLACK);
    lcd_fill(9, 55, 3, 130, C_BLACK);
    lcd_fill(228, 55, 3, 130, C_BLACK);
    lcd_fill(15, 61, 210, 1, C_BLACK);
    lcd_fill(15, 178, 210, 1, C_BLACK);
    lcd_fill(15, 61, 1, 118, C_BLACK);
    lcd_fill(224, 61, 1, 118, C_BLACK);
    letter(52, 72, R, sizeof R / sizeof R[0]);
    letter(108, 72, M, sizeof M / sizeof M[0]);
    letter(175, 72, I, 1);

    cv_begin(200, 44, silver);
    centred(2, &FONT_B, "HARMONIC", C_BLACK);
    centred(22, &FONT_B, "SYNTHESIZER", C_BLACK);
    cv_blit(20, 130);
    lcd_sync();
}

/* ------------------------------------------------------------------------ UI --- */
static const char *const PRESET_NAME[RMI_NPRESET] = {"CLARINET", "FLUTE", "HORN", "REED", "PULSE"};
static const uint8_t PB[RMI_NPRESET] = {B_REC, B_SEL, B_ENV, B_LFO, B_EDIT};

static void copy(char *d, const char *s)
{
    uint32_t i;
    for (i = 0; i < 23u && s && s[i]; i++)
        d[i] = s[i];
    d[i] = 0;
}

void app_say(const char *a, const char *b)
{
    copy(ui.msg[0], a);
    copy(ui.msg[1], b);
    ui.popup_until = plat_ms() + POPUP_MS;
    ui.redraw = 1;
}

static void say_param(int id)
{
    char t[8];
    rmi_ui_value(&edit, id, t);
    app_say(RMI_PARAM[id].name, t);
}

static void say_number(const char *what, int v)
{
    char t[3] = {(char)('0' + v / 10), (char)('0' + v % 10), 0};
    app_say(what, v < 10 ? t + 1 : t);
}

static void step_param(int id, int detents)
{
    if (rmi_step(&edit, id, detents)) {
        if (id == P_ARP || id == P_SPLIT)
            post(EV_RESET, 0);           /* no note stays behind when the routing changes */
        changed();
    }
    say_param(id);
}

static void load_slot(int slot)
{
    bank.slot = (uint8_t)slot;
    edit = bank.patch[slot];
    set_dirty = 0;
    post(EV_RESET, 0);
    apply();
    say_number(RMI_SLOT_NAME[slot], slot + 1);
}

static void save_slot(int slot)
{
    rmi_patch_t old = bank.patch[slot];
    uint8_t old_slot = bank.slot;
    bank.patch[slot] = edit;
    bank.slot = (uint8_t)slot;
    if (plat_store_save(OBJ_SETTINGS, &bank, sizeof bank) == 0) {
        set_dirty = 0;
        say_number("SAVED IN SLOT", slot + 1);
    } else {
        bank.patch[slot] = old;
        bank.slot = old_slot;
        app_say("SAVE", "FAILED");
    }
}

static void keys_in(void)
{
    uint32_t keys = plat_keys(), k;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int note = 53 + (int)k + 12 * bank.octave;       /* key 0 = F3 */
            ui.key_note[k] = (int8_t)note;
            post(EV_ON, note);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | 100u << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            int note = ui.key_note[k];                       /* survives an octave change */
            post(EV_OFF, note);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
        }
    }
    ui.keys = keys;
}

static void buttons_in(void)
{
    uint32_t btn = plat_buttons(), down = btn & ~ui.btn, p;
    ui.btn = btn;
    if (down)
        ui.redraw = 1;
    if (down >> B_SAVE & 1u) {           /* SAVE, choose with PRESET, SAVE */
        if (ui.saving) {
            ui.saving = 0;
            save_slot(ui.dest);
        } else {
            ui.saving = 1;
            ui.flanger_page = 0;
            ui.dest = bank.slot;
        }
    }
    if (down >> B_FX & 1u) {             /* the effects page, and back */
        ui.saving = 0;
        ui.flanger_page ^= 1u;
        ui.popup_until = 0;
    }
    if (down >> B_HOME & 1u) {
        ui.saving = 0;                   /* cancel a save, or leave the effects page */
        ui.flanger_page = 0;
        ui.popup_until = 0;
    }
    if (down >> B_ARP & 1u)
        step_param(P_ARP, edit.arp_on ? -1 : 1);
    if (down >> B_SEQ & 1u)
        step_param(P_HOLD, edit.hold ? -1 : 1);
    if (down >> B_OCTDN & 1u || down >> B_OCTUP & 1u) {
        int o = clamp(bank.octave + (down >> B_OCTUP & 1u ? 1 : -1), -2, 2);
        bank.octave = (int8_t)o;
        app_say("OCTAVE", o == -2 ? "-2" : o == -1 ? "-1" : o == 0 ? "0" : o == 1 ? "+1" : "+2");
    }
    if (ui.flanger_page) {
        if (rmi_ui_mistress_input(&edit.flanger, &ui.knob, down))
            changed();
        return;
    }
    if (down >> B_PLAY & 1u)
        step_param(P_FLON, edit.flanger.enabled ? -1 : 1);
    for (p = 0; p < RMI_NPRESET; p++)
        if (down >> PB[p] & 1u) {
            edit.gen[ui.gen].presets ^= (uint8_t)(1u << p);
            changed();
            app_say(PRESET_NAME[p], edit.gen[ui.gen].presets >> p & 1u ? "ON" : "OFF");
        }
    if (down >> B_GLO & 1u) {
        ui.gen ^= 1u;
        app_say("GENERATOR", ui.gen ? "2" : "1");
    }
}

static void knob(int id, int e)
{
    rmi_gen_t *g = &edit.gen[id == UI_VOL2 ? 1 : ui.gen];
    if (id >= 0) {
        step_param(id, e);
    } else if (id == UI_HARM) {
        ui.harm = (uint8_t)clamp(ui.harm + e, 0, RMI_NHARM - 1);
        say_number("HARMONIC", ui.harm + 1);
    } else if (id == UI_LEVEL) {
        g->harm[ui.harm] = (uint8_t)clamp(g->harm[ui.harm] + e, 0, RMI_STEPS);
        changed();
        say_number("LEVEL", g->harm[ui.harm]);
    } else if (id != UI_NONE) {
        g->level = (uint8_t)clamp(g->level + e, 0, RMI_STEPS);
        changed();
        say_number("VOLUME", g->level);
    }
}

static void encoders_in(void)            /* panel page */
{
    int32_t e, i;
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (ui.saving) {
            ui.dest = (uint8_t)clamp(ui.dest + e, 0, RMI_SLOTS - 1);
            say_number(RMI_SLOT_NAME[ui.dest], ui.dest + 1);
        } else {
            int slot = clamp(bank.slot + e, 0, RMI_SLOTS - 1);
            if (slot != bank.slot)
                load_slot(slot);
        }
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        ui.page = (uint8_t)clamp(ui.page + e, 0, UI_PAGES - 1);
        ui.popup_until = 0;
        ui.redraw = 1;
    }
    if ((e = plat_enc(EN_ALGO)) != 0)
        step_param(P_CUTOFF, e);
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + i)) != 0)
            knob(RMI_PAGE[ui.page].id[i], e);
}

static void input(void)
{
    uint32_t p, lit = ui.saving || set_dirty ? 1u << B_SAVE : 0u;
    keys_in();
    buttons_in();
    if (!ui.flanger_page) {
        encoders_in();
        for (p = 0; p < RMI_NPRESET; p++)
            if (edit.gen[ui.gen].presets >> p & 1u)
                lit |= 1u << PB[p];
    }
    if (edit.flanger.enabled)
        lit |= 1u << B_PLAY;
    if (ui.flanger_page)
        lit |= 1u << B_FX;
    if (edit.arp_on)
        lit |= 1u << B_ARP;
    if (edit.hold)
        lit |= 1u << B_SEQ;
    plat_glow(1);
    plat_leds(lit, ui.keys);
}

void app_input_only(void)
{
    if (plat_ms() - ui.splash_t0 >= SPLASH_MS)
        input();
}

static void draw_popup(void)
{
    cv_begin(180, 58, RGB(200, 204, 208));
    cv_rect(3, 3, 174, 52, C_BLACK);
    centred(9, &FONT_B, ui.msg[0], C_WHITE);
    centred(31, &FONT_B, ui.msg[1], C_WHITE);
    cv_blit(30, 30);
}

void app_ui_init(void)
{
    ui.redraw = 1;
    ui.keys = 0;
    ui.btn = plat_buttons();
}

void app_frame(void)                     /* redraws only on a change; audio runs in its interrupt */
{
    static uint8_t showing_splash = 1;
    uint32_t now = plat_ms();
    if (showing_splash) {
        if (now - ui.splash_t0 < SPLASH_MS)
            return;
        showing_splash = 0;
        lcd_fill(0, 0, 240, 240, C_BLACK);
        ui.redraw = 1;
    }
    input();
    if (ui.popup_until && now >= ui.popup_until) {
        ui.popup_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        if (ui.flanger_page) {
            rmi_ui_draw_mistress_pedal(&edit.flanger, ui.knob);
        } else {
            rmi_panel_t v = {&edit, ui.gen, ui.harm, ui.page, ui.saving ? ui.dest : bank.slot,
                             set_dirty, ui.saving};
            rmi_ui_draw_panel(&v);
        }
        if (ui.popup_until)
            draw_popup();
    } else if (ui.flanger_page && !ui.popup_until && edit.flanger.enabled && now - ui.curve_t >= 40u) {
        ui.curve_t = now;                /* 25 fps, the top strip only */
        rmi_ui_draw_mistress_curve(&edit.flanger);
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    static const struct { const char *name; int id; } PARAMS[] = {
        {"sync", P_SYNC}, {"semi", P_SEMI}, {"arp", P_ARP}, {"hold", P_HOLD}, {"split", P_SPLIT},
        {"cutoff", P_CUTOFF}, {"flanger", P_FLON}, {"rate", P_FLRATE}, {"still", P_FLSTILL}, {"attack", P_AA}};
    uint32_t i;
    for (i = 0; i < sizeof PARAMS / sizeof PARAMS[0]; i++)
        if (!strcmp(what, PARAMS[i].name)) {
            *got = rmi_get(&edit, PARAMS[i].id);
            return 1;
        }
    if (!strcmp(what, "note"))
        *got = rmi_note(RMI_VOICE_A);
    else if (!strcmp(what, "noteb"))
        *got = rmi_note(RMI_VOICE_B);
    else if (!strcmp(what, "slot"))
        *got = bank.slot;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "flpage"))
        *got = ui.flanger_page;
    else if (!strcmp(what, "chord"))
        *got = (int)rmi_arp_count();
    else if (!strcmp(what, "steps"))
        *got = (int)rmi_arp_steps();
    else if (!strcmp(what, "external"))
        *got = rmi_arp_external();
    else if (!strcmp(what, "presets1"))
        *got = edit.gen[0].presets;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else
        return 0;
    return 1;
}
#endif
