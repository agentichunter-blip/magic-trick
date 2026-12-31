#pragma once

#include "driver/spi_master.h"
#include "esp_err.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    kCartBulkBlockSize = 1024,
    kCartBulkMetadataSize = 12,
    /* Largest cart the linear access reaches: MBC5 banking with up to 3 bank
     * bits at 0x3000 (11 in all, as on the ChisFlash-MBC5 MAX), 2048 x 16 KiB. */
    kCartBulkMaxCart = 32 << 20,
};

esp_err_t CartBulk_Init(spi_device_handle_t Spi);

esp_err_t CartBulk_Begin(void);
/* The last bulk-transfer failure's detail ("" if none yet), for diaglog. */
const char *CartBulk_LastFail(void);
void CartBulk_End(void);

bool CartBulk_DisplayTransferBegin(void);
void CartBulk_DisplayTransactionQueued(void);
void CartBulk_DisplayTransferEnd(void);

esp_err_t CartBulk_ReadBlock(uint16_t Address,
                             uint8_t Data[kCartBulkBlockSize]);

esp_err_t CartBulk_ReadVirtualBlock(uint16_t Sequence,
                                    uint8_t Data[kCartBulkBlockSize]);

/* PICO-8 save states: the block the core has ready (its number), without reading it, and "taken" / "delivered". */
esp_err_t CartBulk_ReadVirtualStatus(bool *pReady, uint16_t *pSequence);
esp_err_t CartBulk_AnswerVirtualBlock(uint16_t Sequence);

esp_err_t CartBulk_WritePSRAMBlock(uint32_t Address,
                                   const uint8_t Data[kCartBulkBlockSize]);

esp_err_t CartBulk_WriteCartBlock(uint16_t Address, const uint8_t *pData,
                                  size_t Size);
esp_err_t CartBulk_ProgramCartBlock(uint16_t Address, const uint8_t *pData,
                                    uint8_t Mode);

esp_err_t CartBulk_ReadRangeBegin(uint16_t Address, uint8_t BlockCount);
esp_err_t CartBulk_ReadMappedRangeBegin(uint16_t ReadAddress,
                                        uint8_t BlockCount,
                                        uint16_t WriteAddress,
                                        uint8_t WriteValue);
esp_err_t CartBulk_ReadRangeNext(uint8_t Data[kCartBulkBlockSize]);
esp_err_t CartBulk_ReadRangeEnd(void);
esp_err_t CartBulk_ReadRangeAbort(void);

/* Linear (MBC5) cartridge access, within a CartBulk session. Enter takes the
 * cartridge bus (ESP_ERR_NOT_FOUND: no cartridge); Exit returns it. */
bool CartBulk_IsSessionActive(void);
esp_err_t CartBulk_CartEnter(bool *pPresent);
esp_err_t CartBulk_CartExit(void);
esp_err_t CartBulk_ReadCart(uint32_t Offset, uint8_t *pData, uint32_t Blocks);
esp_err_t CartBulk_CartWrite(uint16_t Address, uint8_t Value);
esp_err_t CartBulk_ProgramCart(uint32_t Offset, const uint8_t Data[kCartBulkBlockSize], uint8_t Mode);

void CartBulk_OnStreamEvent(const uint8_t *pPayload, size_t Length);

esp_err_t CartBulk_RegisterConsoleCommand(void);

esp_err_t CartBulk_SendUSBBlock(const uint8_t *pData, size_t Size, uint8_t Sequence);
