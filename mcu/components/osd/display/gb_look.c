#include "gb_look.h"

#include "esp_log.h"
#include "lvgl.h"
#include "option_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { kSaved_OffAfterPocket = 3 };

static const char *TAG = "GbLook";
static const char *const kNames[kNumGbLooks] = {"OFF", "1989", "POCKET"};
static const char *const kOffOn[2] = {"OFF", "ON"};

static struct {
    lv_obj_t *pRows[kNumGbLooks], *pCrosstalk[2], *pGrain[2];
    uint8_t Look;           /* GbLook_t */
    uint8_t Last;           /* the look Menu+A+B brings back */
    bool Crosstalk, Grain;
    uint16_t Shades[kNumGbLooks][4];    /* RGB555 as the palettes: red in the low bits, lightest first */
    fnOnUpdateCb_t fnOnUpdateCb;
} _Ctx = {
    .Last = kGbLook_1989,
    .Crosstalk = true,
    .Grain = true,
    .Shades = {
        /* Measured from photos and video of original Game Boys, with the gray case as the reference:
         * #9CC442 at rest, #356545 for black (it turns blue-green, never gray). The two between are
         * even steps, not measured. */
        [kGbLook_1989] = {0x2313, 0x226D, 0x21E9, 0x2186},
        /* A Game Boy Pocket's shades as measured by the author of BGB under calibrated light
         * (bgb.bircd.org/reality): #ADBF92, #96A67C, #727E64, #5A635C. */
        [kGbLook_Pocket] = {0x4AF5, 0x3E92, 0x31EE, 0x2D8B},
    },
};

OSD_Result_t GbLook_Draw(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    OptionRows_Draw((lv_obj_t *)arg, _Ctx.pRows, kNames, kNumGbLooks, _Ctx.Look);
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnTransition(void *arg)
{
    (void)arg;
    OptionRows_Delete(_Ctx.pRows, kNumGbLooks);
    return kOSD_Result_Ok;
}

static void Pick(uint8_t Look)
{
    _Ctx.Look = Look;
    if (Look != kGbLook_Off) _Ctx.Last = Look;
    /* OFF after POCKET has its own value, so that Menu+A+B still brings back POCKET after a restart. */
    const uint8_t Saved = Look == kGbLook_Off && _Ctx.Last == kGbLook_Pocket ? kSaved_OffAfterPocket : Look;
    const OSD_Result_t eResult = Settings_Update(kSettingKey_GbLook, Saved);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
}

/* A: next, B: previous, as FRAME BLEND. */
OSD_Result_t GbLook_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed) return kOSD_Result_Ok;
    if (Button == kButton_A || Button == kButton_B) Pick((uint8_t)((_Ctx.Look + (Button == kButton_A ? 1 : kNumGbLooks - 1)) % kNumGbLooks));
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_DrawCrosstalk(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    OptionRows_Draw((lv_obj_t *)arg, _Ctx.pCrosstalk, kOffOn, 2, _Ctx.Crosstalk);
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnCrosstalkTransition(void *arg)
{
    (void)arg;
    OptionRows_Delete(_Ctx.pCrosstalk, 2);
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnCrosstalkButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    _Ctx.Crosstalk = !_Ctx.Crosstalk;
    const OSD_Result_t eResult = Settings_Update(kSettingKey_Crosstalk, _Ctx.Crosstalk);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_ApplyCrosstalk(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    _Ctx.Crosstalk = pValue->U8 != 0;
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_DrawGrain(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    OptionRows_Draw((lv_obj_t *)arg, _Ctx.pGrain, kOffOn, 2, _Ctx.Grain);
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnGrainTransition(void *arg)
{
    (void)arg;
    OptionRows_Delete(_Ctx.pGrain, 2);
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_OnGrainButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    _Ctx.Grain = !_Ctx.Grain;
    const OSD_Result_t eResult = Settings_Update(kSettingKey_Grain, _Ctx.Grain);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    return kOSD_Result_Ok;
}

OSD_Result_t GbLook_ApplyGrain(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    _Ctx.Grain = pValue->U8 != 0;
    return kOSD_Result_Ok;
}

bool GbLook_IsOn(void)
{
    return _Ctx.Look != kGbLook_Off;
}

void GbLook_Set(bool On)
{
    Pick(On ? _Ctx.Last : kGbLook_Off);
}

void GbLook_Leave(void)
{
    if (GbLook_IsOn()) GbLook_Set(false);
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
    const uint16_t *pS = _Ctx.Shades[_Ctx.Look];
    return (uint64_t)pS[3] << 48 | (uint64_t)pS[2] << 32 | (uint64_t)pS[1] << 16 | pS[0];
}

uint64_t GbLook_Background(uint64_t Palette)
{
    if (GbLook_IsOn()) Palette = Shades();
    return (Palette & ~0x0000800080008000ull) | (uint64_t)GbLook_IsOn() << 15;   /* dmgLook in vid_system_top.v */
}

uint64_t GbLook_Object(uint64_t Palette)
{
    return GbLook_IsOn() ? Shades() : Palette;
}

uint64_t GbLook_Object1(uint64_t Palette)
{
    Palette = GbLook_Object(Palette);
    if (GbLook_IsOn()) Palette |= (uint64_t)!_Ctx.Crosstalk << 15 | (uint64_t)!_Ctx.Grain << 31;    /* crosstalkOff and grainOff in the core's top.v */
    return Palette;
}

int GbLook_Console(int argc, char **argv)
{
    if (argc == 6 && strcmp(argv[1], "pal") == 0)
    {
        uint16_t *pS = _Ctx.Shades[GbLook_IsOn() ? _Ctx.Look : _Ctx.Last];
        for (unsigned i = 0; i < 4; i++)
        {
            const uint32_t Rgb = strtoul(argv[2 + i], NULL, 16);
            pS[i] = (uint16_t)((((Rgb >> 16 & 255) * 31 + 127) / 255) | (((Rgb >> 8 & 255) * 31 + 127) / 255) << 5 | (((Rgb & 255) * 31 + 127) / 255) << 10);
        }
    }
    else if (argc == 2 && argv[1][0] >= '0' && argv[1][0] < '0' + kNumGbLooks && argv[1][1] == 0) _Ctx.Look = (uint8_t)(argv[1][0] - '0');
    else if (argc != 1) { printf("usage: gblook 0|1|2 | gblook pal C0 C1 C2 C3 (RRGGBB, lightest first)\n"); return 1; }
    if (argc > 1 && _Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    const uint16_t *pNow = _Ctx.Shades[GbLook_IsOn() ? _Ctx.Look : _Ctx.Last];
    printf("GB_LOOK on=%u shades=%04x,%04x,%04x,%04x\n", _Ctx.Look, pNow[0], pNow[1], pNow[2], pNow[3]);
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
    _Ctx.Look = pValue->U8 < kNumGbLooks ? pValue->U8 : kGbLook_Off;
    _Ctx.Last = pValue->U8 == kGbLook_Pocket || pValue->U8 == kSaved_OffAfterPocket ? kGbLook_Pocket : kGbLook_1989;
    return kOSD_Result_Ok;
}
