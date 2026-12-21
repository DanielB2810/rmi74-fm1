/* SPDX-License-Identifier: MPL-2.0 */
/* Engine tests on the computer: arpeggio order, split, every factory patch and extreme settings. */
#include <stdio.h>
#include "rmi_dsp.h"
#include "rmi_arp.h"

static int fails;
static int32_t buf[64];
static void check(int ok, const char *what)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

static void run(uint32_t blocks, int *peak)
{
    uint32_t b, i;
    for (b = 0; b < blocks; b++) {
        rmi_arp_run(64);
        rmi_dsp_render(buf, 64);
        rmi_mistress_process(buf, 64);
        for (i = 0; i < 64; i++) {
            int a = buf[i] < 0 ? -buf[i] : buf[i];
            if (peak && a > *peak)
                *peak = a;
        }
    }
}

static void silence(void)
{
    rmi_arp_reset();
    rmi_all_off();
}

int main(void)
{
    rmi_patch_t p;
    int i, k, peak, order[6], n = 0;

    rmi_mistress_init();
    rmi_dsp_init();

    for (i = 0; i < RMI_SLOTS; i++) {
        rmi_factory_patch(&p, i);
        check(rmi_patch_valid(&p), "factory patch in range");
        rmi_dsp_apply(&p);
        silence();
        peak = 0;
        rmi_key_on(48);
        run(700, &peak);
        check(peak > 500 && peak <= 32768, "factory patch sounds");
        rmi_key_off(48);
    }

    rmi_init_patch(&p);
    p.arp_on = 1;
    p.split = 0;
    p.arp_rate = 90;
    rmi_dsp_apply(&p);
    silence();
    rmi_key_on(64);
    rmi_key_on(57);
    rmi_key_on(60);
    for (i = 0, k = -1; i < 4000 && n < 6; i++) {
        run(1, 0);
        if ((int)rmi_arp_steps() != k && rmi_note(RMI_VOICE_A) >= 0) {
            k = (int)rmi_arp_steps();
            order[n++] = rmi_note(RMI_VOICE_A);
        }
    }
    check(n == 6 && order[0] == 57 && order[1] == 60 && order[2] == 64 && order[3] == 57, "up order");

    p.arp_mode = 1;
    rmi_dsp_apply(&p);
    for (i = 0, k = -1, n = 0; i < 40000; i++) {
        run(1, 0);
        if (rmi_note(RMI_VOICE_A) >= 0 && rmi_note(RMI_VOICE_A) != k) {
            k = rmi_note(RMI_VOICE_A);
            n |= k == 57 ? 1 : k == 60 ? 2 : k == 64 ? 4 : 8;
        }
    }
    check(n == 7, "random plays the chord's notes, all of them, no others");

    /* extremes: nothing leaves the 16-bit range, and it falls silent afterwards */
    for (i = 0; i < P_COUNT; i++)
        *((int8_t *)&p + RMI_PARAM[i].off) = RMI_PARAM[i].max;
    p.arp_on = 0;
    p.flanger.enabled = false;
    for (k = 0; k < 2; k++) {
        p.fmode = (int8_t)(k ? 127 : 64);
        p.ar = 20;
        p.fr = 20;
        rmi_dsp_apply(&p);
        silence();
        peak = 0;
        for (i = 24; i <= 108; i += 12) {
            rmi_key_on(i);
            run(200, &peak);
            rmi_key_off(i);
        }
        check(peak > 1000 && peak <= 32768, k ? "high-pass at maximum settings" : "band-pass at maximum settings");
        run(2000, 0);
        peak = 0;
        run(20, &peak);
        check(peak < 64, "silent after release");
    }

    printf(fails ? "DSP TESTS FAILED\n" : "dsp: all passed\n");
    return fails != 0;
}
