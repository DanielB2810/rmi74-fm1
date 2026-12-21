/* SPDX-License-Identifier: MPL-2.0 */
#include "rmi_fx_mistress.h"
#include "fastmath.h"

#define LINE   256u                      /* power of two, > 4.5 ms */
#define D_MIN  ((uint32_t)(0.0004f * RMI_MST_FS * 65536.0f))
#define D_MAX  ((uint32_t)(0.0045f * RMI_MST_FS * 65536.0f))

static int16_t line[LINE];
static uint32_t wr, lfo, delay = D_MIN;
static uint32_t rate_inc[128];
static int32_t wet;                      /* 0..32767, ramps so that switching does not click */
static volatile rmi_mistress_params_t par;

static inline int32_t sat16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

void rmi_mistress_reset(void)
{
    uint32_t i;
    for (i = 0; i < LINE; i++)
        line[i] = 0;
}

void rmi_mistress_init(void)
{
    int i;
    for (i = 0; i < 128; i++)            /* exponential: 0.1 Hz * 80^(i/127) */
        rate_inc[i] = (uint32_t)(0.1f * fm_exp2f((float)i * (6.3219f / 127.0f)) * (4294967296.0f / RMI_MST_FS));
    rmi_mistress_reset();
}

void rmi_mistress_set(const rmi_mistress_params_t *p)
{
    par.rate = p->rate & 127u;
    par.range = p->range & 127u;
    par.color = p->color & 127u;
    par.filter_matrix = p->filter_matrix;
    par.enabled = p->enabled;
}

void rmi_mistress_process(int32_t *io, uint32_t n)
{
    uint32_t inc = rate_inc[par.rate];
    uint32_t depth = par.range * 258u;                   /* 0..32766, Q15 */
    int32_t fb = par.color * 232;                        /* 0..~0.9, Q15 */
    int32_t makeup = 32767 - (fb >> 1);
    int32_t target_wet = par.enabled ? 32767 : 0;
    int still = par.filter_matrix;
    uint32_t span = (D_MAX - D_MIN) >> 15;
    uint32_t i;

    for (i = 0; i < n; i++) {
        int32_t x = io[i], a, b, y, mix;
        uint32_t tri, pos, target, di, frac;

        if (still) {
            target = D_MIN + span * depth;
        } else {
            lfo += inc;
            tri = lfo >> 16;                             /* 0..65535 */
            tri = tri < 32768u ? tri : 65535u - tri;     /* triangle 0..32767 */
            pos = (tri * depth) >> 15;                   /* 0..depth */
            target = D_MIN + span * pos;
        }
        delay += (uint32_t)(((int32_t)(target - delay)) >> 7);   /* no zipper noise */

        di = delay >> 16;
        frac = (delay & 0xFFFFu) >> 1;
        a = line[(wr - di) & (LINE - 1u)];
        b = line[(wr - di - 1u) & (LINE - 1u)];
        y = a + (((b - a) * (int32_t)frac) >> 15);       /* linear sub-sample interpolation */

        line[wr & (LINE - 1u)] = (int16_t)sat16((x >> 1) + ((y * fb) >> 15));
        wr++;

        if (wet < target_wet)
            wet = wet + 64 > target_wet ? target_wet : wet + 64;
        else if (wet > target_wet)
            wet = wet - 64 < target_wet ? target_wet : wet - 64;
        if (wet) {
            mix = sat16((x + ((y * makeup) >> 14)) >> 1);
            io[i] = x + ((((mix - x) >> 2) * wet) >> 13);
        }
    }
}

uint32_t rmi_mistress_delay_q16(void) { return delay; }
