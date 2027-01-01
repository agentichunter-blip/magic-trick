#include "gb_look.h"

#include "esp_log.h"
#include "lvgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    kRowX_px = 77,
    kRowTop_px = 43,
    kRowStep_px = 17,
    kRowW_px = 64,
    kRowH_px = 15,
    kNumRows = 2,
};

static const char *TAG = "GbLook";
static const char *const kNames[kNumRows] = {"OFF", "ON"};

static struct {
    lv_obj_t *pRows[kNumRows];
    bool On;
    uint16_t Shades[4];     /* RGB555 as the palettes: red in the low bits, lightest first */
    fnOnUpdateCb_t fnOnUpdateCb;
} _Ctx = {
    /* Measured from photos and video of original Game Boys, with the gray case as the reference:
     * #9CC442 at rest, #356545 for black (it turns blue-green, never gray). The two between are
     * even steps, not measured. */
    .Shades = {0x2313, 0x226D, 0x21E9, 0x2186},
};

OSD_Result_t GbLook_Draw(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    for (unsigned i = 0; i < kNumRows; i++)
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
        lv_obj_set_style_bg_color(pRow, i == (unsigned)_Ctx.On ? lv_color_make(0x80, 0xFF, 0) : lv_color_make(0x70, 0x70, 0x70), 0);
    }
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnTransition(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < kNumRows; i++)
    {
        if (_Ctx.pRows[i] != NULL) { lv_obj_del(_Ctx.pRows[i]); _Ctx.pRows[i] = NULL; }
    }
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed) return kOSD_Result_Ok;
    if (Button == kButton_A || Button == kButton_B) GbLook_Set(!_Ctx.On);
    return kOSD_Result_Ok;
}

bool GbLook_IsOn(void)
{
    return _Ctx.On;
}

void GbLook_Set(bool On)
{
    _Ctx.On = On;
    const OSD_Result_t eResult = Settings_Update(kSettingKey_GbLook, (uint8_t)On);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
}

void GbLook_Leave(void)
{
    if (_Ctx.On) GbLook_Set(false);
}

bool GbLook_Keys(GbLookKeys_t *pKeys, uint16_t Raw, uint32_t Now_ms)
{
    const uint16_t Chord = kButtonBits_MenuEnAlt | kButtonBits_A | kButtonBits_B, Held = Raw & 0x1FF;
    /* The FPGA repeats held buttons; after a silence the press is not the same one. */
    if ((uint32_t)(Now_ms - pKeys->Last) > 200) pKeys->Armed = pKeys->Cancelled = false;
    pKeys->Last = Now_ms;
    if (Held == 0)
    {
        const bool Fire = pKeys->Armed && !pKeys->Cancelled;
        pKeys->Armed = pKeys->Cancelled = false;
        return Fire;
    }
    if ((Raw & kButtonBits_MenuEn) == 0 || (Held & ~Chord) != 0) pKeys->Cancelled = true;
    if (Held == Chord) pKeys->Armed = true;
    return false;
}

static uint64_t Shades(void)
{
    return (uint64_t)_Ctx.Shades[3] << 48 | (uint64_t)_Ctx.Shades[2] << 32 | (uint64_t)_Ctx.Shades[1] << 16 | _Ctx.Shades[0];
}

uint64_t GbLook_Background(uint64_t Palette)
{
    if (_Ctx.On) Palette = Shades();
    return (Palette & ~0x0000800080008000ull) | (uint64_t)_Ctx.On << 15;   /* dmgLook in vid_system_top.v */
}

uint64_t GbLook_Object(uint64_t Palette)
{
    return _Ctx.On ? Shades() : Palette;
}

int GbLook_Console(int argc, char **argv)
{
    if (argc == 6 && strcmp(argv[1], "pal") == 0)
    {
        for (unsigned i = 0; i < 4; i++)
        {
            const uint32_t Rgb = strtoul(argv[2 + i], NULL, 16);
            _Ctx.Shades[i] = (uint16_t)((((Rgb >> 16 & 255) * 31 + 127) / 255) | (((Rgb >> 8 & 255) * 31 + 127) / 255) << 5 | (((Rgb & 255) * 31 + 127) / 255) << 10);
        }
    }
    else if (argc == 2 && (strcmp(argv[1], "0") == 0 || strcmp(argv[1], "1") == 0)) _Ctx.On = argv[1][0] == '1';
    else if (argc != 1) { printf("usage: gblook 0|1 | gblook pal C0 C1 C2 C3 (RRGGBB, lightest first)\n"); return 1; }
    if (argc > 1 && _Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    printf("GB_LOOK on=%u shades=%04x,%04x,%04x,%04x\n", _Ctx.On, _Ctx.Shades[0], _Ctx.Shades[1], _Ctx.Shades[2], _Ctx.Shades[3]);
    return 0;
}

void GbLook_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Ctx.fnOnUpdateCb = fnOnUpdate;
}

OSD_Result_t GbLook_ApplySetting(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    _Ctx.On = pValue->U8 == 1;
    return kOSD_Result_Ok;
}
