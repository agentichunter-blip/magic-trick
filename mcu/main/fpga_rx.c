#include "core_switch.h"
#include "native_state_control.h"
#include "fpga_rx.h"

#include "battery.h"
#include "brightness.h"
#include "cart_link.h"
#include "cart_bulk.h"
#include "color_correct_lcd.h"
#include "color_temp_hotkey.h"
#include "gbc_color_temp.h"
#include "color_correct_usb.h"
#include "driver/uart.h"
#include "esp_console.h"
#include "esp_err.h"
#include "esp_log.h"
#include "fpga_common.h"
#include "fpga_tx.h"
#include "pc_backup.h"
#include "gb_look.h"
#include "esp_timer.h"
#include "frameblend.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fpga_decode.h"
#include "fw.h"
#include "osd.h"
#include "pwrmgr.h"
#include "player_num.h"
#include "silent.h"
#include "style.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    kRxFlag_Resume = (1 << 0),
    kRxFlag_UseBrightness = (1 << 1),
} RxFlags_t;

static const char* TAG = "FpgaRx";
static uint8_t RxBuffer[kSysMgmtConsts_RxBufferSize]; // Allocate enough room to store several messages
enum { kRxTraceSize = 64 };
static uint8_t RxTrace[kRxTraceSize];
static uint32_t RxTracePosition;
static portMUX_TYPE RxTraceLock = portMUX_INITIALIZER_UNLOCKED;

// Declare a variable to hold the handle of the created event group.
static EventGroupHandle_t xEventGroupHandle = NULL;

// Declare a variable to hold the data associated with the created event group.
static StaticEventGroup_t xCreatedEventGroup;

static void ProcessMessage(const RxMsg_t *const pMsg);

static void PrintRxTrace(const char *pPrefix)
{
    uint8_t Trace[kRxTraceSize];
    const uint32_t End = FPGA_Rx_GetTracePosition();
    const uint32_t Start = End > sizeof(Trace) ? End - sizeof(Trace) : 0;
    const size_t Length = FPGA_Rx_CopyTraceSince(Start, Trace, sizeof(Trace));
    printf("%s end=%lu bytes=%u data=", pPrefix, (unsigned long)End,
           (unsigned)Length);
    for (size_t i = 0; i < Length; ++i)
    {
        printf("%02x", Trace[i]);
    }
    printf("\n");
}

uint32_t FPGA_Rx_GetTracePosition(void)
{
    uint32_t Position;
    portENTER_CRITICAL(&RxTraceLock);
    Position = RxTracePosition;
    portEXIT_CRITICAL(&RxTraceLock);
    return Position;
}

size_t FPGA_Rx_CopyTraceSince(uint32_t StartPosition, uint8_t *pOutput,
                              size_t Capacity)
{
    if (pOutput == NULL || Capacity == 0)
    {
        return 0;
    }
    portENTER_CRITICAL(&RxTraceLock);
    uint32_t Available = RxTracePosition - StartPosition;
    if (Available > kRxTraceSize)
    {
        StartPosition = RxTracePosition - kRxTraceSize;
        Available = kRxTraceSize;
    }
    if (Available > Capacity)
    {
        StartPosition += Available - Capacity;
        Available = Capacity;
    }
    for (uint32_t i = 0; i < Available; ++i)
    {
        pOutput[i] = RxTrace[(StartPosition + i) % kRxTraceSize];
    }
    portEXIT_CRITICAL(&RxTraceLock);
    return Available;
}

static int ConsoleRxTrace(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    PrintRxTrace("FPGA_RX_TRACE");
    return 0;
}

esp_err_t FPGA_Rx_RegisterConsoleCommand(void)
{
    const esp_console_cmd_t Command = {
        .command = "fpgarxtrace",
        .help = "Print the last 64 raw bytes received from the FPGA",
        .hint = NULL,
        .func = ConsoleRxTrace,
        .argtable = NULL,
    };
    const esp_console_cmd_t Look = {
        .command = "gblook",
        .help = "Original Game Boy look: gblook 0|1|2 or gblook pal C0 C1 C2 C3",
        .hint = NULL,
        .func = GbLook_Console,
        .argtable = NULL,
    };
    (void)esp_console_cmd_register(&Look);
    return esp_console_cmd_register(&Command);
}

void FPGA_RxTask(void *arg)
{
    (void)arg;

    xEventGroupHandle = xEventGroupCreateStatic( &xCreatedEventGroup );

    uint8_t *const pRxBuffer = RxBuffer;
    if (pRxBuffer == NULL)
    {
        ESP_LOGE(TAG, "Failed to allocate read buffer. Aborting!");
        return;
    }

    FPGA_Rx_Resume();

    while (1)
    {
        //Only run when we're given permission to do so.
        (void) xEventGroupWaitBits(
            xEventGroupHandle,
            kRxFlag_Resume,
            pdFALSE,        // Do not clear the Resume flag
            pdTRUE,         // Wait for this bit
            portMAX_DELAY
        );

        int32_t ByteCount = uart_read_bytes(UART_NUM_1, pRxBuffer, 1,
                                            pdMS_TO_TICKS(10));

        size_t BufferedBytes = 0;
        if (ByteCount > 0 &&
            uart_get_buffered_data_len(UART_NUM_1, &BufferedBytes) == ESP_OK &&
            BufferedBytes > 0)
        {
            const size_t Capacity = sizeof(RxBuffer) - (size_t)ByteCount;
            const size_t ToRead = BufferedBytes < Capacity
                ? BufferedBytes : Capacity;
            const int32_t Additional = uart_read_bytes(
                UART_NUM_1, &pRxBuffer[ByteCount], ToRead, 0);
            if (Additional > 0)
            {
                ByteCount += Additional;
            }
        }

        if (ByteCount > 0)
        {
            portENTER_CRITICAL(&RxTraceLock);
            for (int32_t i = 0; i < ByteCount; ++i)
            {
                RxTrace[RxTracePosition % kRxTraceSize] = pRxBuffer[i];
                ++RxTracePosition;
            }
            portEXIT_CRITICAL(&RxTraceLock);

            // The system will enter a low power mode if enough time passes without any received serial data to save power.
            PwrMgr_IdleTimerPet();
        }

        for (size_t i = 0; i < ByteCount; i++)
        {
            FpgaDecode_Feed(pRxBuffer[i], ProcessMessage);
        }
    }

    ESP_LOGE(TAG, "RxTask loop exited");

    free(pRxBuffer);
}

void FPGA_Rx_Resume(void)
{
   (void) xEventGroupSetBits(xEventGroupHandle, kRxFlag_Resume);
}

void FPGA_Rx_Pause(void)
{
   (void) xEventGroupClearBits(xEventGroupHandle, kRxFlag_Resume);
}

void FPGA_Rx_UseBrightnessReadback(void)
{
   (void) xEventGroupSetBits(xEventGroupHandle, kRxFlag_UseBrightness);
}

/* Logs the board revision the FPGA reports in battery packets (bit 15), once
 * per change: original boards (100-0171) or revised ones (100-0843). */
static void LogBoardRevision(const uint16_t RawBattery)
{
    static int Logged = -1;
    const int Revised = (int)(RawBattery >> 15);
    if (Revised != Logged)
    {
        Logged = Revised;
        printf("BOARD revision=%s\n", Revised ? "revised" : "original");
    }
}

static void ProcessMessage(const RxMsg_t *const pMsg)
{
    if (pMsg == NULL)
    {
        return;
    }

    // Valid message reconstructed, process the message
    float result;
    uint16_t rxdata;
    if (pMsg->Header == kSysMgmtConsts_HeaderV1Marker)
    {
        // V1 of the protocol has a weird quirk where only the lower 7-bits are used. I suspect it's because it
        // keeps the header marker unique (0x8A) which has the most significant bit set.
        rxdata = ((uint16_t)pMsg->Payload[1] << 7 | pMsg->Payload[0]);
    }
    else
    {
        rxdata = ((uint16_t)pMsg->Payload[0] << 8 | pMsg->Payload[1]);
    }

    switch(pMsg->Addr)
    {
        case kRxCmd_VoltageAA:
        {
            /* ModRetro v4.6: bit 15 names the PCB revision (0 = 100-0171_06,
             * 1 = 100-0843-02, scale 0.9 found empirically). FPGAs that
             * predate it send 0 there. */
            const uint8_t pcb_version = (uint8_t)(rxdata >> 15);
            result = (float)(rxdata & 0x7FFF)/2048.0f;
            if (pcb_version == 1)
            {
                result = 0.9f * (470.0f + 100.0f)*(result/(100.0f));
            }
            else
            {
                result = (10.0f + 2.2f)*(result/(2.2f));
                result = result - 0.1f;
            }
            LogBoardRevision(rxdata);
            Battery_UpdateVoltage(result, kBatteryKind_AA);
            break;
        }
        case kRxCmd_VoltageLiPo:
        {
            /* ModRetro v4.6: bit 15 names the PCB revision (0 = 100-0171_06,
             * 1 = 100-0843-02, scale 0.9 found empirically). FPGAs that
             * predate it send 0 there. */
            const uint8_t pcb_version = (uint8_t)(rxdata >> 15);
            result = (float)(rxdata & 0x7FFF)/2048.0f;
            if (pcb_version == 1)
            {
                result = 0.9f * (470.0f + 100.0f)*(result/(100.0f));
            }
            else
            {
                result = (10.0f + 2.2f)*(result/(2.2f));
                result = result - 0.1f;
            }
            LogBoardRevision(rxdata);
            Battery_UpdateVoltage(result, kBatteryKind_LiPo);
            break;
        }
        case kRxCmd_Buttons:
            if ((rxdata & kButtonBits_MenuEnAlt) != 0 || (rxdata & kButtonBits_MenuEn) != 0)
            {
                OSD_SetVisiblityState(false);
            }
            else
            {
                OSD_SetVisiblityState(true);
            }
            {
                /* ModRetro v4.6 hotkey, menu closed: in color games Menu + Up
                 * is warmer and Menu + Down cooler (the same steps as A/B on
                 * COLOR TEMP); in Game Boy games Menu + Up/Down cycles the
                 * palette. Tx may be paused while the OSD is hidden. */
                static ColorTempHotkey_t ColorTempKeys;
                const int ColorTempStep = ColorTempHotkey_Update(&ColorTempKeys, (uint16_t)rxdata);
                if (ColorTempStep != 0)
                {
                    FPGA_Tx_Resume();
                    if (Style_IsGBCMode())
                        (void)GBCColorTemp_OnButton(ColorTempStep > 0 ? kButton_A : kButton_B, kButtonState_Pressed, NULL);
                    else
                        Style_CycleFromHotkey(ColorTempStep > 0);
                }
                static GbLookKeys_t LookKeys;
                if (GbLook_Keys(&LookKeys, (uint16_t)rxdata, (uint32_t)(esp_timer_get_time() / 1000)) &&
                    CoreSwitch_IsCore(kCoreSystem_GB) && !Style_IsGBCMode())
                {
                    GbLook_Set(!GbLook_IsOn());
                    FPGA_Tx_Resume();
                }
            }
            Button_UpdateRouted(rxdata, NativeStateControl_Buttons(rxdata));
            break;
        case kRxCmd_AudioBrightness:
        {
            uint8_t temp = 127-(rxdata & 0x7F);
            temp = (uint8_t)(((float)temp)*1.08695652173913f);
            const float volume = temp > 100 ? 100 : temp;
            const uint8_t headphone = (rxdata >> 7) & 0x1;
            const uint8_t lcd_brightness = rxdata >> 8;

            (void)volume;
            (void)headphone;

            // Ignore this when the OSD is active since the MCU always has the latest brightness value
            if (OSD_IsVisible() == false)
            {
                if (PwrMgr_IsLPMActive() == false)
                {
                    Brightness_Update(lcd_brightness + 1);  // Brightness module expects 1-indexed data but the display uses zero-indexed
                }
            }

            if ((xEventGroupWaitBits(xEventGroupHandle, kRxFlag_UseBrightness, pdTRUE, pdFALSE, 0) & kRxFlag_UseBrightness) == kRxFlag_UseBrightness)
            {
                FPGA_Tx_SendAll();
                FPGA_Tx_Resume();
            }
            break;
        }
        case kRxCmd_SysCtl:
            (void) rxdata;
            break;
        case kRxCmd_PMIC:
        {
            const uint16_t pmic = rxdata;
            const uint16_t kmChargingStatus = (0x3 << 4);
            const uint16_t kChargingOn = (0x2 << 4);
            const bool IsCharging = ((pmic & kmChargingStatus) == kChargingOn);
            Battery_SetChargingStatus(IsCharging);
            break;
        }
        case kRxCmd_FWVer:
        {
            const uint8_t fpga_debug = ( ((rxdata >> 12) & 1) == 1);
            const uint8_t fpga_version_minor = (uint8_t)((rxdata >> 6) & 0x3F);
            const uint8_t fpga_version_major = (uint8_t)((rxdata >> 0) & 0x3F);
            Firmware_SetFPGAVersion(fpga_version_major, fpga_version_minor, fpga_debug);
            const CoreSystem_t PreviousCore = CoreSwitch_Current();
            CoreSwitch_ObserveVersion(fpga_version_major, fpga_version_minor);
            /* What system control bit 15 means depends on the core (fpga_tx.c). */
            if (CoreSwitch_Current() != PreviousCore) FPGA_Tx_SendSysCtl();
            break;
        }
        case kRxCmd_StatusExtended:
        {
            const bool InLPM = (bool)(pMsg->PayloadU32 & 1);
            const bool GBCMode = (bool)((pMsg->PayloadU32 >> 1) & 1);

            PwrMgr_SetLPM(InLPM);
            /* Game Gear games are color games too: Color Temp tab, no palette. */
            const bool ColorCore = CoreSwitch_IsTarget(true) || CoreSwitch_IsCore(kCoreSystem_Lynx) || CoreSwitch_IsCore(kCoreSystem_NES) ||
                             CoreSwitch_IsCore(kCoreSystem_Mini) || CoreSwitch_IsCore(kCoreSystem_Atari) ||
                             CoreSwitch_IsCore(kCoreSystem_NGP) || CoreSwitch_IsCore(kCoreSystem_Pico8);
            /* With USB TRANSFERS on no game runs and the Game Boy core always says color: keep the
             * last game's tab (Palette after a start-up). Sent again whenever the menu is open. */
            if (ColorCore || !PCBackup_IsEnabled()) Style_SetGBCMode(GBCMode || ColorCore);
            break;
        }
        case kRxCmd_Reserved:
        {
            break;
        }
        case kRxCmd_BGPalette:
        {
            if (pMsg->Len == 8) 
            {
                uint64_t paletteBGRaw = 0;
                memcpy(&paletteBGRaw, pMsg->Payload, 8);
                const uint64_t paletteBG = __builtin_bswap64(paletteBGRaw);
                Style_SetHKPalette(paletteBG);
            } else 
            {
                ESP_LOGW(TAG, "BG Palette readback: unexpected length %d", pMsg->Len);
            }
            break;

        }
        case kRxCmd_CartMaintenance:
            CartLink_OnResponse(pMsg->Payload, pMsg->Len);
            break;
        case kRxCmd_CartStream:
            CartBulk_OnStreamEvent(pMsg->Payload, pMsg->Len);
            break;
        default:
            ESP_LOGE(TAG, "Unknown cmd: %d", pMsg->Addr);
            break;
    }

    Brightness_SetLowPowerOverride(PwrMgr_IsLPMActive());
}
