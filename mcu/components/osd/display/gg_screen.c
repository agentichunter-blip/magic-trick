#include "gg_screen.h"
#include "lynx_stretch.h"

#include "esp_log.h"
#include "lvgl.h"

LV_IMG_DECLARE(img_option_dis);
LV_IMG_DECLARE(img_option_en);

/* Same two-option toggle as SCREEN FIT and the other settings. */
enum {
    kToggleOptX_px = 77,
    kToggleOptTop_Y_px = 52,
    kToggleOptBtm_Y_px = 76,
};

static const char *TAG = "GgScreen";
static const char *const kNames[kNumGgScreenModes] = {"FULL", "4:3"};

static struct {
    lv_obj_t *pImgTop, *pImgBtm, *pTextTop, *pTextBtm;
    GgScreenMode_t eMode;
    fnOnUpdateCb_t fnOnUpdateCb;
    bool (*fnIsGameGear)(void);
} _Ctx;

static lv_obj_t *Option(lv_obj_t *pScreen, bool Top, bool Enabled)
{
    lv_obj_t *pImg = lv_img_create(pScreen);
    lv_obj_align(pImg, LV_ALIGN_TOP_LEFT, kToggleOptX_px, Top ? kToggleOptTop_Y_px : kToggleOptBtm_Y_px);
    lv_img_set_src(pImg, Enabled ? &img_option_en : &img_option_dis);
    return pImg;
}

static lv_obj_t *Text(lv_obj_t *pParent, const char *pText)
{
    lv_obj_t *pLabel = lv_label_create(pParent);
    lv_obj_align(pLabel, LV_ALIGN_CENTER, 1, 0);
    lv_label_set_long_mode(pLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(pLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(pLabel, img_option_en.header.w * 0.80);
    lv_obj_add_style(pLabel, OSD_GetStyleTextBlack(), 0);
    lv_label_set_text_static(pLabel, pText);
    return pLabel;
}

OSD_Result_t GgScreen_Draw(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    lv_obj_t *const pScreen = (lv_obj_t *)arg;
    /* FULL on top, 4:3 below; the chosen one is highlighted. */
    const bool Last = _Ctx.eMode == kGgScreenMode_Full;
    if (_Ctx.pImgTop == NULL) _Ctx.pImgTop = Option(pScreen, true, Last);
    if (_Ctx.pImgBtm == NULL) _Ctx.pImgBtm = Option(pScreen, false, !Last);
    if (_Ctx.pTextTop == NULL) _Ctx.pTextTop = Text(_Ctx.pImgTop, kNames[kGgScreenMode_Full]);
    if (_Ctx.pTextBtm == NULL) _Ctx.pTextBtm = Text(_Ctx.pImgBtm, kNames[kGgScreenMode_4x3]);
    return kOSD_Result_Ok;
}

OSD_Result_t GgScreen_OnTransition(void *arg)
{
    (void)arg;
    lv_obj_t **ToDelete[] = {&_Ctx.pTextTop, &_Ctx.pTextBtm, &_Ctx.pImgTop, &_Ctx.pImgBtm};
    for (size_t i = 0; i < ARRAY_SIZE(ToDelete); i++)
    {
        if (*ToDelete[i] != NULL) { lv_obj_del(*ToDelete[i]); *ToDelete[i] = NULL; }
    }
    return kOSD_Result_Ok;
}

OSD_Result_t GgScreen_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    /* Two options: A and B both switch to the other one. */
    GgScreen_OnTransition(NULL);
    _Ctx.eMode = (_Ctx.eMode + 1) % kNumGgScreenModes;
    OSD_Result_t eResult = Settings_Update(kSettingKey_GgScreen, (uint8_t)_Ctx.eMode);
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "Game Gear screen save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
    return kOSD_Result_Ok;
}

bool GgScreen_PictureBit(bool GameGearGame)
{
    return GameGearGame ? _Ctx.eMode == kGgScreenMode_4x3 : LynxStretch_GetState() == kLynxStretchState_On;
}

void GgScreen_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Ctx.fnOnUpdateCb = fnOnUpdate;
}

void GgScreen_RegisterIsGameGearCb(bool (*fnIsGameGear)(void))
{
    _Ctx.fnIsGameGear = fnIsGameGear;
}

bool GgScreen_IsShown(void)
{
    return _Ctx.fnIsGameGear != NULL && _Ctx.fnIsGameGear();
}

OSD_Result_t GgScreen_ApplySetting(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    _Ctx.eMode = pValue->U8 == kGgScreenMode_4x3 ? kGgScreenMode_4x3 : kGgScreenMode_Full;
    return kOSD_Result_Ok;
}
