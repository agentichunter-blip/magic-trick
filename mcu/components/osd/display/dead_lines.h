#pragma once

/* DEAD LINES: imitates a worn original Game Boy screen, where the ribbon contact has failed
 * and whole lines stay blank. For fun, off by default, original Game Boy games only. The Game
 * Boy core draws the lines (vid_system_top.v); the setting travels with the palette. */

#include <stdint.h>
#include "osd_shared.h"
#include "settings.h"

typedef enum DeadLinesMode
{
    kDeadLines_Off,
    kDeadLines_Few,
    kDeadLines_Some,
    kDeadLines_Many,
    kNumDeadLinesModes,
} DeadLinesMode_t;

OSD_Result_t DeadLines_Draw(void *arg);
OSD_Result_t DeadLines_OnButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t DeadLines_OnTransition(void *arg);
OSD_Result_t DeadLines_ApplySetting(SettingValue_t const *const pValue);
void DeadLines_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);

/* The setting in two spare bits of the background palette message; 0 when off. */
uint64_t DeadLines_PaletteBits(void);
