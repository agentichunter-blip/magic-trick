#include "frameblend.h"
#include "gb_look.h"

#include "esp_log.h"
#include "osd_shared.h"
#include "lvgl.h"
#include "mutex.h"
#include "settings.h"

LV_IMG_DECLARE(img_option_dis);
LV_IMG_DECLARE(img_option_en);

/* One under the other, laid out like LOW BATTERY. */
enum {
    kOptionX_px = 77,
    kOptionTopY_px = 42,
    kOptionStepY_px = 22,
};

typedef struct FrameBlend {
    lv_obj_t* pImgOptionObjs[kNumFrameBlendState];
    lv_obj_t* pOptionTextObjs[kNumFrameBlendState];
    FrameBlendState_t eCurrentState;
    fnOnUpdateCb_t fnOnUpdateCb;
} FrameBlend_t;

static const char* TAG = "FrameBlend";
static FrameBlend_t _Ctx;
static const char* const kOptionText[kNumFrameBlendState] = {
    [kFrameBlendState_Off]    = "OFF",
    [kFrameBlendState_Light]  = "LIGHT",
    [kFrameBlendState_Strong] = "STRONG",
    [kFrameBlendState_Trails] = "TRAILS",
};

static void SaveToSettings(const uint8_t eNewState);

OSD_Result_t FrameBlend_Draw(void* arg)
{
    if (arg == NULL)
    {
        return kOSD_Result_Err_NullDataPtr;
    }

    lv_obj_t *const pScreen = (lv_obj_t *const) arg;

    for (size_t i = 0; i < kNumFrameBlendState; i++)
    {
        if (_Ctx.pImgOptionObjs[i] == NULL)
        {
            _Ctx.pImgOptionObjs[i] = lv_img_create(pScreen);
            lv_obj_align(_Ctx.pImgOptionObjs[i], LV_ALIGN_TOP_LEFT, kOptionX_px, kOptionTopY_px + (lv_coord_t)i * kOptionStepY_px);
        }
        lv_img_set_src(_Ctx.pImgOptionObjs[i], (i == (size_t)_Ctx.eCurrentState) ? &img_option_en : &img_option_dis);

        if (_Ctx.pOptionTextObjs[i] == NULL)
        {
            lv_obj_t *const pText = lv_label_create(_Ctx.pImgOptionObjs[i]);
            lv_obj_align(pText, LV_ALIGN_CENTER, 1, 0);
            lv_obj_set_style_text_align(pText, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_width(pText, img_option_en.header.w * 0.80);
            lv_obj_add_style(pText, OSD_GetStyleTextBlack(), 0);
            lv_label_set_text_static(pText, kOptionText[i]);
            _Ctx.pOptionTextObjs[i] = pText;
        }
    }

    return kOSD_Result_Ok;
}

void FrameBlend_Update(const FrameBlendState_t eNewState)
{
    if ((unsigned)eNewState >= kNumFrameBlendState)
    {
        return;
    }

    if (Mutex_Take(kMutexKey_FrameBlend) == kMutexResult_Ok)
    {
        const FrameBlendState_t eCurrentState = _Ctx.eCurrentState;
        _Ctx.eCurrentState = eNewState;

        if (eNewState != eCurrentState)
        {
            SaveToSettings(eNewState);
        }

        (void) Mutex_Give(kMutexKey_FrameBlend);
    }

    if (_Ctx.fnOnUpdateCb != NULL)
    {
        _Ctx.fnOnUpdateCb();
    }
}

OSD_Result_t FrameBlend_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State == kButtonState_Pressed && (Button == kButton_A || Button == kButton_B)) GbLook_Leave();

    switch (Button)
    {
        case kButton_A:
        {
            if (State == kButtonState_Pressed)
            {
                FrameBlendState_t NewState = _Ctx.eCurrentState + 1;
                NewState %= kNumFrameBlendState;

                FrameBlend_Update(NewState);
            }
            break;
        }
        case kButton_B:
        {
            if (State == kButtonState_Pressed)
            {
                FrameBlendState_t NewState = _Ctx.eCurrentState;

                if (NewState > 0)
                {
                    NewState--;
                }
                else
                {
                    NewState = kNumFrameBlendState - 1;
                }

                FrameBlend_Update(NewState);
            }
            break;
        }
        default:
            break;
    }
    return kOSD_Result_Ok;
}

OSD_Result_t FrameBlend_OnTransition(void* arg)
{
    (void)arg;

    for (size_t i = 0; i < kNumFrameBlendState; i++)
    {
        /* Deleting the option deletes its text too. */
        if (_Ctx.pImgOptionObjs[i] != NULL)
        {
            lv_obj_del(_Ctx.pImgOptionObjs[i]);
        }
        _Ctx.pImgOptionObjs[i] = NULL;
        _Ctx.pOptionTextObjs[i] = NULL;
    }

    return kOSD_Result_Ok;
}

FrameBlendState_t FrameBlend_GetState(void)
{
    return _Ctx.eCurrentState;
}

OSD_Result_t FrameBlend_ApplySetting(SettingValue_t const *const pValue)
{
    if (pValue == NULL)
    {
        return kOSD_Result_Err_NullDataPtr;
    }

    if (pValue->eType == kSettingDataType_U8)
    {
        _Ctx.eCurrentState = (pValue->U8 < kNumFrameBlendState) ? (FrameBlendState_t)pValue->U8 : kFrameBlendState_Light;
    }
    else
    {
        return kOSD_Result_Err_UnexpectedSettingDataType;
    }

    return kOSD_Result_Ok;
}

void FrameBlend_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Ctx.fnOnUpdateCb = fnOnUpdate;
}

static void SaveToSettings(const uint8_t eNewState)
{
    OSD_Result_t eResult;
    if ((eResult = Settings_Update(kSettingKey_FrameBlend, eNewState)) != kOSD_Result_Ok)
    {
        ESP_LOGE(TAG, "Frame blend save failed: %d", eResult);
    }
}

bool FrameBlend_EnableBit(bool GameBoyCore)
{
    return _Ctx.eCurrentState != kFrameBlendState_Off && !(GameBoyCore && _Ctx.eCurrentState == kFrameBlendState_Trails);
}

bool FrameBlend_StrongBit(void)
{
    return _Ctx.eCurrentState == kFrameBlendState_Strong || _Ctx.eCurrentState == kFrameBlendState_Trails;
}
