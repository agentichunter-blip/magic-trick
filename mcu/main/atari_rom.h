#pragma once
/* Atari core games: Atari 7800 (.a78) and Atari 5200 (.a52) on one FPGA
 * image (fpga/cores/atari/atari_board_core.sv). The MCU writes a 4 KiB info
 * block at the start of the PSRAM ROM window (a 5200 game's BIOS in its
 * second half) and the game file, as it is, at window offset 0x1000.
 * Info block (little endian; the rest is zero):
 *   0-3   'A','T','R','1'
 *   4-7   file size in bytes
 *   8     system: 1 Atari 7800, 2 Atari 5200
 *   9     7800: bit 0 the file starts with a 128-byte A78 header
 *         5200: cartridge type, MiSTer's numbers (0x04 32K, 0x06 16K two
 *         chips, 0x07 Bounty Bob 40K, 0x10 16K one chip, 0x13 8K, 0x14 4K,
 *         0x47-0x4A SuperCart 64K-512K)
 *   10-11 7800 cartridge type word (A78 header bytes 53-54)
 *   12    7800 mapper (A78 v4 header byte 64; 5 = ACE)
 *   13    7800: bit 0 PAL, bit 1 left difficulty A, bit 2 right difficulty A
 *         5200: bit 0 Bounty Bob file in the "type 1" order (first byte 0x2F)
 *   0x800 5200: the BIOS, 2 KB (AltirraOS 5200, atari5200_bios.h)
 *
 * A 7800 game without an A78 header runs by its size (up to 48 KB plain,
 * bigger as SuperGame); a header tells the board, POKEY and PAL. Headerless
 * Activision games are found by their reset vectors and the POKEY ones by CRC. A 16 KB 5200
 * game is one chip or two: its start and code tell (AtariRom_A52Two16), and a name tag
 * "(one chip)" or "(two chip)" overrides that. A 7800 game without a header
 * is PAL when its name has a PAL region tag (as NES games). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_err.h"
#include "nes_rom.h" /* NesRom_PalRegion: the same region tags */

enum {
    kAtariInfoSize = 14,
    kAtariInfoBytes = 0x1000,
    kAtariBiosOffset = 0x0800,
    kAtariBiosBytes = 0x0800,
    kAtariFileAddress = 0x1000,
    kAtariSystem7800 = 1,
    kAtariSystem5200 = 2,
    kAtariA78HeaderBytes = 128,
    /* The core refuses bigger files (atari_board_core.sv S_INFO). */
    kAtari7800MaxBytes = 0x100000 + kAtariA78HeaderBytes,
    kAtari5200MaxBytes = 0x80000,
    kAtari7800FlagHeader = 0x01,
    kAtari7800CartActivision = 0x0100,   /* A78 header byte 53 bit 0 */
    kAtari7800ActivisionBytes = 0x20000,
    kAtari7800ActivisionReset = 0x1DFFC,
    kAtari7800CartPokey4000 = 0x0001,    /* A78 header byte 54 bit 0 */
    kAtari7800FlagPal = 0x01,
    kAtari5200FlagBountyType1 = 0x01,
    kAtari5200Type32K = 0x04,
    kAtari5200Type16KTwo = 0x06,
    kAtari5200TypeBounty = 0x07,
    kAtari5200Type16KOne = 0x10,
    kAtari5200Type8K = 0x13,
    kAtari5200Type4K = 0x14,
    kAtari5200TypeSuper64K = 0x47,
};

typedef struct {
    uint8_t System;      /* kAtariSystem*, 0 = not an Atari core file */
    uint32_t Size;       /* the whole file */
    uint8_t Type;        /* info byte 9 */
    uint16_t CartType;   /* 7800 A78 cartridge type word */
    uint8_t Mapper;
    uint8_t Flags;       /* info byte 13 */
    char Title[33];      /* A78 header title, else empty */
} AtariRomInfo_t;

static inline uint8_t AtariRom_SystemForPath(const char *pPath)
{
    const char *pDot = pPath ? strrchr(pPath, '.') : NULL;
    const char *pSlash = pPath ? strrchr(pPath, '/') : NULL;
    if (!pDot || (pSlash && pDot < pSlash)) return 0;
    return !strcasecmp(pDot, ".a78") ? kAtariSystem7800 : !strcasecmp(pDot, ".a52") ? kAtariSystem5200 : 0;
}

/* Plain-text system names (game titles in state files and the menu). */
static inline const char *AtariRom_SystemName(uint8_t System)
{
    return System == kAtariSystem7800 ? "ATARI 7800" : System == kAtariSystem5200 ? "ATARI 5200" : "ATARI";
}

static inline void AtariRom_InfoBlock(const AtariRomInfo_t *pInfo, uint8_t Out[kAtariInfoSize])
{
    memset(Out, 0, kAtariInfoSize);
    memcpy(Out, "ATR1", 4);
    Out[4] = (uint8_t)pInfo->Size; Out[5] = (uint8_t)(pInfo->Size >> 8);
    Out[6] = (uint8_t)(pInfo->Size >> 16); Out[7] = (uint8_t)(pInfo->Size >> 24);
    Out[8] = pInfo->System;
    Out[9] = pInfo->Type;
    Out[10] = (uint8_t)pInfo->CartType; Out[11] = (uint8_t)(pInfo->CartType >> 8);
    Out[12] = pInfo->Mapper;
    Out[13] = pInfo->Flags;
}

/* A78 header: version byte, then "ATARI7800" at bytes 1-9. */
static inline bool AtariRom_A78Header(const uint8_t *pHeader, size_t Length)
{
    return Length >= kAtariA78HeaderBytes && !memcmp(pHeader + 1, "ATARI7800", 9);
}

/* Reads an A78 header into the info (cartridge type, mapper, PAL, title). */
static inline void AtariRom_A78Parse(const uint8_t Header[kAtariA78HeaderBytes], AtariRomInfo_t *pInfo)
{
    pInfo->Type |= kAtari7800FlagHeader;
    pInfo->CartType = (uint16_t)(Header[53] << 8 | Header[54]);
    /* Byte 64 is the v4 mapper; older headers leave it zero. */
    pInfo->Mapper = Header[0] >= 4 ? Header[64] : 0;
    if (Header[57] & 1) pInfo->Flags |= kAtari7800FlagPal;
    size_t n = 0;
    for (size_t i = 17; i < 49 && Header[i]; ++i)
        if (n < sizeof(pInfo->Title) - 1) pInfo->Title[n++] = (Header[i] >= 0x20 && Header[i] < 0x7f) ? (char)Header[i] : ' ';
    while (n && pInfo->Title[n - 1] == ' ') --n;
    pInfo->Title[n] = 0;
}

/* 16 KB 5200 games. A two-chip cartridge has the file's first 8 KB at $4000
 * (mirrored at $6000) and the second at $8000 (mirrored at $A000); a one-chip
 * game is the whole 16 KB at $8000-$BFFF. Nothing in the file says which, so:
 * a start address (the last two bytes) below $8000 is two chips; else the
 * layout that puts real 6502 code at the start wins; else the layout under
 * which more JSR targets are real instructions, two chips only by a clear
 * margin (a fifth of the JSRs). Agrees with MAME's 5200 list on all 61 of its
 * 16 KB games in the No-Intro set (2026-12-27). */
static const uint8_t kAtari6502Length[64] = {   /* 2 bits each; 0 = undocumented */
    0x09, 0x28, 0x19, 0x3c, 0x0a, 0x28, 0x0d, 0x3c, 0x0b, 0x2a, 0x19, 0x3f, 0x0a, 0x28, 0x0d, 0x3c,
    0x09, 0x28, 0x19, 0x3f, 0x0a, 0x28, 0x0d, 0x3c, 0x09, 0x28, 0x19, 0x3f, 0x0a, 0x28, 0x0d, 0x3c,
    0x08, 0x2a, 0x11, 0x3f, 0x0a, 0x2a, 0x1d, 0x0c, 0x2a, 0x2a, 0x19, 0x3f, 0x0a, 0x2a, 0x1d, 0x3f,
    0x0a, 0x2a, 0x19, 0x3f, 0x0a, 0x28, 0x0d, 0x3c, 0x0a, 0x2a, 0x19, 0x3f, 0x0a, 0x28, 0x0d, 0x3c,
};
/* Length of a documented opcode other than BRK, else 0. */
static inline int AtariRom_OpLength(uint8_t Op)
{
    return Op ? (kAtari6502Length[Op >> 2] >> ((Op & 3) * 2)) & 3 : 0;
}
/* File offset of a CPU address, -1 where the layout maps nothing. */
static inline int32_t AtariRom_A52Offset(bool Two, uint16_t Address)
{
    if (Address >= 0xc000) return -1;
    if (!Two) return Address >= 0x8000 ? (Address & 0x3fff) : -1;
    if (Address < 0x4000) return -1;
    return (Address >= 0x8000 ? 0x2000 : 0) + (Address & 0x1fff);
}
/* The first six instructions at the start are documented opcodes. */
static inline bool AtariRom_A52StartOk(const uint8_t *pRom, bool Two, uint16_t Start)
{
    int32_t At = AtariRom_A52Offset(Two, Start);
    for (int i = 0; i < 6; ++i) {
        if (At < 0 || At >= 0x4000) return false;
        const int Length = AtariRom_OpLength(pRom[At]);
        if (!Length) return false;
        At += Length;
    }
    return true;
}
static inline bool AtariRom_A52Two16(const uint8_t pRom[0x4000])
{
    const uint16_t Start = (uint16_t)(pRom[0x3ffe] | pRom[0x3fff] << 8);
    if (Start < 0x8000) return true;
    const bool OneOk = AtariRom_A52StartOk(pRom, false, Start), TwoOk = AtariRom_A52StartOk(pRom, true, Start);
    if (OneOk != TwoOk) return TwoOk;
    uint32_t Jsrs = 0, OneGood = 0, TwoGood = 0;
    for (int i = 0; i + 2 < 0x4000; ++i) {
        if (pRom[i] != 0x20) continue;
        const uint16_t Target = (uint16_t)(pRom[i + 1] | pRom[i + 2] << 8);
        if (Target < 0x4000 || Target >= 0xc000) continue;
        ++Jsrs;
        const int32_t One = AtariRom_A52Offset(false, Target), Two = AtariRom_A52Offset(true, Target);
        if (One >= 0 && AtariRom_OpLength(pRom[One])) ++OneGood;
        if (Two >= 0 && AtariRom_OpLength(pRom[Two])) ++TwoGood;
    }
    return TwoGood > OneGood && (TwoGood - OneGood) * 5 > Jsrs;
}

/* Name tags for 16 KB 5200 games: 1 one chip, 2 two chips, 0 none. */
static inline int AtariRom_A52ChipTag(const char *pPath)
{
    const char *pName = pPath ? strrchr(pPath, '/') : NULL;
    pName = pName ? pName + 1 : pPath;
    for (const char *p = pName; p && *p; ++p) {
        if (!strncasecmp(p, "one chip", 8) || !strncasecmp(p, "1 chip", 6) || !strncasecmp(p, "1chip", 5)) return 1;
        if (!strncasecmp(p, "two chip", 8) || !strncasecmp(p, "2 chip", 6) || !strncasecmp(p, "2chip", 5)) return 2;
    }
    return 0;
}

/* The 5200 cartridge type a file size means (MiSTer's loader); 0 = no such
 * cartridge. 16 KB needs AtariRom_A52Two16 / the name tag. */
static inline uint8_t AtariRom_A52TypeForSize(uint32_t Size)
{
    switch (Size) {
    case 0x1000: return kAtari5200Type4K;
    case 0x2000: return kAtari5200Type8K;
    case 0x4000: return kAtari5200Type16KTwo;
    case 0x8000: return kAtari5200Type32K;
    case 40960: return kAtari5200TypeBounty;
    case 0x10000: return 0x47;
    case 0x20000: return 0x48;
    case 0x40000: return 0x49;
    case 0x80000: return 0x4a;
    default: return 0;
    }
}

/* Activision's two 7800 games (Double Dragon, Rampage) switch 8 KB banks by
 * writing to $FF80-$FF87 and keep their reset vector in the second-to-last
 * 8 KB of the 128 KB file, which the core maps at $E000. Without a header
 * they would run as SuperGame, whose reset vector (file bytes 0x1FFFC-D) is
 * useless in both ($0000 and $FFFF), so they hang before anything is drawn.
 * A headerless 128 KB file is Activision when that vector cannot start a game
 * and the Activision one (file bytes 0x1DFFC-D) can. Of the No-Intro 7800 set
 * exactly Double Dragon (USA, Europe) and Rampage match (2026-12-29). */
static inline bool AtariRom_7800Activision(unsigned Activision, unsigned SuperGame)
{
    return (SuperGame < 0x4000 || SuperGame == 0xFFFF) && Activision >= 0x4000 && Activision != 0xFFFF;
}

/* CRC-32 (zlib's) of Size bytes from the file's current position. */
static inline esp_err_t AtariRom_Crc32(FILE *pRom, uint32_t Size, uint32_t *pCrc)
{
    uint8_t Buffer[512];
    uint32_t Crc = 0xFFFFFFFFu;
    while (Size) {
        const size_t Want = Size < sizeof(Buffer) ? Size : sizeof(Buffer);
        if (fread(Buffer, 1, Want, pRom) != Want) return ESP_FAIL;
        for (size_t i = 0; i < Want; ++i) {
            Crc ^= Buffer[i];
            for (int b = 0; b < 8; ++b) Crc = (Crc >> 1) ^ (0xEDB88320u & (0u - (Crc & 1)));
        }
        Size -= (uint32_t)Want;
    }
    *pCrc = ~Crc;
    return ESP_OK;
}

/* Headerless 7800 games with a POKEY sound chip at $4000 on the cartridge,
 * by file CRC-32 (No-Intro). Without a header nothing else tells; the core
 * leaves POKEY off and these games lose their music and most sound effects. */
static inline bool AtariRom_7800Pokey(uint32_t Size, uint32_t Crc)
{
    static const struct { uint32_t Size, Crc; } kGames[] = {
        {0x08000, 0xA4C4808Bu}, /* Ballblazer (USA) */
        {0x08000, 0xAFF85565u}, /* Ballblazer (Europe) */
        {0x20000, 0xCD1A98C5u}, /* Commando (USA) */
        {0x20000, 0x7C211612u}, /* Commando (Europe) */
    };
    for (size_t i = 0; i < sizeof(kGames) / sizeof(kGames[0]); ++i)
        if (kGames[i].Size == Size && kGames[i].Crc == Crc) return true;
    return false;
}

/* ESP_ERR_INVALID_SIZE: empty, too big, or (5200) a size no cartridge has.
 * Whole false: only the file's start can be read (a cartridge game staged by
 * the GB core, whose info block is in memory already): just system and size. */
static inline esp_err_t AtariRom_Inspect(FILE *pRom, const char *pPath, bool Whole, AtariRomInfo_t *pInfo)
{
    memset(pInfo, 0, sizeof(*pInfo));
    pInfo->System = AtariRom_SystemForPath(pPath);
    if (!pInfo->System || !pRom) return ESP_ERR_NOT_SUPPORTED;
    if (fseek(pRom, 0, SEEK_END)) return ESP_FAIL;
    const long End = ftell(pRom);
    if (End <= 0) return ESP_ERR_INVALID_SIZE;
    pInfo->Size = (uint32_t)End;
    if (fseek(pRom, 0, SEEK_SET)) return ESP_FAIL;
    if (!Whole) return ESP_OK;
    uint8_t Buffer[512];
    if (pInfo->System == kAtariSystem7800) {
        if (pInfo->Size > kAtari7800MaxBytes) return ESP_ERR_INVALID_SIZE;
        const size_t Count = fread(Buffer, 1, kAtariA78HeaderBytes, pRom);
        if (AtariRom_A78Header(Buffer, Count)) {
            if (pInfo->Size <= kAtariA78HeaderBytes) return ESP_ERR_INVALID_SIZE;
            AtariRom_A78Parse(Buffer, pInfo);
        } else {
            if (pInfo->Size > kAtari7800MaxBytes - kAtariA78HeaderBytes) return ESP_ERR_INVALID_SIZE;
            if (NesRom_PalRegion(pPath)) pInfo->Flags |= kAtari7800FlagPal;
            if (pInfo->Size == kAtari7800ActivisionBytes) {
                uint8_t Activision[2], SuperGame[2];
                if (fseek(pRom, kAtari7800ActivisionReset, SEEK_SET) || fread(Activision, 1, 2, pRom) != 2 ||
                    fseek(pRom, kAtari7800ActivisionBytes - 4, SEEK_SET) || fread(SuperGame, 1, 2, pRom) != 2)
                    return ESP_FAIL;
                if (AtariRom_7800Activision(Activision[0] | Activision[1] << 8, SuperGame[0] | SuperGame[1] << 8))
                    pInfo->CartType = kAtari7800CartActivision;
            }
            if (pInfo->Size == 0x08000 || pInfo->Size == 0x20000) {
                uint32_t Crc;
                if (fseek(pRom, 0, SEEK_SET) || AtariRom_Crc32(pRom, pInfo->Size, &Crc) != ESP_OK) return ESP_FAIL;
                if (AtariRom_7800Pokey(pInfo->Size, Crc)) pInfo->CartType |= kAtari7800CartPokey4000;
            }
        }
        return ESP_OK;
    }
    pInfo->Type = AtariRom_A52TypeForSize(pInfo->Size);
    if (!pInfo->Type) return ESP_ERR_INVALID_SIZE;
    if (pInfo->Type == kAtari5200TypeBounty) {
        if (fread(Buffer, 1, 1, pRom) != 1) return ESP_FAIL;
        if (Buffer[0] == 0x2f) pInfo->Flags |= kAtari5200FlagBountyType1;
    } else if (pInfo->Size == 0x4000) {
        const int Tag = AtariRom_A52ChipTag(pPath);
        if (Tag) pInfo->Type = Tag == 1 ? kAtari5200Type16KOne : kAtari5200Type16KTwo;
        else {
            uint8_t *pWhole = malloc(0x4000);
            if (!pWhole) return ESP_ERR_NO_MEM;
            const bool Read = fread(pWhole, 1, 0x4000, pRom) == 0x4000;
            const bool Two = Read && AtariRom_A52Two16(pWhole);
            free(pWhole);
            if (!Read) return ESP_FAIL;
            pInfo->Type = Two ? kAtari5200Type16KTwo : kAtari5200Type16KOne;
        }
    }
    return fseek(pRom, 0, SEEK_SET) ? ESP_FAIL : ESP_OK;
}
