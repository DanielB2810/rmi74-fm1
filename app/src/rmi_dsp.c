/* SPDX-License-Identifier: MPL-2.0 */
#include "rmi_dsp.h"
#include "fastmath.h"

#define FS       44100.0f
#define SINE_N   1024
#define NSTACK   8
#define CTRL     32u                     /* control rate: every 32 samples, 0.73 ms */
#define TICK_HZ  (FS / 32.0f)
#define ENV_TOP  (1 << 24)

/* harmonic recipes in thousandths (approximations by instrument character) */
static const int16_t PRESET[RMI_NPRESET][RMI_NHARM] = {
    {1000, 20, 550, 30, 350, 30, 200, 20, 120, 15, 70, 10, 40, 5, 20, 0},
    {1000, 160, 60, 20, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1000, 750, 560, 420, 290, 190, 120, 75, 45, 25, 12, 0, 0, 0, 0, 0},
    {450, 550, 1000, 850, 750, 600, 450, 320, 260, 200, 160, 120, 90, 60, 40, 25},
    {1000, 924, 805, 653, 483, 308, 143, 0, 111, 185, 220, 218, 186, 132, 66, 0},
};

typedef struct { int32_t lvl; uint8_t stage; } env_t;          /* stage: 0 attack, 1 decay, 2 release */
typedef struct { int32_t att, dec, sus, rel; } adsr_t;

typedef struct {
    uint8_t stack[NSTACK];
    uint32_t depth;
    int note;
    int32_t pitch, target;               /* note << 16 */
    uint8_t gate;
    env_t env;
    int32_t amp, amp_step;               /* per sample ramp between control ticks, Q24 */
} voice_t;

static int16_t sine[SINE_N];
static uint32_t note_inc[129];
static int16_t cut_g[128];               /* one-pole coefficient, Q14 */
static int32_t env_att[128], env_coef[128];
static uint32_t lfo_inc[128], nrate_inc[128];

static int16_t table[RMI_NGEN][2][RMI_TABLE];
static volatile uint8_t front[RMI_NGEN];
static rmi_patch_t patch[2];             /* double buffered */
static volatile uint8_t cur_patch;

static voice_t voice[2];
static env_t fenv;
static uint32_t phase1, phase2, inc1, inc2, sync_q12, tick;
static int32_t bend;                     /* semitones << 16 */
static int32_t menv, menv_rise;
static uint32_t lfo_ph, sh_ph;
static int32_t sh_val;
static uint32_t rnd = 0x1974u;
static int32_t pk0, pk1, pk2;            /* pink filter */
static int32_t z1, z2, z3, z4;
static int32_t g_q14, res_q12, fm_now, am_now, trem_gain = 32767;

static uint32_t random32(void)
{
    rnd ^= rnd << 13;
    rnd ^= rnd >> 17;
    rnd ^= rnd << 5;
    return rnd;
}

void rmi_dsp_init(void)
{
    int i;
    for (i = 0; i < SINE_N; i++)
        sine[i] = (int16_t)(fm_sinf((float)i * (6.2831853f / SINE_N)) * 32767.0f);
    for (i = 0; i < 129; i++)
        note_inc[i] = (uint32_t)(440.0f * fm_exp2f((float)(i - 69) / 12.0f) * (4294967296.0f / FS));
    for (i = 0; i < 128; i++) {
        float x = (float)i / 127.0f;
        float g = 1.0f - fm_exp2f(-6.2831853f * 60.0f * fm_exp2f(x * 7.8f) / FS * 1.4426950f);
        float ticks = 0.002f * TICK_HZ * fm_exp2f(x * 11.0f);              /* 2 ms .. 4 s */
        cut_g[i] = (int16_t)(g * 16383.0f);
        env_att[i] = (int32_t)((float)ENV_TOP / ticks);
        env_coef[i] = (int32_t)(65536.0f * 3.0f / ticks);                  /* 95 % done in that time */
        if (env_coef[i] > 65535)
            env_coef[i] = 65535;
        lfo_inc[i] = (uint32_t)(0.1f * fm_exp2f(x * 7.64f) * (4294967296.0f / TICK_HZ));    /* 0.1..20 Hz */
        nrate_inc[i] = (uint32_t)(1.0f * fm_exp2f(x * 5.32f) * (4294967296.0f / TICK_HZ));  /* 1..40 Hz */
    }
    rmi_all_off();
}

static void build_table(int g, const rmi_gen_t *gen, int bits)
{
    int32_t a[RMI_NHARM], wave[RMI_TABLE], peak = 1000;
    int32_t full = bits == 10 ? 511 : 127, scale = bits == 10 ? 64 : 258;
    uint8_t back = (uint8_t)(front[g] ^ 1u);
    int h, p, i;

    for (h = 0; h < RMI_NHARM; h++) {
        a[h] = gen->harm[h] * (1000 / RMI_STEPS);
        for (p = 0; p < RMI_NPRESET; p++)
            if (gen->presets >> p & 1u)
                a[h] += PRESET[p][h];
    }
    for (i = 0; i < RMI_TABLE; i++) {
        int32_t s = 0;
        for (h = 0; h < RMI_NHARM; h++)
            s += (a[h] * sine[(i * (h + 1) * (SINE_N / RMI_TABLE)) & (SINE_N - 1)]) >> 15;
        wave[i] = s;
        if (s > peak)
            peak = s;
        else if (-s > peak)
            peak = -s;
    }
    for (i = 0; i < RMI_TABLE; i++)
        table[g][back][i] = (int16_t)((wave[i] * full / peak) * scale);
    front[g] = back;
}

void rmi_dsp_apply(const rmi_patch_t *p)
{
    uint8_t back = (uint8_t)(cur_patch ^ 1u);
    patch[back] = *p;
    build_table(0, &p->gen[0], p->bits);
    build_table(1, &p->gen[1], p->bits);
    cur_patch = back;
    rmi_mistress_set(&p->flanger);
}

const rmi_patch_t *rmi_dsp_patch(void) { return &patch[cur_patch]; }
int rmi_split_active(const rmi_patch_t *p) { return p->arp_on && p->split; }

/* ------------------------------------------------------------------- voices --- */
static void strike(voice_t *v)
{
    v->env.stage = 0;
    fenv.stage = 0;
    menv = 0;
    menv_rise = 1;
    tick = 0;                            /* react at once */
}

static void stack_remove(voice_t *v, int note)
{
    uint32_t i, j = 0;
    for (i = 0; i < v->depth; i++)
        if (v->stack[i] != note)
            v->stack[j++] = v->stack[i];
    v->depth = j;
}

void rmi_voice_on(int n, int note)
{
    voice_t *v = &voice[n];
    uint32_t i;
    int held;
    stack_remove(v, note);
    held = v->depth > 0;
    if (v->depth == NSTACK) {
        for (i = 1; i < NSTACK; i++)
            v->stack[i - 1] = v->stack[i];
        v->depth--;
    }
    v->stack[v->depth++] = (uint8_t)note;
    v->note = note;
    v->target = note << 16;
    v->gate = 1;
    if (!held || !patch[cur_patch].legato) {
        if (!held)
            v->pitch = v->target;        /* glide only between tied notes */
        strike(v);
    }
}

void rmi_voice_off(int n, int note)
{
    voice_t *v = &voice[n];
    stack_remove(v, note);
    if (v->depth) {
        v->note = v->stack[v->depth - 1];
        v->target = v->note << 16;
    } else {
        v->note = -1;
        v->gate = 0;
    }
}

void rmi_all_off(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        voice[i].depth = 0;
        voice[i].note = -1;
        voice[i].gate = 0;
        voice[i].env.lvl = 0;
        voice[i].amp = voice[i].amp_step = 0;
    }
    fenv.lvl = 0;
    z1 = z2 = z3 = z4 = 0;
    rmi_mistress_reset();
}

void rmi_pitch_bend(int bend14) { bend = (bend14 - 8192) * 16; }

/* ------------------------------------------------------------------ control --- */
static void env_tick(env_t *e, int gate, const adsr_t *a)
{
    int32_t goal, d, step;
    if (!gate)
        e->stage = 2;
    else if (e->stage == 2)
        e->stage = 0;
    if (e->stage == 0) {
        e->lvl += a->att;
        if (e->lvl >= ENV_TOP) {
            e->lvl = ENV_TOP;
            e->stage = 1;
        }
        return;
    }
    goal = e->stage == 1 ? a->sus : 0;
    d = e->lvl - goal;
    step = ((d >> 8) * (e->stage == 1 ? a->dec : a->rel)) >> 8;
    if (!step)                           /* finish instead of creeping */
        step = d > 4096 ? 4096 : d < -4096 ? -4096 : d;
    e->lvl -= step;
}

static void glide(voice_t *v, int amount)
{
    int32_t diff = v->target - v->pitch;
    if (!amount || (diff < 512 && diff > -512))
        v->pitch = v->target;
    else
        v->pitch += ((diff >> 8) * (8192 / (1 + amount * amount / 160))) >> 8;
}

/* note << 16 to a phase increment, without 64-bit multiplies (fm1-base docs/CPU.md) */
static uint32_t pitch_inc(int32_t p)
{
    int32_t n, frac;
    if (p < 0)
        p = 0;
    if (p > (127 << 16))
        p = 127 << 16;
    n = p >> 16;
    frac = (p >> 8) & 255;
    return note_inc[n] + ((note_inc[n + 1] - note_inc[n]) >> 8) * (uint32_t)frac;
}

static void control(const rmi_patch_t *p)
{
    int split = rmi_split_active(p);
    adsr_t a = {env_att[p->aa], env_coef[p->ad], p->as * (ENV_TOP / 127), env_coef[p->ar]};
    adsr_t f = {env_att[p->fa], env_coef[p->fd], p->fs * (ENV_TOP / 127), env_coef[p->fr]};
    int32_t lfo, vib, p1, p2, cut, i;

    for (i = 0; i < 2; i++) {
        glide(&voice[i], p->glide);
        env_tick(&voice[i].env, voice[i].gate, &a);
        voice[i].amp_step = (voice[i].env.lvl - voice[i].amp) / (int32_t)CTRL;
    }
    env_tick(&fenv, voice[0].gate || (split && voice[1].gate), &f);

    if (menv_rise) {                     /* ~3 ms attack, then exponential decay */
        menv += 32767 / 4;
        if (menv >= 32767) {
            menv = 32767;
            menv_rise = 0;
        }
    } else {
        menv -= (menv * (23777 / (5 + p->bite * 2))) >> 15;
    }

    lfo_ph += lfo_inc[p->lfo_rate];
    lfo = (int32_t)(lfo_ph >> 16);
    lfo = lfo < 32768 ? lfo * 2 - 32767 : (65535 - lfo) * 2 - 32767;      /* triangle */

    sh_ph += nrate_inc[p->nrate];
    if (sh_ph < nrate_inc[p->nrate])
        sh_val = (int32_t)(random32() >> 16) - 32768;

    vib = ((lfo >> 2) * (p->vib * 258)) >> 13;                            /* up to half a semitone */
    p1 = voice[0].pitch + bend + vib;
    p2 = (split ? voice[1].pitch : voice[0].pitch) + bend + vib + p->semi2 * 65536 + (p->cents2 * 65536) / 100
         + ((p->pitch_env * menv) << 1);
    inc1 = pitch_inc(p1);
    inc2 = pitch_inc(p2);
    sync_q12 = inc2 / ((inc1 >> 12) | 1u);

    cut = p->cutoff + ((p->filt_env * (fenv.lvl >> 9)) >> 15) + ((lfo * p->sweep) >> 16)
          + ((sh_val * p->nmod) >> 16);
    g_q14 = cut_g[cut < 0 ? 0 : cut > 127 ? 127 : cut];
    res_q12 = p->reso * 116;
    fm_now = split ? 0 : p->fm * 128 + ((p->fm_env * menv) >> 8);
    am_now = split ? 0 : p->am * 258;
    trem_gain = 32767 - (((32767 - lfo) >> 1) * p->trem >> 7);
}

static inline int32_t soft_clip(int32_t x)          /* cubic */
{
    if (x > 32767)
        x = 32767;
    if (x < -32767)
        x = -32767;
    return (x * (49152 - (((x * x) >> 15) >> 1))) >> 15;
}

void rmi_dsp_render(int32_t *mono, uint32_t n)
{
    const rmi_patch_t *p = &patch[cur_patch];
    const int16_t *t1 = table[0][front[0]], *t2 = table[1][front[1]];
    int32_t l1 = p->gen[0].level, l2 = p->gen[1].level;
    int split = rmi_split_active(p);
    int sync = p->sync && !split;
    uint32_t i;

    for (i = 0; i < n; i++) {
        int32_t s1, s2, a1, a2, in, out, white, noise, lp, bp, hp, m;

        if (tick == 0u) {
            control(p);
            tick = CTRL;
        }
        tick--;
        voice[0].amp += voice[0].amp_step;
        voice[1].amp += voice[1].amp_step;
        a1 = voice[0].amp >> 9;          /* Q15 */
        a2 = split ? voice[1].amp >> 9 : a1;

        phase1 += inc1;
        phase2 += inc2;
        if (sync && phase1 < inc1)
            phase2 = (phase1 >> 12) * sync_q12;

        s1 = t1[phase1 >> 25];           /* no interpolation: the digital grain */
        s2 = t2[(phase2 + (uint32_t)(s1 * fm_now)) >> 25];
        if (am_now)                      /* generator 1 moves generator 2's level */
            s2 = (s2 * (32767 - (am_now >> 1) + ((s1 * am_now) >> 16))) >> 15;

        white = (int32_t)(random32() >> 16) - 32768;
        pk0 += (white - pk0) >> 9;
        pk1 += (white - pk1) >> 5;
        pk2 += (white - pk2) >> 2;
        noise = p->pink ? pk0 * 4 + pk1 * 2 + pk2 : white >> 1;

        m = a1 > a2 ? a1 : a2;
        in = (((s1 * a1) >> 15) * l1 + ((s2 * a2) >> 15) * l2) >> 4;
        in += (((noise * m) >> 15) * p->noise) >> 8;
        in = soft_clip((in >> 1) - ((z4 * res_q12) >> 12));

        z1 += ((in - z1) * g_q14) >> 14;
        z2 += ((z1 - z2) * g_q14) >> 14;
        z3 += ((z2 - z3) * g_q14) >> 14;
        z4 += ((z3 - z4) * g_q14) >> 14;

        lp = z4;                         /* pole mixing: the three outputs of one ladder */
        if (p->fmode) {
            bp = (z2 - 2 * z3 + z4) * 4;
            if (p->fmode <= 64) {
                out = lp + (((bp - lp) >> 2) * p->fmode >> 4);
            } else {
                hp = in - 4 * z1 + 6 * z2 - 4 * z3 + z4;
                out = bp + (((hp - bp) >> 3) * (p->fmode - 64) >> 3);
            }
        } else {
            out = lp;
        }
        out = out > 65535 ? 65535 : out < -65535 ? -65535 : out;
        out = soft_clip((out * (4096 + (res_q12 >> 1))) >> 12);
        mono[i] = (out * trem_gain) >> 15;
    }
}

int rmi_note(int v) { return voice[v].note; }
int32_t rmi_pitch_q16(int v) { return voice[v].pitch; }
