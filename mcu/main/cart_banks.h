#pragma once
/* Which ROM banks of a flash cartridge the installer may write.
 *
 * Every write (and the read that plans it) switches banks the MBC5 way:
 * 0x3000 = bank bit 8 (bits 8-10 on carts past 8 MiB, such as the
 * ChisFlash-MBC5 MAX), 0x2000 = bank bits 0-7, and bank 0 is a real bank in
 * the 0x4000 window. A cart whose controller acts like an MBC1 or MBC3
 * (e.g. a BennVenn MBC3 cart) maps bank 0 there as bank 1 and keeps only 7
 * bank bits, so its banks repeat every 2 MB: erasing and programming past
 * that would land on the start of the chip. One with 8 bits repeats every
 * 4 MB.
 *
 * CartBanks_Check reads a few blocks before anything is written. Where they
 * hold data it tells the two apart: an MBC1/MBC3-like cart is refused
 * (ESP_ERR_INVALID_VERSION), banks that repeat at 4, 8 or 16 MB cap
 * *pCapacity there. Blocks that read blank tell nothing: the capacity stays
 * as it is up to 8 MiB (what every MBC5 reaches) and is capped there above. */
#include <stdint.h>
#include "esp_err.h"

enum { kCartBanksFixed = 0xffff }; /* Bank argument: bank 0 at 0x0000, no bank switch */

/* Read the 1 KiB block at InBank (a multiple of 1 KiB below 16 KiB) of Bank
 * through the 0x4000 window, or of the fixed bank 0 for kCartBanksFixed. */
typedef esp_err_t (*CartBanksRead_t)(void *pContext, uint16_t Bank, uint16_t InBank, uint8_t *pBlock);

esp_err_t CartBanks_Check(uint32_t *pCapacity, CartBanksRead_t Read, void *pContext, uint8_t *pBlock);
