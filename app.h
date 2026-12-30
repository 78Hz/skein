/* SPDX-License-Identifier: MPL-2.0 */
/* SKEIN: the app's half of the contract with fm1-base. */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "SKEIN"
#define APP_SPLASH_RGB RGB(238, 228, 202)
#define APP_BLOCK 128u                   /* 2.9 ms */
#define APP_TOUCH
#define APP_OVERLOAD                     /* the render ran long: a voice fewer */
/* the store: the panel's calibration (the platform's), and SKEIN's own record at 0xB0000, which KIST, MASQUE and
 * GARDENIA leave alone (their settings and sounds are at 0xFC000 and 0xC0000 up) */
enum { OBJ_PANEL, OBJ_SOUNDS, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u, 0xB0000u}
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
