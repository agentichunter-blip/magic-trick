/* From ModRetro's oss-chromatic-console-mcu v4.6 (GPL-3.0). */
#pragma once

#include "osd_shared.h"
#include "settings.h"

typedef uint8_t GBCColorTempLevel_t;

OSD_Result_t GBCColorTemp_Draw(void* arg);
OSD_Result_t GBCColorTemp_OnButton(const Button_t Button, const ButtonState_t State, void* arg);
OSD_Result_t GBCColorTemp_OnTransition(void* arg);

GBCColorTempLevel_t GBCColorTemp_GetLevel(void);
void GBCColorTemp_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);

// Sync level from external runtime sources (e.g. FPGA hotkeys) and persist it.
void GBCColorTemp_Update(GBCColorTempLevel_t level);

// Helper for restoring persisted value without forcing a draw.
OSD_Result_t GBCColorTemp_ApplySetting(const SettingValue_t* pValue);

/* COLOR TEMP for original Game Boy games: its own level, together with the palettes and
 * off while GB SCREEN is on. */
OSD_Result_t GBColorTemp_Draw(void* arg);
OSD_Result_t GBColorTemp_OnButton(const Button_t Button, const ButtonState_t State, void* arg);
OSD_Result_t GBColorTemp_OnTransition(void* arg);
OSD_Result_t GBColorTemp_ApplySetting(const SettingValue_t* pValue);
void GBColorTemp_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);

/* The first sprite palette's message with the level in spare bits. */
uint64_t GBColorTemp_Object0(uint64_t Palette);
