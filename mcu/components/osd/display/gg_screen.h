#pragma once

/* Game Gear picture: FULL (1:1, all 160x144 pixels, the default) or 4:3 (160x120
 * with black bars, the shape a Game Gear's own screen gives it). Its own setting,
 * not SCREEN FIT: someone with SCREEN FIT on STRETCH for Lynx or Master System
 * must not get bars in Game Gear games. */

#include <stdbool.h>
#include "osd_shared.h"
#include "settings.h"

typedef enum GgScreenMode
{
    kGgScreenMode_Full,
    kGgScreenMode_4x3,
    kNumGgScreenModes,
} GgScreenMode_t;

OSD_Result_t GgScreen_Draw(void *arg);
OSD_Result_t GgScreen_OnButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t GgScreen_OnTransition(void *arg);
OSD_Result_t GgScreen_ApplySetting(SettingValue_t const *const pValue);
void GgScreen_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);
void GgScreen_RegisterIsGameGearCb(bool (*fnIsGameGear)(void));
bool GgScreen_IsShown(void);    /* only in a Game Gear game */

/* System control bit 15, whose meaning depends on the loaded game: 4:3 for a
 * Game Gear game, SCREEN FIT (STRETCH) for every other system. */
bool GgScreen_PictureBit(bool GameGearGame);
