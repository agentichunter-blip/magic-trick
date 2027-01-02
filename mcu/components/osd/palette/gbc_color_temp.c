/* Color temperature level (0 neutral .. 5 warmest). From ModRetro's
 * oss-chromatic-console-mcu v4.6 (components/osd/palette/gbc_color_temp.c,
 * GPL-3.0). Magic Trick applies the level to Game Boy Color and Game Gear
 * games, and has a second one for original Game Boy games (GBColorTemp_...),
 * shown the same way in the Display tab. */
#include "gbc_color_temp.h"
#include "../display/gb_look.h"

#include "line.h"
#include "lvgl.h"
#include "settings.h"
#include "esp_log.h"

#include <string.h>

enum {
    // Numbered from neutral (0) upward through warmer steps.
    kGBCColorTemp_MinLevel = 0,
    kGBCColorTemp_MaxLevel = 5,

    kBarOffsetX_px = 85,
    kBarOffsetY_px = 60,
    kBarWidth_px   = 8,
    kBarGap_px     = 2,
    kBarHeight_px  = 26,
    kHintGap_px    = 1,
};

// Neutral at 0, then five warmer steps.
static const uint32_t kTempColors[kGBCColorTemp_MaxLevel + 1] = {
    0xCCCCCC, // neutral
    0xF7D6C2, // warm 1
    0xF2C2A3, // warm 2
    0xEEAE85, // warm 3
    0xE99966, // warm 4
    0xE5854A, // warm 5 (hottest)
};

static const char* kTempLabels[kGBCColorTemp_MaxLevel + 1] = {
    "NEUTRAL",
    "WARM 1",
    "WARM 2",
    "WARM 3",
    "WARM 4",
    "WARM 5",
};

static const char *TAG = "GBCColorTemp";

typedef struct GBCColorTempCtx {
    lv_obj_t* pLabel;
    lv_obj_t* pLabelA;
    lv_obj_t* pLabelB;
    Line_t Bars[kGBCColorTemp_MaxLevel + 1];
    GBCColorTempLevel_t Level;
    GBCColorTempLevel_t PrevDrawnLevel;
    fnOnUpdateCb_t fnOnUpdateCb;
    bool HasPrevDrawnLevel;
    SettingKey_t eKey;
} GBCColorTempCtx_t;

// Neutral until persist_storage_init() applies the saved levels.
static GBCColorTempCtx_t _Color = { .eKey = kSettingKey_GBCColorTemp };
static GBCColorTempCtx_t _Original = { .eKey = kSettingKey_GBColorTemp };

static GBCColorTempLevel_t NormalizeStoredLevel(uint32_t raw)
{
    return (GBCColorTempLevel_t)MIN(raw, kGBCColorTemp_MaxLevel);
}

static void SaveToSettings(const GBCColorTempCtx_t* pCtx);
static void DrawBars(GBCColorTempCtx_t* pCtx, lv_obj_t* pScreen, bool recalc);

static OSD_Result_t Draw(GBCColorTempCtx_t* pCtx, void* arg)
{
    if (arg == NULL)
    {
        return kOSD_Result_Err_NullDataPtr;
    }

    lv_obj_t* const pScreen = (lv_obj_t *const)arg;

    if (pCtx->pLabel == NULL)
    {
        pCtx->pLabel = lv_label_create(pScreen);
        lv_obj_add_style(pCtx->pLabel, OSD_GetStyleTextWhite(), 0);
    }

    if (pCtx->pLabelB == NULL)
    {
        pCtx->pLabelB = lv_label_create(pScreen);
        lv_obj_add_style(pCtx->pLabelB, OSD_GetStyleTextWhite(), 0);
        lv_label_set_text_static(pCtx->pLabelB, "B");
    }

    if (pCtx->pLabelA == NULL)
    {
        pCtx->pLabelA = lv_label_create(pScreen);
        lv_obj_add_style(pCtx->pLabelA, OSD_GetStyleTextWhite(), 0);
        lv_label_set_text_static(pCtx->pLabelA, "A");
    }

    lv_label_set_text_static(pCtx->pLabel, kTempLabels[pCtx->Level]);

    const int32_t barHalfWidth_px = kBarWidth_px / 2;
    const int32_t barsLeftEdgeX_px = kBarOffsetX_px - barHalfWidth_px;
    const int32_t barsRightEdgeX_px = kBarOffsetX_px +
        (kGBCColorTemp_MaxLevel * (kBarWidth_px + kBarGap_px)) +
        barHalfWidth_px;
    const int32_t barsCenterX_px = (barsLeftEdgeX_px + barsRightEdgeX_px) / 2;
    const int32_t barsCenterY_px = kBarOffsetY_px + (kBarHeight_px / 2);
    lv_obj_update_layout(pCtx->pLabel);
    lv_obj_update_layout(pCtx->pLabelB);
    lv_obj_update_layout(pCtx->pLabelA);
    lv_obj_set_pos(
        pCtx->pLabel,
        barsCenterX_px - ((int32_t)lv_obj_get_width(pCtx->pLabel) / 2),
        kBarOffsetY_px - 10
    );

    lv_obj_set_pos(
        pCtx->pLabelB,
        barsLeftEdgeX_px - kHintGap_px - (int32_t)lv_obj_get_width(pCtx->pLabelB),
        barsCenterY_px - ((int32_t)lv_obj_get_height(pCtx->pLabelB) / 2)
    );
    lv_obj_set_pos(
        pCtx->pLabelA,
        barsRightEdgeX_px + kHintGap_px,
        barsCenterY_px - ((int32_t)lv_obj_get_height(pCtx->pLabelA) / 2)
    );

    const bool recalc = (!pCtx->HasPrevDrawnLevel || (pCtx->PrevDrawnLevel != pCtx->Level));
    pCtx->PrevDrawnLevel = pCtx->Level;
    pCtx->HasPrevDrawnLevel = true;

    DrawBars(pCtx, pScreen, recalc);
    return kOSD_Result_Ok;
}

static OSD_Result_t OnButton(GBCColorTempCtx_t* pCtx, const Button_t Button, const ButtonState_t State)
{
    if (State != kButtonState_Pressed)
    {
        return kOSD_Result_Ok;
    }

    switch (Button)
    {
        case kButton_A:
            if (pCtx->Level < kGBCColorTemp_MaxLevel)
            {
                pCtx->Level++;
                SaveToSettings(pCtx);
                if (pCtx->fnOnUpdateCb != NULL)
                {
                    pCtx->fnOnUpdateCb();
                }
            }
            break;
        case kButton_B:
            if (pCtx->Level > kGBCColorTemp_MinLevel)
            {
                pCtx->Level--;
                SaveToSettings(pCtx);
                if (pCtx->fnOnUpdateCb != NULL)
                {
                    pCtx->fnOnUpdateCb();
                }
            }
            break;
        default:
            break;
    }

    return kOSD_Result_Ok;
}

static OSD_Result_t OnTransition(GBCColorTempCtx_t* pCtx)
{
    if (pCtx->pLabel != NULL)
    {
        lv_obj_del(pCtx->pLabel);
        pCtx->pLabel = NULL;
    }

    if (pCtx->pLabelA != NULL)
    {
        lv_obj_del(pCtx->pLabelA);
        pCtx->pLabelA = NULL;
    }

    if (pCtx->pLabelB != NULL)
    {
        lv_obj_del(pCtx->pLabelB);
        pCtx->pLabelB = NULL;
    }

    for (size_t i = 0; i < ARRAY_SIZE(pCtx->Bars); i++)
    {
        if (pCtx->Bars[i].pObj != NULL)
        {
            lv_obj_del(pCtx->Bars[i].pObj);
            pCtx->Bars[i].pObj = NULL;
        }
    }

    pCtx->HasPrevDrawnLevel = false;

    return kOSD_Result_Ok;
}

static OSD_Result_t ApplySetting(GBCColorTempCtx_t* pCtx, const SettingValue_t* pValue)
{
    if (pValue == NULL)
    {
        return kOSD_Result_Err_NullDataPtr;
    }

    if (pValue->eType != kSettingDataType_U8)
    {
        return kOSD_Result_Err_UnexpectedSettingDataType;
    }

    pCtx->Level = NormalizeStoredLevel(pValue->U8);
    return kOSD_Result_Ok;
}

OSD_Result_t GBCColorTemp_Draw(void* arg)
{
    return Draw(&_Color, arg);
}

OSD_Result_t GBCColorTemp_OnButton(const Button_t Button, const ButtonState_t State, void* arg)
{
    (void)arg;
    return OnButton(&_Color, Button, State);
}

OSD_Result_t GBCColorTemp_OnTransition(void* arg)
{
    (void)arg;
    return OnTransition(&_Color);
}

GBCColorTempLevel_t GBCColorTemp_GetLevel(void)
{
    return _Color.Level;
}

void GBCColorTemp_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Color.fnOnUpdateCb = fnOnUpdate;
}

void GBCColorTemp_Update(GBCColorTempLevel_t level)
{
    const GBCColorTempLevel_t normalized = NormalizeStoredLevel(level);

    if (_Color.Level == normalized)
    {
        return;
    }

    _Color.Level = normalized;
    SaveToSettings(&_Color);
    // This path is fed by FPGA status messages. Persist it locally, but do not
    // trigger the update callback here to avoid immediately echoing the same
    // value back to the FPGA over UART.
}

OSD_Result_t GBCColorTemp_ApplySetting(const SettingValue_t* pValue)
{
    return ApplySetting(&_Color, pValue);
}

OSD_Result_t GBColorTemp_Draw(void* arg)
{
    return Draw(&_Original, arg);
}

OSD_Result_t GBColorTemp_OnButton(const Button_t Button, const ButtonState_t State, void* arg)
{
    (void)arg;
    /* GB SCREEN has its own colors: a change here shows the warm ones, as choosing a palette does. */
    if (State == kButtonState_Pressed && (Button == kButton_A || Button == kButton_B)) GbLook_Leave();
    return OnButton(&_Original, Button, State);
}

OSD_Result_t GBColorTemp_OnTransition(void* arg)
{
    (void)arg;
    return OnTransition(&_Original);
}

void GBColorTemp_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Original.fnOnUpdateCb = fnOnUpdate;
}

OSD_Result_t GBColorTemp_ApplySetting(const SettingValue_t* pValue)
{
    return ApplySetting(&_Original, pValue);
}

uint64_t GBColorTemp_Object0(uint64_t Palette)
{
    const uint64_t Level = GbLook_IsOn() ? 0 : _Original.Level;
    /* Bit 63 would send the message to the second sprite palette; DEFAULT has it set. */
    Palette &= ~0x8000800080008000ull;
    return Palette | (Level & 1) << 15 | (Level >> 1 & 1) << 31 | (Level >> 2 & 1) << 47;   /* colorTempLevel in the core's top.v */
}

static void DrawBars(GBCColorTempCtx_t* pCtx, lv_obj_t* pScreen, bool recalc)
{
    for (size_t i = 0; i < ARRAY_SIZE(pCtx->Bars); i++)
    {
        if (recalc && (pCtx->Bars[i].pObj != NULL))
        {
            lv_obj_del(pCtx->Bars[i].pObj);
            pCtx->Bars[i].pObj = NULL;
        }

        if (pCtx->Bars[i].pObj == NULL)
        {
            pCtx->Bars[i].pObj = lv_line_create(pScreen);
            if (pCtx->Bars[i].pObj == NULL)
            {
                ESP_LOGE(TAG, "Failed to create color temp bar object %u", (unsigned)i);
                return;
            }
        }

        const lv_point_t pts[kLineConst_NumPoints] = {
            { .x = kBarOffsetX_px + (int32_t)i * (kBarWidth_px + kBarGap_px), .y = kBarOffsetY_px },
            { .x = kBarOffsetX_px + (int32_t)i * (kBarWidth_px + kBarGap_px), .y = kBarOffsetY_px + kBarHeight_px },
        };
        memcpy(pCtx->Bars[i].points, pts, sizeof(pts));

        lv_line_set_points(pCtx->Bars[i].pObj, pCtx->Bars[i].points, kLineConst_NumPoints);
        lv_obj_set_style_line_width(pCtx->Bars[i].pObj, kBarWidth_px, LV_PART_MAIN);
        lv_obj_set_style_line_color(pCtx->Bars[i].pObj, lv_color_hex(kTempColors[i]), LV_PART_MAIN);

        if (i > pCtx->Level)
        {
            lv_obj_set_style_opa(pCtx->Bars[i].pObj, LV_OPA_40, LV_PART_MAIN);
        }
        else
        {
            lv_obj_set_style_opa(pCtx->Bars[i].pObj, LV_OPA_COVER, LV_PART_MAIN);
        }
    }
}

static void SaveToSettings(const GBCColorTempCtx_t* pCtx)
{
    (void)Settings_Update(pCtx->eKey, pCtx->Level);
}
