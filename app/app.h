/* SPDX-License-Identifier: MPL-2.0 */
/* The app's half of the fm1-base contract. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "RMI-74"
#define APP_SPLASH_RGB RGB(200, 204, 208)
#define APP_BLOCK 256u                   /* 5.8 ms at 44.1 kHz */
#define APP_SPLASH                       /* app_splash() draws the name plate */

enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}

void app_splash(void);
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
