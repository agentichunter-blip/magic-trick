#pragma once
/* Neo Geo Pocket / Neo Geo Pocket Color games (.ngp, .ngc) for the NGP core (FPGA 50.7).
 *
 * PSRAM as the core expects it (ngpc_mem.sv, ngpc_board.sv):
 *   0x020000  the cartridge's flash chips, erased (0xFF) past the end of the file
 *   0x420000  the console's 64 KiB BIOS, from the user's own file
 *   0x430000  launch block: "NGP1", size (4), flags, patch count, 6 spare, then
 *             per patch: work RAM offset (2), value, 0. The core writes the patches
 *             once the BIOS has finished its cold start, then presses power.
 *
 * A game saves by erasing and programming its own cartridge flash. Its .SAV holds
 * only what differs from the ROM file, in the layout other emulators use (NeoPop's
 * flash file): 0x0053, record count (2), file length (4), then per record: console
 * address (4), length (2), 2 spare, the bytes. Little endian throughout. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_err.h"

enum {
    kNgpMaxBytes = 4 * 1024 * 1024,
    kNgpHeaderBytes = 0x30,
    kNgpBiosBytes = 64 * 1024,
    kNgpBiosAddress = 0x420000,
    kNgpLaunchAddress = 0x430000,
    kNgpFlagFirstChip8M = 0x01,
    kNgpBlockBytes = 64 * 1024,      /* the core's unit for "the game wrote here" */
    kNgpPieceBytes = 1024,
    kNgpSaveId = 0x0053,
    kNgpSaveHeaderBytes = 8,
    kNgpRecordHeaderBytes = 8,
    kNgpRecordMaxBytes = 32 * 1024,
    kNgpSaveMaxRecords = 4096,
};

typedef struct {
    uint32_t Size;        /* the file */
    uint32_t FlashBytes;  /* the cartridge's chips */
    uint8_t Flags;        /* launch block flags */
    char Title[13];
} NgpRomInfo_t;

static inline bool NgpRom_IsPath(const char *pPath)
{
    const char *pDot = pPath ? strrchr(pPath, '.') : NULL;
    const char *pSlash = pPath ? strrchr(pPath, '/') : NULL;
    return pDot && !(pSlash && pDot < pSlash) && (!strcasecmp(pDot, ".ngp") || !strcasecmp(pDot, ".ngc"));
}

/* ESP_ERR_INVALID_SIZE: empty or too big. ESP_ERR_INVALID_RESPONSE: no cartridge header. */
static inline esp_err_t NgpRom_Inspect(FILE *pRom, NgpRomInfo_t *pInfo)
{
    memset(pInfo, 0, sizeof(*pInfo));
    if (!pRom || fseek(pRom, 0, SEEK_END)) return ESP_FAIL;
    const long End = ftell(pRom);
    if (End < kNgpHeaderBytes || End > kNgpMaxBytes) return ESP_ERR_INVALID_SIZE;
    pInfo->Size = (uint32_t)End;
    uint8_t Header[kNgpHeaderBytes];
    if (fseek(pRom, 0, SEEK_SET) || fread(Header, 1, sizeof(Header), pRom) != sizeof(Header)) return ESP_FAIL;
    /* Bytes 0-27 are one of two licence lines the BIOS checks; the start address is in the cartridge. */
    const uint32_t Start = Header[0x1c] | (uint32_t)Header[0x1d] << 8 | (uint32_t)Header[0x1e] << 16;
    if ((memcmp(Header, "COPYRIGHT BY SNK CORPORATION", 28) && memcmp(Header, " LICENSED BY SNK CORPORATION", 28)) ||
        Start < 0x200000 || Start >= 0xa00000) return ESP_ERR_INVALID_RESPONSE;
    for (int i = 0; i < 12; ++i)
        pInfo->Title[i] = Header[0x24 + i] >= 0x20 && Header[0x24 + i] < 0x7f ? (char)Header[0x24 + i] : ' ';
    for (int i = 11; i >= 0 && pInfo->Title[i] == ' '; --i) pInfo->Title[i] = 0;
    /* Delta Warp is a 512 KiB file whose game writes to 8 Mbit chip blocks. */
    if (pInfo->Size == 0x80000 && Header[0x20] == 0x03 && Header[0x21] == 0x01 && Header[0x22] == 0x05 &&
        !memcmp(Header + 0x24, "DELTA WARP ", 12)) pInfo->Flags |= kNgpFlagFirstChip8M;
    /* The chips the core builds from the size (ngp_cart.sv): 4, 8 or 16 Mbit, or two of 16. */
    pInfo->FlashBytes = pInfo->Size <= 0x80000 && !(pInfo->Flags & kNgpFlagFirstChip8M) ? 0x80000 :
        pInfo->Size <= 0x100000 ? 0x100000 : pInfo->Size <= 0x200000 ? 0x200000 : 0x400000;
    return fseek(pRom, 0, SEEK_SET) ? ESP_FAIL : ESP_OK;
}

/* A BIOS image: its interrupt vectors, at 0xFFFF00 (file offset 0xFF00), point into the BIOS. */
static inline bool NgpRom_BiosVectorsOk(const uint8_t Vectors[32])
{
    for (int i = 0; i < 32; i += 4)
        if (Vectors[i + 2] != 0xff || (Vectors[i + 3] != 0x00 && Vectors[i + 3] != 0xff)) return false;
    return true;
}
/* CRC-32 of the black-and-white console's BIOS, which this core is not set up for. */
#define NGP_MONO_BIOS_CRC 0x6232df8du

/* The launch block. The patches are the settings the BIOS keeps in battery-backed
 * RAM (English, first palette, its "set up" marks and checksum), so that it goes
 * straight to the game instead of its first-start questions. */
static inline size_t NgpRom_LaunchBlock(const NgpRomInfo_t *pInfo, uint8_t Out[kNgpPieceBytes])
{
    static const uint16_t Patches[][2] = {
        {0x2c25, 0xdc}, {0x2c26, 0}, {0x2c27, 0}, {0x2c28, 0}, {0x2c29, 0}, {0x2c2a, 0}, {0x2c2b, 0},
        {0x2f87, 0x01} /* English */, {0x2f94, 0} /* palette */, {0x2e95, 0x50}, {0x2e96, 0x4e},
        {0x2f83, 0}, {0x2f86, 0}, {0x2c15, 0}, {0x2c14, 0xdc + 0x01 + 0} /* checksum, last */,
    };
    enum { kPatches = sizeof(Patches) / sizeof(Patches[0]) };
    memset(Out, 0, kNgpPieceBytes);
    memcpy(Out, "NGP1", 4);
    for (int i = 0; i < 4; ++i) Out[4 + i] = (uint8_t)(pInfo->Size >> (8 * i));
    Out[8] = pInfo->Flags;
    Out[9] = kPatches;
    for (size_t i = 0; i < kPatches; ++i) {
        Out[16 + i * 4] = (uint8_t)Patches[i][0];
        Out[17 + i * 4] = (uint8_t)(Patches[i][0] >> 8);
        Out[18 + i * 4] = (uint8_t)Patches[i][1];
    }
    return 16 + kPatches * 4;
}

/* ---- save files ---- */
static inline uint32_t NgpSave_Le32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
/* First chip at 0x200000, second at 0x800000 in the console's address space. */
static inline uint32_t NgpSave_AddressOf(uint32_t Offset)
{
    return Offset < 0x200000 ? 0x200000 + Offset : 0x800000 + (Offset - 0x200000);
}
static inline bool NgpSave_OffsetOf(uint32_t Address, uint32_t *pOffset)
{
    if (Address >= 0x200000 && Address < 0x400000) *pOffset = Address - 0x200000;
    else if (Address >= 0x800000 && Address < 0xa00000) *pOffset = Address - 0x800000 + 0x200000;
    else return false;
    return true;
}

typedef struct { uint32_t Offset, Length, FileAt; } NgpSaveRecord_t;
typedef struct {
    NgpSaveRecord_t *pRecords;
    unsigned Count;
    uint64_t Blocks;    /* 64 KiB blocks with saved bytes */
} NgpSave_t;

static inline void NgpSave_Free(NgpSave_t *pSave)
{
    free(pSave->pRecords);
    memset(pSave, 0, sizeof(*pSave));
}

/* Reads the record table. Every record must lie inside the cartridge and the file:
 * anything else is a damaged file or another game's (ESP_ERR_INVALID_RESPONSE). */
static inline esp_err_t NgpSave_Open(FILE *pFile, uint32_t FlashBytes, NgpSave_t *pSave)
{
    memset(pSave, 0, sizeof(*pSave));
    if (fseek(pFile, 0, SEEK_END)) return ESP_FAIL;
    const long End = ftell(pFile);
    uint8_t Header[kNgpSaveHeaderBytes];
    if (End < kNgpSaveHeaderBytes) return ESP_ERR_INVALID_RESPONSE;
    if (fseek(pFile, 0, SEEK_SET) || fread(Header, 1, sizeof(Header), pFile) != sizeof(Header)) return ESP_FAIL;
    const unsigned Count = Header[2] | Header[3] << 8;
    if ((Header[0] | Header[1] << 8) != kNgpSaveId || Count > kNgpSaveMaxRecords ||
        NgpSave_Le32(Header + 4) != (uint32_t)End) return ESP_ERR_INVALID_RESPONSE;
    if (!Count) return End == kNgpSaveHeaderBytes ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
    pSave->pRecords = malloc(Count * sizeof(*pSave->pRecords));
    if (!pSave->pRecords) return ESP_ERR_NO_MEM;
    uint32_t At = kNgpSaveHeaderBytes;
    esp_err_t Result = ESP_OK;
    for (unsigned i = 0; Result == ESP_OK && i < Count; ++i) {
        uint8_t Record[kNgpRecordHeaderBytes];
        NgpSaveRecord_t *const pRecord = &pSave->pRecords[i];
        if (fseek(pFile, (long)At, SEEK_SET) || fread(Record, 1, sizeof(Record), pFile) != sizeof(Record)) {
            Result = ferror(pFile) ? ESP_FAIL : ESP_ERR_INVALID_RESPONSE;
            break;
        }
        pRecord->Length = Record[4] | (uint32_t)Record[5] << 8;
        pRecord->FileAt = At + kNgpRecordHeaderBytes;
        At = pRecord->FileAt + pRecord->Length;
        if (!pRecord->Length || At > (uint32_t)End || !NgpSave_OffsetOf(NgpSave_Le32(Record), &pRecord->Offset) ||
            pRecord->Offset + pRecord->Length > FlashBytes) {
            Result = ESP_ERR_INVALID_RESPONSE;
            break;
        }
        for (uint32_t b = pRecord->Offset / kNgpBlockBytes; b <= (pRecord->Offset + pRecord->Length - 1) / kNgpBlockBytes; ++b)
            pSave->Blocks |= 1ull << b;
    }
    if (Result == ESP_OK && At != (uint32_t)End) Result = ESP_ERR_INVALID_RESPONSE;
    pSave->Count = Count;
    if (Result != ESP_OK) NgpSave_Free(pSave);
    return Result;
}

/* Puts the saved bytes into one 1 KiB piece of the cartridge. */
static inline esp_err_t NgpSave_Overlay(FILE *pFile, const NgpSave_t *pSave, uint32_t Offset, uint8_t Piece[kNgpPieceBytes])
{
    if (Offset / kNgpBlockBytes >= 64 || !(pSave->Blocks >> (Offset / kNgpBlockBytes) & 1)) return ESP_OK;
    for (unsigned i = 0; i < pSave->Count; ++i) {
        const NgpSaveRecord_t *const pRecord = &pSave->pRecords[i];
        const uint32_t From = pRecord->Offset > Offset ? pRecord->Offset : Offset;
        const uint32_t RecordEnd = pRecord->Offset + pRecord->Length, PieceEnd = Offset + kNgpPieceBytes;
        const uint32_t To = RecordEnd < PieceEnd ? RecordEnd : PieceEnd;
        if (From >= To) continue;
        if (fseek(pFile, (long)(pRecord->FileAt + (From - pRecord->Offset)), SEEK_SET) ||
            fread(Piece + (From - Offset), 1, To - From, pFile) != To - From) return ESP_FAIL;
    }
    return ESP_OK;
}

/* Writer: pieces in rising order; neighbours become one record. */
typedef struct {
    FILE *pFile;
    uint32_t Bytes;          /* written so far */
    uint32_t RecordAt;       /* file position of the open record's header */
    uint32_t RecordOffset, RecordLength;
    unsigned Count;
} NgpSaveWriter_t;

static inline bool NgpSave_CloseRecord(NgpSaveWriter_t *pWriter)
{
    if (!pWriter->RecordLength) return true;
    const uint32_t Address = NgpSave_AddressOf(pWriter->RecordOffset);
    const uint8_t Record[kNgpRecordHeaderBytes] = {
        (uint8_t)Address, (uint8_t)(Address >> 8), (uint8_t)(Address >> 16), (uint8_t)(Address >> 24),
        (uint8_t)pWriter->RecordLength, (uint8_t)(pWriter->RecordLength >> 8), 0, 0};
    pWriter->RecordLength = 0;
    return !fseek(pWriter->pFile, (long)pWriter->RecordAt, SEEK_SET) &&
        fwrite(Record, 1, sizeof(Record), pWriter->pFile) == sizeof(Record) &&
        !fseek(pWriter->pFile, (long)pWriter->Bytes, SEEK_SET);
}
static inline esp_err_t NgpSave_Begin(NgpSaveWriter_t *pWriter, FILE *pFile)
{
    static const uint8_t Zero[kNgpSaveHeaderBytes];
    memset(pWriter, 0, sizeof(*pWriter));
    pWriter->pFile = pFile;
    pWriter->Bytes = kNgpSaveHeaderBytes;
    return fwrite(Zero, 1, sizeof(Zero), pFile) == sizeof(Zero) ? ESP_OK : ESP_FAIL;
}
static inline esp_err_t NgpSave_Add(NgpSaveWriter_t *pWriter, uint32_t Offset, const uint8_t Piece[kNgpPieceBytes])
{
    static const uint8_t Zero[kNgpRecordHeaderBytes];
    const bool Joins = pWriter->RecordLength && pWriter->RecordOffset + pWriter->RecordLength == Offset &&
        pWriter->RecordLength < kNgpRecordMaxBytes && Offset != 0x200000;
    if (!Joins) {
        if (!NgpSave_CloseRecord(pWriter)) return ESP_FAIL;
        pWriter->RecordAt = pWriter->Bytes;
        pWriter->RecordOffset = Offset;
        if (fwrite(Zero, 1, sizeof(Zero), pWriter->pFile) != sizeof(Zero)) return ESP_FAIL;
        pWriter->Bytes += kNgpRecordHeaderBytes;
        ++pWriter->Count;
    }
    if (fwrite(Piece, 1, kNgpPieceBytes, pWriter->pFile) != kNgpPieceBytes) return ESP_FAIL;
    pWriter->Bytes += kNgpPieceBytes;
    pWriter->RecordLength += kNgpPieceBytes;
    return ESP_OK;
}
static inline esp_err_t NgpSave_End(NgpSaveWriter_t *pWriter)
{
    if (!NgpSave_CloseRecord(pWriter) || fseek(pWriter->pFile, 0, SEEK_SET)) return ESP_FAIL;
    const uint8_t Header[kNgpSaveHeaderBytes] = {
        kNgpSaveId, 0, (uint8_t)pWriter->Count, (uint8_t)(pWriter->Count >> 8),
        (uint8_t)pWriter->Bytes, (uint8_t)(pWriter->Bytes >> 8), (uint8_t)(pWriter->Bytes >> 16), (uint8_t)(pWriter->Bytes >> 24)};
    return fwrite(Header, 1, sizeof(Header), pWriter->pFile) == sizeof(Header) ? ESP_OK : ESP_FAIL;
}
