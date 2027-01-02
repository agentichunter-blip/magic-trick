#pragma once

/* GB SCREEN (1989 MODE in MCU 1.0.0-beta.31): an old screen for original Game Boy games.
 * 1989 is the first Game Boy (soft green shades with no true black), POCKET the Game Boy
 * Pocket (greenish gray); both come with trails in the Game Boy core (vid_system_top.v). It
 * replaces the palette and FRAME BLEND while it is on and leaves both settings alone.
 * Menu+A+B switches the last look off and on. */

#include <stdbool.h>
#include <stdint.h>
#include "osd_shared.h"
#include "settings.h"

typedef enum GbLook { kGbLook_Off, kGbLook_1989, kGbLook_Pocket, kNumGbLooks } GbLook_t;

typedef struct GbLookKeys { bool Armed, Cancelled; uint32_t Last; } GbLookKeys_t;

OSD_Result_t GbLook_Draw(void *arg);
OSD_Result_t GbLook_OnButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t GbLook_OnTransition(void *arg);
OSD_Result_t GbLook_ApplySetting(SettingValue_t const *const pValue);
void GbLook_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);

bool GbLook_IsOn(void);
void GbLook_Set(bool On);    /* on: the last look used */
/* CROSSTALK, a row of its own while a look is on: the faint shadow below dark areas. */
OSD_Result_t GbLook_DrawCrosstalk(void *arg);
OSD_Result_t GbLook_OnCrosstalkButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t GbLook_OnCrosstalkTransition(void *arg);
OSD_Result_t GbLook_ApplyCrosstalk(SettingValue_t const *const pValue);
/* GRAIN, likewise: light dots are a little uneven, as the paper behind an old screen. */
OSD_Result_t GbLook_DrawGrain(void *arg);
OSD_Result_t GbLook_OnGrainButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t GbLook_OnGrainTransition(void *arg);
OSD_Result_t GbLook_ApplyGrain(SettingValue_t const *const pValue);

void GbLook_Leave(void);    /* the user picked a palette or a blend: show that */

/* True once when Menu+A+B was pressed with the menu closed and everything is released again.
 * Any other button cancels it (Menu+A+B+Start+Select is the reset). Raw: kRxCmd_Buttons. */
bool GbLook_Keys(GbLookKeys_t *pKeys, uint16_t Raw, uint32_t Now_ms);

/* The palette message (bits as Pal_GetColor) with the look in a spare bit. */
uint64_t GbLook_Background(uint64_t Palette);
uint64_t GbLook_Object(uint64_t Palette);
uint64_t GbLook_Object1(uint64_t Palette);   /* the second sprite palette: also carries CROSSTALK OFF and GRAIN OFF */

/* Test command: gblook 0|1|2 | gblook pal C0 C1 C2 C3 (RGB888, lightest first). */
int GbLook_Console(int argc, char **argv);
