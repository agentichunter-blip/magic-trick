#pragma once

/* DEAD LINES: imitates a worn original Game Boy screen, where the ribbon contact has failed
 * and whole lines stay blank. For fun, off by default, original Game Boy games only. Five
 * patterns (dead_line_patterns.c), each with three amounts. The Game Boy core draws the lines
 * (vid_system_top.v) from a memory the firmware fills; the amount travels with the palette. */

#include <stdbool.h>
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
OSD_Result_t DeadLines_DrawPattern(void *arg);      /* LINE PATTERN, the next menu item */
bool DeadLines_PatternIsShown(void);                /* only while there are lines */
OSD_Result_t DeadLines_OnPatternButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t DeadLines_OnPatternTransition(void *arg);
OSD_Result_t DeadLines_ApplySetting(SettingValue_t const *const pValue);
void DeadLines_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);

/* The amount in two spare bits of the background palette message; 0 when off. */
uint64_t DeadLines_PaletteBits(void);

/* For the FPGA task: the next eight cells to send, or false when the core has the pattern.
 * GameBoyCore: the running core can take it. */
bool DeadLines_NextWord(bool GameBoyCore, uint16_t *pAddress, uint32_t *pCells);
void DeadLines_Resend(void);    /* the FPGA may have forgotten it */
