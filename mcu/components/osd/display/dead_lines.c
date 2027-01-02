#include "dead_lines.h"

#include "dead_line_patterns.h"
#include "esp_log.h"
#include "option_rows.h"

enum {
    kNumWords = kDeadLines_Columns * 2,
    kNothing = 0xFF,
};

static const char *TAG = "DeadLines";
static const char *const kAmounts[kNumDeadLinesModes] = {"OFF", "FEW", "SOME", "MANY"};
static const char *const kPatterns[kNumDeadLinePatterns] = {"MIXED", "LEFT EDGE", "BOTH EDGES", "ALL OVER", "ROWS TOO"};

static struct {
    lv_obj_t *pAmounts[kNumDeadLinesModes], *pPatterns[kNumDeadLinePatterns];
    uint8_t Mode;           /* DeadLinesMode_t */
    uint8_t Pattern;
    fnOnUpdateCb_t fnOnUpdateCb;
    /* the FPGA task's */
    uint8_t Sending;        /* the setting being sent or already in the core, or kNothing */
    uint16_t NextWord;
    volatile bool Resend;
} _Ctx = { .Sending = kNothing };

/* One byte, so that the FPGA task always reads a whole one. 0-3: the first pattern, as in
 * 1.0.0-beta.31, which had only that one. */
static uint8_t Saved(void) { return (uint8_t)(_Ctx.Pattern * kNumDeadLinesModes + _Ctx.Mode); }

static void Save(void)
{
    const OSD_Result_t eResult = Settings_Update(kSettingKey_DeadLines, Saved());
    if (eResult != kOSD_Result_Ok) ESP_LOGE(TAG, "save failed: %d", eResult);
    if (_Ctx.fnOnUpdateCb != NULL) _Ctx.fnOnUpdateCb();
}

OSD_Result_t DeadLines_Draw(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    OptionRows_Draw((lv_obj_t *)arg, _Ctx.pAmounts, kAmounts, kNumDeadLinesModes, _Ctx.Mode);
    return kOSD_Result_Ok;
}

OSD_Result_t DeadLines_OnTransition(void *arg)
{
    (void)arg;
    OptionRows_Delete(_Ctx.pAmounts, kNumDeadLinesModes);
    return kOSD_Result_Ok;
}

/* A: next, B: previous, as FRAME BLEND. */
OSD_Result_t DeadLines_OnButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    _Ctx.Mode = (uint8_t)((_Ctx.Mode + (Button == kButton_A ? 1 : kNumDeadLinesModes - 1)) % kNumDeadLinesModes);
    Save();
    return kOSD_Result_Ok;
}

bool DeadLines_PatternIsShown(void)
{
    return _Ctx.Mode != kDeadLines_Off;
}

OSD_Result_t DeadLines_DrawPattern(void *arg)
{
    if (arg == NULL) return kOSD_Result_Err_NullDataPtr;
    OptionRows_Draw((lv_obj_t *)arg, _Ctx.pPatterns, kPatterns, kNumDeadLinePatterns, _Ctx.Pattern);
    return kOSD_Result_Ok;
}

OSD_Result_t DeadLines_OnPatternTransition(void *arg)
{
    (void)arg;
    OptionRows_Delete(_Ctx.pPatterns, kNumDeadLinePatterns);
    return kOSD_Result_Ok;
}

OSD_Result_t DeadLines_OnPatternButton(const Button_t Button, const ButtonState_t State, void *arg)
{
    (void)arg;
    if (State != kButtonState_Pressed || (Button != kButton_A && Button != kButton_B)) return kOSD_Result_Ok;
    _Ctx.Pattern = (uint8_t)((_Ctx.Pattern + (Button == kButton_A ? 1 : kNumDeadLinePatterns - 1)) % kNumDeadLinePatterns);
    Save();
    return kOSD_Result_Ok;
}

uint64_t DeadLines_PaletteBits(void)
{
    return (uint64_t)(_Ctx.Mode & 1) << 31 | (uint64_t)(_Ctx.Mode >> 1) << 47;   /* deadLines in the core's top.v */
}

void DeadLines_Resend(void)
{
    _Ctx.Resend = true;
}

bool DeadLines_NextWord(bool GameBoyCore, uint16_t *pAddress, uint32_t *pCells)
{
    const uint8_t Setting = Saved(), Mode = Setting % kNumDeadLinesModes;
    if (_Ctx.Resend || !GameBoyCore)
    {
        _Ctx.Resend = false;
        _Ctx.Sending = kNothing;
    }
    if (!GameBoyCore || Mode == kDeadLines_Off) return false;
    if (Setting != _Ctx.Sending) { _Ctx.Sending = Setting; _Ctx.NextWord = 0; }
    if (_Ctx.NextWord >= kNumWords) return false;

    uint8_t Cells[16];
    DeadLines_BuildColumn(Setting / kNumDeadLinesModes, Mode - 1u, _Ctx.NextWord / 2, Cells);
    *pAddress = _Ctx.NextWord;
    *pCells = 0;
    for (unsigned i = 0; i < 8; i++) *pCells |= (uint32_t)Cells[_Ctx.NextWord % 2 * 8 + i] << 4 * i;
    _Ctx.NextWord++;
    return true;
}

OSD_Result_t DeadLines_ApplySetting(SettingValue_t const *const pValue)
{
    if (pValue == NULL) return kOSD_Result_Err_NullDataPtr;
    if (pValue->eType != kSettingDataType_U8) return kOSD_Result_Err_UnexpectedSettingDataType;
    const uint8_t Value = pValue->U8 < kNumDeadLinePatterns * kNumDeadLinesModes ? pValue->U8 : 0;
    _Ctx.Mode = Value % kNumDeadLinesModes;
    _Ctx.Pattern = Value / kNumDeadLinesModes;
    return kOSD_Result_Ok;
}

void DeadLines_RegisterOnUpdateCb(fnOnUpdateCb_t fnOnUpdate)
{
    _Ctx.fnOnUpdateCb = fnOnUpdate;
}
