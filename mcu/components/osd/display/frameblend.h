#pragma once

#include "osd_shared.h"
#include "settings.h"

#include <stdbool.h>

typedef enum FrameBlendState
{
    kFrameBlendState_Off,
    kFrameBlendState_Light,    /* 3/4 new + 1/4 previous frame; the old ON, same saved value */
    kFrameBlendState_Strong,   /* 1/2 + 1/2, Game Boy core only; the other cores show LIGHT */
    kFrameBlendState_Trails,   /* like STRONG, and moving things fade out over a few frames; Game Boy core only */
    kNumFrameBlendState,
} FrameBlendState_t;

OSD_Result_t FrameBlend_Draw(void* arg);
void FrameBlend_Update(const FrameBlendState_t eNewState);
OSD_Result_t FrameBlend_OnButton(const Button_t Button, const ButtonState_t State, void *arg);
OSD_Result_t FrameBlend_OnTransition(void* arg);
FrameBlendState_t FrameBlend_GetState(void);
/* The two bits for the running core: blend on (system control bit 1), and on the Game Boy core
 * bit 15: with blend on STRONG, without it TRAILS (vid_system_top.v). */
bool FrameBlend_EnableBit(bool GameBoyCore);
bool FrameBlend_StrongBit(void);
OSD_Result_t FrameBlend_ApplySetting(SettingValue_t const *const pValue);
void FrameBlend_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate);
