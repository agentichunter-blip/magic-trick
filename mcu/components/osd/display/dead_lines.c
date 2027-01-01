#include "dead_lines.h"

#include "esp_log.h"
#include "lvgl.h"

enum {
    kRowX_px = 77,
    kRowTop_px = 43,
    kRowStep_px = 17,
    kRowW_px = 64,
    kRowH_px = 15,
};

static const char *TAG = "DeadLines";
static const char *const kNames[kNumDeadLinesModes] = {"OFF", "FEW", "SOME", "MANY"};

static struct {
    lv_obj_t *pRows[kNumDeadLinesModes];
    uint8_t Mode;
    fnOnUpdateCb_t fnOnUpdateCb;
} _Ctx;

OSD_Result_t DeadLines_Draw(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    for (unsigned i = 0; i < kNumDeadLinesModes; i++)
    {
        lv_obj_t *pRow = _Ctx.pRows[i];
        if (pRow == NULL)
        {
            pRow = _Ctx.pRows[i] = lv_label_create((lv_obj_t *)arg);
            lv_obj_add_style(pRow, OSD_GetStyleTextBlack(), 0);
            lv_obj_set_size(pRow, kRowW_px, kRowH_px);
            lv_obj_align(pRow, LV_ALIGN_TOP_LEFT, kRowX_px, kRowTop_px + (lv_coord_t)i * kRowStep_px);
            lv_obj_set_style_text_align(pRow, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_pad_top(pRow, 4, 0);
            lv_obj_set_style_bg_opa(pRow, LV_OPA_COVER, 0);
            lv_label_set_text_static(pRow, kNames[i]);
        }
        lv_obj_set_style_bg_color(pRow, i == _Ctx.Mode ? lv_color_make(0x80, 0xFF, 0) : lv_color_make(0x70, 0x70, 0x70), 0);
    }
    return kOSD_Result_Ok;
}

OSD_Result_t DeadLines_OnTransition(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < kNumDeadLinesModes; i++)
    {
        if (_Ctx.pRows[i] != NULL) { lv_obj_del(_Ctx.pRows[i]); _Ctx.pRows[i] = NULL; }
    }
    return kOSD_Result_Ok;
}

/* A: next, B: previous, as FRAME BLEND. */
OSD_Result_t DeadLines_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    _Ctx.Mode = (uint8_t)((_Ctx.Mode + (Button == kButton_A ? 1 : kNumDeadLinesModes - 1)) % kNumDeadLinesModes);
    const OSD_Result_t eResult = Settings_Update(kSettingKey_DeadLines, _Ctx.Mode);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    return kOSD_Result_Ok;
}

uint64_t DeadLines_PaletteBits(void)
{
    return (uint64_t)(_Ctx.Mode & 1) << 31 | (uint64_t)(_Ctx.Mode >> 1) << 47;   /* deadLines in the core's top.v */
}

OSD_Result_t DeadLines_ApplySetting(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    _Ctx.Mode = pValue->U8 < kNumDeadLinesModes ? pValue->U8 : kDeadLines_Off;
    return kOSD_Result_Ok;
}

void DeadLines_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Ctx.fnOnUpdateCb = fnOnUpdate;
}
