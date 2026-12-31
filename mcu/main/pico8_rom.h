#pragma once
/* PICO-8 games (.p8c): carts compiled on a computer for the PICO-8 core (fpga/cores/pico8, P8_MiSTer cut down), and the
 * core's own BIOS, CHROMAGIC/BIOS/pico8.rom (P8_MiSTer's boot.rom). Both start with a jump and carry the version of the
 * BIOS they belong to: a cart runs only on the BIOS it was compiled for.
 *
 *   0x04  "P8X1" (cart)      0x08  offset of the program, its size (LE32 each; together the file's size)
 *   0x10  "P8V1", then the version as text, 28 bytes
 *
 * In PSRAM (p8_pager.sv): the BIOS from window offset 0, the cart from 0x1A8000, and in the 1 KiB at PSRAM address 0xFC00,
 * between the shell's two pictures, the save file and at the end "P8M1" and the cart's size.
 *
 * The save file (.SAV) is one block as the BIOS writes it, like P8_MiSTer's: "P8D1", the length and text of the game's
 * cartdata id, and its 64 values from byte 0x100. The core keeps it (p8_save.sv) and says when the game has written it. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_err.h"

enum {
    kPico8InfoBlock = 0x00FC00,      /* PSRAM address of the 1 KiB block with the info at its end */
    kPico8InfoOffset = 0x3F0,
    kPico8SaveBytes = 512,
    kPico8SnapshotBlock = 64,        /* the core has one block; its shell takes 64-108 while a game runs (src/top.v) */
    /* Save states (p8_save.sv): the BIOS writes or reads the state itself, in blocks of 1 KiB, and waits for each. */
    kPico8StateSaveBlock = 65,       /* requests like the one above: start a save, a load; end it */
    kPico8StateLoadBlock = 66,
    kPico8StateEndBlock = 67,
    kPico8StateReady = 0x4000,       /* a block's number: this, and what the BIOS wants from us */
    kPico8StateWanted = 0x8000,
    kPico8StateNumber = 0x3fff,
    kPico8StateHeadBytes = 32,       /* block 0 comes first without them, and at the end with nothing else */
    kPico8FileAddress = 0x1A8000,    /* window offsets */
    kPico8HeaderBytes = 0x30,
    kPico8VersionOffset = 0x10,
    kPico8VersionBytes = 0x20,
    /* The BIOS this core is made for: 1.3.0 e8c2d88 2026-12-15. */
    kPico8BiosBytes = 1724272,
    /* Pages of 16 KiB: half of the memory at most, the rest is the game's to start in. */
    kPico8MaxBytes = 4 * 1024 * 1024,
};
#ifndef PICO8_BIOS_CRC
#define PICO8_BIOS_CRC 0x71facda8u
#endif
#define PICO8_BIOS_PATH "/sdcard/CHROMAGIC/BIOS/pico8.rom"

typedef struct { uint32_t Size; } Pico8RomInfo_t;

static inline uint32_t Pico8Rom_Le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline esp_err_t Pico8Rom_ReadHeader(FILE *pFile, uint8_t Header[kPico8HeaderBytes], uint32_t *pSize)
{
    if (fseek(pFile, 0, SEEK_END)) return ESP_FAIL;
    const long Size = ftell(pFile);
    if (Size < 0 || fseek(pFile, 0, SEEK_SET)) return ESP_FAIL;
    *pSize = (uint32_t)Size;
    if (Size <= kPico8HeaderBytes) return ESP_ERR_INVALID_SIZE;
    return fread(Header, 1, kPico8HeaderBytes, pFile) == kPico8HeaderBytes ? ESP_OK : ESP_FAIL;
}
/* INVALID_RESPONSE: not a prepared game, or cut short; INVALID_SIZE: too big; NOT_FOUND: no BIOS on the card;
 * NOT_SUPPORTED: another file under the BIOS's name; INVALID_VERSION: the game was made for another BIOS. */
static inline esp_err_t Pico8Rom_Inspect(FILE *pRom, FILE *pBios, Pico8RomInfo_t *pInfo)
{
    uint8_t Game[kPico8HeaderBytes], Bios[kPico8HeaderBytes];
    uint32_t BiosSize = 0;
    pInfo->Size = 0;
    esp_err_t Result = Pico8Rom_ReadHeader(pRom, Game, &pInfo->Size);
    if (Result == ESP_ERR_INVALID_SIZE) return ESP_ERR_INVALID_RESPONSE;
    if (Result != ESP_OK) return Result;
    if (memcmp(Game + 4, "P8X1", 4) || memcmp(Game + kPico8VersionOffset, "P8V1", 4) ||
        (uint64_t)Pico8Rom_Le32(Game + 8) + Pico8Rom_Le32(Game + 12) != pInfo->Size) return ESP_ERR_INVALID_RESPONSE;
    if (pInfo->Size > kPico8MaxBytes) return ESP_ERR_INVALID_SIZE;
    if (pBios == NULL) return ESP_ERR_NOT_FOUND;
    Result = Pico8Rom_ReadHeader(pBios, Bios, &BiosSize);
    if (Result == ESP_FAIL) return Result;
    if (Result != ESP_OK || BiosSize != kPico8BiosBytes || memcmp(Bios + kPico8VersionOffset, "P8V1", 4))
        return ESP_ERR_NOT_SUPPORTED;
    return memcmp(Game + kPico8VersionOffset, Bios + kPico8VersionOffset, kPico8VersionBytes) ? ESP_ERR_INVALID_VERSION : ESP_OK;
}
static inline bool Pico8Rom_IsSave(const uint8_t *p) { return !memcmp(p, "P8D1", 4); }
/* The last 1 KiB below the panel picture: the save file (NULL: none yet), zeros, then the info. */
static inline void Pico8Rom_InfoBlock(uint32_t Size, const uint8_t *pSave, uint8_t Block[1024])
{
    memset(Block, 0, 1024);
    if (pSave != NULL) memcpy(Block, pSave, kPico8SaveBytes);
    memcpy(Block + kPico8InfoOffset, "P8M1", 4);
    for (unsigned i = 0; i < 4; ++i) Block[kPico8InfoOffset + 4 + i] = (uint8_t)(Size >> (8 * i));
}
