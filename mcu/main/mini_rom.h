#pragma once
/* Mini core games: Atari 2600 (.a26), Arduboy (.hex) and CHIP-8 / SUPER-CHIP
 * (.ch8) on one FPGA image (fpga/cores/mini/mini_board_core.sv). The MCU
 * writes a 4 KiB info block at the start of the PSRAM ROM window and the game
 * at window offset 0x1000: the file itself, except an Arduboy game, whose
 * Intel HEX text becomes the program flash image (MiniRom_HexNext). Info block
 * (little endian; the rest of the 4 KiB is zero):
 *   0-3   'M','N','C','1'
 *   4-7   size in bytes (Arduboy: of the flash image)
 *   8     system: 1 Atari 2600, 3 CHIP-8, 4 Arduboy (2 was the Supervision)
 *   9     2600: bits 3:0 bank scheme (A2601top.vhd force_bs; 0 = by size),
 *         bit 4 PAL, bit 5 Superchip RAM
 *   10    2600 switches: bit 0 left difficulty A, bit 1 right difficulty A,
 *         bit 2 black and white (0: colour, both difficulties B)
 *   11-12 CHIP-8 instructions per frame
 *   13    CHIP-8 quirks: bit 0 shift, 1 load/store, 2 jump, 3 logic, 4 clip,
 *         5 vblank wait (c8-rtl/c8_sys.v)
 *   14-21 CHIP-8 key (0-15) for Up, Down, Left, Right, A, B, Select, Start;
 *         bit 7 set = none
 *   22-29 four BGR555 colours: CHIP-8 background (0) and foreground (1);
 *         Arduboy pixel off (0) and on (1); the 2600 ignores them
 *
 * 2600 bank schemes the size alone can't tell are found from the code (own
 * heuristics, see MiniRom_A26Feed), and a file name tag such as "(E0)" or
 * "(F8SC)" overrides them. CHIP-8 options come from an optional text file
 * next to the game, "<game file>.cfg" (MiniRom_ApplyConfig); the installer
 * writes one for the CHIP-8 Archive's programs. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_err.h"
#include "nes_rom.h" /* NesRom_PalRegion: the same region tags */

enum {
    kMiniInfoSize = 30,
    kMiniInfoBytes = 0x1000,
    kMiniFileAddress = 0x1000,
    kMiniSystemA26 = 1,
    kMiniSystemC8 = 3,
    kMiniSystemAB = 4,
    /* The core refuses bigger files (mini_board_core.sv S_INFO). */
    kMiniA26MaxBytes = 0x10000,
    kMiniA26SuperchargerLoad = 8448,   /* a Supercharger tape load: 8 KiB + 256-byte header (refused) */
    kMiniC8MaxBytes = 0xE00,
    kMiniAbMaxBytes = 0x8000,       /* the ATmega32u4's flash */
    kMiniAbMaxHexBytes = 0x40000,   /* a .hex file bigger than this is not an Arduboy game */
    kMiniHexRecordMax = 64,         /* data bytes in one .hex line */
    kMiniA26FlagPal = 0x10,
    kMiniA26FlagSc = 0x20,
    kMiniKeyNone = 0x80,
    kMiniQuirkShift = 0x01,
    kMiniQuirkLoadStore = 0x02,
    kMiniQuirkJump = 0x04,
    kMiniQuirkLogic = 0x08,
    kMiniQuirkClip = 0x10,
    kMiniQuirkVblank = 0x20,
    /* CHIP-8 (COSMAC VIP) and SUPER-CHIP defaults. */
    kMiniC8Ipf = 15,
    kMiniC8Quirks = kMiniQuirkLogic | kMiniQuirkClip | kMiniQuirkVblank,
    kMiniSchipIpf = 30,
    kMiniSchipQuirks = kMiniQuirkShift | kMiniQuirkLoadStore | kMiniQuirkJump | kMiniQuirkClip,
};

/* 2600 bank schemes (A2601top.vhd constants; force_bs). */
typedef enum {
    kMiniBank00 = 0, kMiniBankF8 = 1, kMiniBankF6 = 2, kMiniBankFE = 3, kMiniBankE0 = 4,
    kMiniBank3F = 5, kMiniBankF4 = 6, kMiniBankP2 = 7, kMiniBankFA = 8, kMiniBankCV = 9,
    kMiniBank2K = 10, kMiniBankUA = 11, kMiniBankE7 = 12, kMiniBankF0 = 13, kMiniBank32 = 14,
} MiniBank_t;

typedef struct {
    uint8_t System;      /* kMiniSystem*, 0 = not a mini core file */
    uint32_t Size;
    uint8_t Flags;       /* info byte 9 */
    uint8_t Switches;    /* info byte 10 */
    uint16_t Ipf;
    uint8_t Quirks;
    uint8_t Keys[8];
    uint16_t Colors[4];
} MiniRomInfo_t;

static inline uint8_t MiniRom_SystemForPath(const char *pPath)
{
    const char *pDot = pPath ? strrchr(pPath, '.') : NULL;
    const char *pSlash = pPath ? strrchr(pPath, '/') : NULL;
    if (!pDot || (pSlash && pDot < pSlash)) return 0;
    return !strcasecmp(pDot, ".a26") ? kMiniSystemA26 : !strcasecmp(pDot, ".hex") ? kMiniSystemAB :
        !strcasecmp(pDot, ".ch8") ? kMiniSystemC8 : 0;
}

/* Plain-text system names (game titles in state files and the menu). */
static inline const char *MiniRom_SystemName(uint8_t System)
{
    return System == kMiniSystemA26 ? "ATARI 2600" : System == kMiniSystemAB ? "ARDUBOY" :
        System == kMiniSystemC8 ? "CHIP-8" : "MINI";
}

static inline uint16_t MiniRom_Bgr555(uint32_t Rgb)
{
    return (uint16_t)(((Rgb >> 19) & 0x1f) | ((Rgb >> 6) & 0x3e0) | ((Rgb << 7) & 0x7c00));
}

static inline void MiniRom_SchipDefaults(MiniRomInfo_t *pInfo)
{
    pInfo->Ipf = kMiniSchipIpf;
    pInfo->Quirks = kMiniSchipQuirks;
}

static inline void MiniRom_Defaults(uint8_t System, uint32_t Size, MiniRomInfo_t *pInfo)
{
    memset(pInfo, 0, sizeof(*pInfo));
    pInfo->System = System;
    pInfo->Size = Size;
    pInfo->Ipf = kMiniC8Ipf;
    pInfo->Quirks = kMiniC8Quirks;
    /* Octo's layout (W A S D = 5 7 8 9, E = 6, Q = 4). */
    static const uint8_t Keys[8] = {0x5, 0x8, 0x7, 0x9, 0x6, 0x4, kMiniKeyNone, kMiniKeyNone};
    memcpy(pInfo->Keys, Keys, sizeof(Keys));
    if (System == kMiniSystemC8 || System == kMiniSystemAB) {
        pInfo->Colors[0] = MiniRom_Bgr555(0x000000); pInfo->Colors[1] = MiniRom_Bgr555(0xffffff);
    }
}

static inline void MiniRom_InfoBlock(const MiniRomInfo_t *pInfo, uint8_t Out[kMiniInfoSize])
{
    memset(Out, 0, kMiniInfoSize);
    memcpy(Out, "MNC1", 4);
    Out[4] = (uint8_t)pInfo->Size; Out[5] = (uint8_t)(pInfo->Size >> 8);
    Out[6] = (uint8_t)(pInfo->Size >> 16); Out[7] = (uint8_t)(pInfo->Size >> 24);
    Out[8] = pInfo->System;
    Out[9] = pInfo->Flags;
    Out[10] = pInfo->Switches;
    Out[11] = (uint8_t)pInfo->Ipf; Out[12] = (uint8_t)(pInfo->Ipf >> 8);
    Out[13] = pInfo->Quirks;
    memcpy(Out + 14, pInfo->Keys, 8);
    for (unsigned i = 0; i < 4; ++i) { Out[22 + 2 * i] = (uint8_t)pInfo->Colors[i]; Out[23 + 2 * i] = (uint8_t)(pInfo->Colors[i] >> 8); }
}

/* ------------------------------------------------------------ 2600 banks */

/* Statistics over the whole file, fed in pieces of any size. Cartridge
 * hotspots are addresses with A12 set, so an operand counts by its low 13
 * bits (any mirror). Only the usual hotspot instructions count (LDA, STA,
 * BIT, NOP absolute; for slice bases also the indexed loads and stores),
 * which keeps graphics data from looking like code. */
typedef struct {
    uint32_t Offset;
    uint8_t Last[2];
    uint16_t Sta3F;      /* STA $3F (Tigervision 3F: writes there select the bank) */
    uint16_t E0;         /* $1FE0-$1FF7 (Parker Brothers E0 slices) */
    uint16_t E7;         /* $1FE0-$1FEB (M Network E7 banks and RAM) */
    uint16_t F8;         /* $1FF8-$1FF9 */
    uint16_t F6;         /* $1FF6-$1FF9 */
    uint16_t F0;         /* $1FF0 (Dynacom F0: next bank) */
    uint16_t Ua;         /* $0220 / $0240 (UA Limited) */
    uint8_t Window[5];   /* the last five bytes */
    uint16_t SigE0, SigE7, SigFE, SigCV; /* byte sequences of known E0/E7/FE/CV carts (Stella's CartDetector) */
    uint8_t BankFirst[16];
    uint16_t BankSame;   /* bank n's first 256 bytes all equal (Superchip RAM area) */
} MiniA26Scan_t;

static inline void MiniRom_A26Begin(MiniA26Scan_t *pScan)
{
    memset(pScan, 0, sizeof(*pScan));
}

static inline void MiniRom_A26Instruction(MiniA26Scan_t *pScan, uint8_t Op, uint8_t Lo, uint8_t Hi)
{
    const uint16_t Hot = (uint16_t)((Lo | Hi << 8) & 0x1fff);
    const bool Access = Op == 0xad || Op == 0x8d || Op == 0x2c || Op == 0x0c;
    const bool Indexed = Op == 0xbd || Op == 0x9d || Op == 0xb9 || Op == 0x99;
    if (Access) {
        if (Hot >= 0x1fe0 && Hot <= 0x1ff7) ++pScan->E0;
        if (Hot >= 0x1fe0 && Hot <= 0x1feb) ++pScan->E7;
        if (Hot == 0x1ff8 || Hot == 0x1ff9) ++pScan->F8;
        if (Hot >= 0x1ff6 && Hot <= 0x1ff9) ++pScan->F6;
        if (Hot == 0x1ff0) ++pScan->F0;
        if (Hot == 0x0220 || Hot == 0x0240) ++pScan->Ua;
    } else if (Indexed && (Hot == 0x1fe0 || Hot == 0x1fe8 || Hot == 0x1ff0)) {
        ++pScan->E0;
        if (Hot != 0x1ff0) ++pScan->E7;
    }
}

/* Stella's (CartDetector.cxx) signatures: the hotspot instructions these
 * schemes' games are known to use, matched as raw bytes anywhere. */
static inline void MiniRom_A26Signatures(MiniA26Scan_t *pScan, const uint8_t w[5], uint32_t Seen)
{
    static const uint8_t E0[][3] = {{0x8d, 0xe0, 0x1f}, {0x8d, 0xe0, 0x5f}, {0x8d, 0xe9, 0xff}, {0x0c, 0xe0, 0x1f},
                                    {0xad, 0xe0, 0x1f}, {0xad, 0xe9, 0xff}, {0xad, 0xed, 0xff}, {0xad, 0xf3, 0xbf}};
    static const uint8_t E7[][3] = {{0xad, 0xe2, 0xff}, {0xad, 0xe5, 0xff}, {0xad, 0xe5, 0x1f}, {0xad, 0xe7, 0x1f},
                                    {0x0c, 0xe7, 0x1f}, {0x8d, 0xe7, 0xff}, {0x8d, 0xe7, 0x1f}};
    static const uint8_t FE[][5] = {{0x20, 0x00, 0xd0, 0xc6, 0xc5}, {0x20, 0xc3, 0xf8, 0xa5, 0x82},
                                    {0xd0, 0xfb, 0x20, 0x73, 0xfe}, {0x20, 0x00, 0xf0, 0x84, 0xd6}};
    /* CommaVid: STA $F3FF,X (MagiCard), STA $F400,Y (Video Life): writes to its 1 KiB RAM */
    static const uint8_t CV[][3] = {{0x9d, 0xff, 0xf3}, {0x99, 0x00, 0xf4}};
    if (Seen >= 3) {
        for (unsigned i = 0; i < sizeof(CV) / 3; ++i) if (!memcmp(w + 2, CV[i], 3)) ++pScan->SigCV;
        for (unsigned i = 0; i < sizeof(E0) / 3; ++i) if (!memcmp(w + 2, E0[i], 3)) ++pScan->SigE0;
        for (unsigned i = 0; i < sizeof(E7) / 3; ++i) if (!memcmp(w + 2, E7[i], 3)) ++pScan->SigE7;
    }
    if (Seen >= 5)
        for (unsigned i = 0; i < sizeof(FE) / 5; ++i) if (!memcmp(w, FE[i], 5)) ++pScan->SigFE;
}

static inline void MiniRom_A26Feed(MiniA26Scan_t *pScan, const uint8_t *pData, size_t Count)
{
    for (size_t i = 0; i < Count; ++i) {
        const uint8_t Byte = pData[i];
        const uint32_t At = pScan->Offset++;
        const unsigned Bank = (At >> 12) & 15, Within = At & 0xfff;
        if (Within == 0) { pScan->BankFirst[Bank] = Byte; pScan->BankSame |= (uint16_t)(1u << Bank); }
        else if (Within < 256 && Byte != pScan->BankFirst[Bank]) pScan->BankSame &= (uint16_t)~(1u << Bank);
        if (At >= 1 && pScan->Last[1] == 0x85 && Byte == 0x3f) ++pScan->Sta3F;
        if (At >= 2) MiniRom_A26Instruction(pScan, pScan->Last[0], pScan->Last[1], Byte);
        memmove(pScan->Window, pScan->Window + 1, 4);
        pScan->Window[4] = Byte;
        MiniRom_A26Signatures(pScan, pScan->Window, At + 1);
        pScan->Last[0] = pScan->Last[1];
        pScan->Last[1] = Byte;
    }
}

/* A scheme named in the file name, "(F8)", "[E0]", "(F6SC)", "(SC)"...
 * Returns true when one was found; *pSc is set by an "SC" tag. */
static inline bool MiniRom_A26Tag(const char *pPath, int *pScheme, bool *pSc)
{
    static const struct { const char *Name; uint8_t Scheme; } Tags[] = {
        {"2K", kMiniBank2K}, {"4K", kMiniBank00}, {"CV", kMiniBankCV}, {"F8", kMiniBankF8}, {"F6", kMiniBankF6},
        {"F4", kMiniBankF4}, {"FE", kMiniBankFE}, {"E0", kMiniBankE0}, {"3F", kMiniBank3F}, {"FA", kMiniBankFA},
        {"UA", kMiniBankUA}, {"E7", kMiniBankE7}, {"F0", kMiniBankF0}, {"DPC", kMiniBankP2}, {"P2", kMiniBankP2},
        {"32", kMiniBank32},
    };
    *pScheme = -1;
    *pSc = false;
    if (!pPath) return false;
    const char *pName = strrchr(pPath, '/');
    pName = pName ? pName + 1 : pPath;
    bool Found = false;
    for (const char *p = pName; *p; ++p) {
        if (*p != '(' && *p != '[') continue;
        const char Close = *p == '(' ? ')' : ']';
        const char *pEnd = strchr(p + 1, Close);
        if (!pEnd) break;
        size_t n = (size_t)(pEnd - p - 1);
        const char *t = p + 1;
        bool Sc = false;
        if (n >= 2 && !strncasecmp(t + n - 2, "SC", 2)) { Sc = true; n -= 2; }
        bool Known = n == 0 && Sc;
        for (size_t i = 0; !Known && i < sizeof(Tags) / sizeof(Tags[0]); ++i)
            if (strlen(Tags[i].Name) == n && !strncasecmp(t, Tags[i].Name, n)) { *pScheme = Tags[i].Scheme; Known = true; }
        if (Known) { Found = true; if (Sc) *pSc = true; }
        p = pEnd;
    }
    return Found;
}

/* The bank scheme (info byte 9 bits 3:0) and the Superchip bit for a 2600
 * file of Size bytes, from its name tags and the scan of its contents:
 * - 10,240 or 10,495 bytes: Pitfall II's DPC (8 KiB + 2 KiB graphics, plus
 *   the 255-byte sound table in the longer dump).
 * Stella's byte signatures (MiniRom_A26Signatures) win first: CV for 2 and
 * 4 KiB, an E0 one for 8 KiB (then 3F), FE and E7 for 8 KiB, E7 for 16 KiB.
 * FE is found only by its signatures: a guess from JSR targets picked F8
 * games (Blueprint, Solar Fox, Tapper...) in a sweep of 841 dumps.
 * - 8 KiB: 3F if it writes $3F (unused by the TIA) twice or more; E0 if it
 *   touches the slice hotspots at least three times and more often than the
 *   F8 ones; UA likewise for $0220/$0240; else F8.
 * - 16 KiB: E7 when its hotspots ($1FE0-$1FEB) are used at least three times
 *   and more than the F6 ones; else F6. 32 KiB F4, 12 KiB FA, 2 KiB 2K.
 * - 64 KiB: F0 when $1FF0 is touched twice or more; else the core's choice.
 * - Superchip RAM (F8/F6/F4): every 4 KiB bank starts with 256 equal bytes
 *   (the dump of the RAM area, $1000-$10FF). */
static inline uint8_t MiniRom_A26Flags(const MiniA26Scan_t *pScan, uint32_t Size, const char *pPath)
{
    int Scheme = -1;
    bool Sc = false;
    (void)MiniRom_A26Tag(pPath, &Scheme, &Sc);
    const bool Tagged = Scheme >= 0;
    if (!Tagged) {
        if (Size == 10240 || Size == 10495) Scheme = kMiniBankP2;
        else if ((Size == 2048 || Size == 4096) && pScan->SigCV) Scheme = kMiniBankCV;
        else if (Size == 8192) {
            if (pScan->SigE0) Scheme = kMiniBankE0;
            else if (pScan->Sta3F >= 2) Scheme = kMiniBank3F;
            else if (pScan->SigFE) Scheme = kMiniBankFE;
            /* 8 KiB M Network (Bump 'n' Jump): its hotspots are inside E0's range */
            else if (pScan->SigE7) Scheme = kMiniBankE7;
            else if (pScan->E0 >= 3 && pScan->E0 > pScan->F8) Scheme = kMiniBankE0;
            else if (pScan->Ua >= 2 && pScan->Ua > pScan->F8) Scheme = kMiniBankUA;
            else Scheme = kMiniBankF8;
        }
        else if (Size == 16384)
            Scheme = pScan->SigE7 || (pScan->E7 >= 3 && pScan->E7 > pScan->F6) ? kMiniBankE7 : kMiniBankF6;
        else if (Size == 32768) Scheme = kMiniBankF4;
        else if (Size == 12288) Scheme = kMiniBankFA;
        else if (Size == 2048) Scheme = kMiniBank2K;
        else if (Size == 65536 && pScan->F0 >= 2) Scheme = kMiniBankF0;
        else Scheme = kMiniBank00; /* the core chooses by size */
        if ((Scheme == kMiniBankF8 && Size == 8192) || (Scheme == kMiniBankF6 && Size == 16384) ||
            (Scheme == kMiniBankF4 && Size == 32768)) {
            const uint16_t All = (uint16_t)((1u << (Size >> 12)) - 1);
            if ((pScan->BankSame & All) == All) Sc = true;
        }
    }
    return (uint8_t)((Scheme & 0x0f) | (Sc ? kMiniA26FlagSc : 0) | (NesRom_PalRegion(pPath) ? kMiniA26FlagPal : 0));
}

/* ------------------------------------------------------------ Arduboy .hex */

/* Intel HEX, read one record at a time: data records (00) give flash bytes,
 * extended segment (02) and linear (04) addresses move the base, the end
 * record (01) stops; start addresses (03, 05) are ignored. Every line's
 * checksum must be right. The reader also takes the CRC-32 of the whole
 * file (pCrc, as StateFile_Crc32 would: the game's identity for its state
 * files and the cartridge's check). */
typedef struct {
    FILE *pFile;
    uint32_t Base;
    bool Done;
    bool Bad;
    uint32_t (*Crc)(uint32_t, const uint8_t *, size_t);
    uint32_t CrcValue;
    uint32_t Bytes;          /* file bytes read */
} MiniHex_t;

static inline void MiniRom_HexBegin(MiniHex_t *pHex, FILE *pFile, uint32_t (*Crc)(uint32_t, const uint8_t *, size_t))
{
    memset(pHex, 0, sizeof(*pHex));
    pHex->pFile = pFile;
    pHex->Crc = Crc;
}

static inline int MiniRom_HexByte(const char *p)
{
    const int Hi = p[0] >= '0' && p[0] <= '9' ? p[0] - '0' : p[0] >= 'a' && p[0] <= 'f' ? p[0] - 'a' + 10 :
                   p[0] >= 'A' && p[0] <= 'F' ? p[0] - 'A' + 10 : -1;
    const int Lo = p[1] >= '0' && p[1] <= '9' ? p[1] - '0' : p[1] >= 'a' && p[1] <= 'f' ? p[1] - 'a' + 10 :
                   p[1] >= 'A' && p[1] <= 'F' ? p[1] - 'A' + 10 : -1;
    return Hi < 0 || Lo < 0 ? -1 : Hi << 4 | Lo;
}

/* The next data record: up to kMiniHexRecordMax bytes (avr-objcopy writes
 * 16, other tools 32) for flash address *pAddress.
 * Returns the count, 0 at the end of the file (after the end record), or
 * -1 for a damaged file. */
static inline int MiniRom_HexNext(MiniHex_t *pHex, uint32_t *pAddress, uint8_t Data[kMiniHexRecordMax])
{
    char Line[2 * (kMiniHexRecordMax + 5) + 8];
    while (!pHex->Done && !pHex->Bad) {
        if (!fgets(Line, sizeof(Line), pHex->pFile)) { pHex->Bad = true; break; }   /* no end record */
        size_t n = strlen(Line);
        pHex->Bytes += (uint32_t)n;
        if (pHex->Crc) pHex->CrcValue = pHex->Crc(pHex->CrcValue, (const uint8_t *)Line, n);
        if (n == sizeof(Line) - 1 && Line[n - 1] != '\n') { pHex->Bad = true; break; }
        while (n && (Line[n - 1] == '\n' || Line[n - 1] == '\r' || Line[n - 1] == ' ' || Line[n - 1] == '\t')) --n;
        if (!n) continue;
        if (Line[0] != ':' || n < 11 || (n - 1) % 2) { pHex->Bad = true; break; }
        uint8_t Record[kMiniHexRecordMax + 5];
        const size_t Count = (n - 1) / 2;
        if (Count > sizeof(Record)) { pHex->Bad = true; break; }
        uint8_t Sum = 0;
        for (size_t i = 0; i < Count; ++i) {
            const int b = MiniRom_HexByte(Line + 1 + 2 * i);
            if (b < 0) { pHex->Bad = true; break; }
            Record[i] = (uint8_t)b;
            Sum = (uint8_t)(Sum + b);
        }
        if (pHex->Bad) break;
        const unsigned Length = Record[0], Type = Record[3];
        if (Sum != 0 || Count != Length + 5u) { pHex->Bad = true; break; }
        const uint32_t Offset = (uint32_t)Record[1] << 8 | Record[2];
        if (Type == 0x00) {
            if (!Length) continue;
            *pAddress = pHex->Base + Offset;
            memcpy(Data, Record + 4, Length);
            return (int)Length;
        } else if (Type == 0x01) {
            pHex->Done = true;
        } else if (Type == 0x02 && Length == 2) {
            pHex->Base = ((uint32_t)Record[4] << 8 | Record[5]) << 4;
        } else if (Type == 0x04 && Length == 2) {
            pHex->Base = ((uint32_t)Record[4] << 8 | Record[5]) << 16;
        } else if (Type != 0x03 && Type != 0x05) {
            pHex->Bad = true;
        }
    }
    if (pHex->Bad) return -1;
    /* The rest of the file (blank lines after the end record) still counts in the CRC. */
    char Rest[64];
    size_t Got;
    while ((Got = fread(Rest, 1, sizeof(Rest), pHex->pFile)) > 0) {
        pHex->Bytes += (uint32_t)Got;
        if (pHex->Crc) pHex->CrcValue = pHex->Crc(pHex->CrcValue, (const uint8_t *)Rest, Got);
    }
    return 0;
}

/* The flash image size of an Arduboy .hex file (its highest address + 1),
 * from the start of the file: ESP_ERR_INVALID_SIZE if it is empty or more
 * than the 32 KiB flash, ESP_ERR_INVALID_RESPONSE if it is not valid HEX. */
static inline esp_err_t MiniRom_HexSize(FILE *pFile, uint32_t *pSize)
{
    MiniHex_t Hex;
    MiniRom_HexBegin(&Hex, pFile, NULL);
    uint8_t Data[kMiniHexRecordMax];
    uint32_t Address, End = 0;
    int Count;
    while ((Count = MiniRom_HexNext(&Hex, &Address, Data)) > 0) {
        if (Address + (uint32_t)Count > kMiniAbMaxBytes) return ESP_ERR_INVALID_SIZE;
        if (Address + (uint32_t)Count > End) End = Address + (uint32_t)Count;
    }
    if (Count < 0) return ESP_ERR_INVALID_RESPONSE;
    *pSize = End;
    return End ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

/* ------------------------------------------------------------ options file */

static inline int MiniRom_Hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static inline bool MiniRom_Rgb(const char *p, size_t n, uint32_t *pRgb)
{
    if (n && *p == '#') { ++p; --n; }
    if (n != 6) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 6; ++i) { const int h = MiniRom_Hex(p[i]); if (h < 0) return false; v = v << 4 | (uint32_t)h; }
    *pRgb = v;
    return true;
}

/* One "name=value" line of the options file:
 *   platform=chip8|schip     defaults for that machine (ipf and quirks)
 *   ipf=15                   CHIP-8 instructions per frame (1-65535)
 *   quirks=logic,clip,vblank CHIP-8 quirks (shift loadstore jump logic clip
 *                            vblank; "none" for none)
 *   keys=5879 64--           CHIP-8 keys for Up Down Left Right A B Select
 *                            Start: hex digits, '-' for none (spaces ignored)
 *   colors=#000000,#FFFFFF   CHIP-8 background, foreground; Arduboy pixel
 *                            off, on
 *   pal=1  bw=1  left=A  right=A   2600 TV type and console switches
 *   scheme=F8SC              2600 bank scheme (as the name tags)
 * Unknown names and bad values are ignored. */
static inline void MiniRom_ApplyLine(MiniRomInfo_t *pInfo, const char *pLine, size_t Length)
{
    while (Length && (*pLine == ' ' || *pLine == '\t')) { ++pLine; --Length; }
    while (Length && (pLine[Length - 1] == ' ' || pLine[Length - 1] == '\t' || pLine[Length - 1] == '\r')) --Length;
    const char *pEq = memchr(pLine, '=', Length);
    if (!Length || *pLine == '#' || !pEq) return;
    size_t KeyLength = (size_t)(pEq - pLine);
    while (KeyLength && pLine[KeyLength - 1] == ' ') --KeyLength;
    const char *v = pEq + 1;
    size_t n = Length - (size_t)(v - pLine);
    while (n && *v == ' ') { ++v; --n; }
    char Key[12], Value[64];
    if (KeyLength == 0 || KeyLength >= sizeof(Key) || n >= sizeof(Value)) return;
    memcpy(Key, pLine, KeyLength); Key[KeyLength] = 0;
    memcpy(Value, v, n); Value[n] = 0;
    if (!strcasecmp(Key, "platform")) {
        if (!strcasecmp(Value, "schip") || !strcasecmp(Value, "superchip")) MiniRom_SchipDefaults(pInfo);
        else if (!strcasecmp(Value, "chip8")) { pInfo->Ipf = kMiniC8Ipf; pInfo->Quirks = kMiniC8Quirks; }
    } else if (!strcasecmp(Key, "ipf")) {
        char *pEnd = NULL;
        const unsigned long Ipf = strtoul(Value, &pEnd, 10);
        if (pEnd != Value && !*pEnd && Ipf >= 1) pInfo->Ipf = (uint16_t)(Ipf > 65535 ? 65535 : Ipf);
    } else if (!strcasecmp(Key, "quirks")) {
        static const char *const Names[] = {"shift", "loadstore", "jump", "logic", "clip", "vblank"};
        uint8_t Quirks = 0;
        bool Ok = true;
        for (char *Save = NULL, *t = strtok_r(Value, ", ", &Save); t && Ok; t = strtok_r(NULL, ", ", &Save)) {
            bool Known = !strcasecmp(t, "none");
            for (unsigned i = 0; !Known && i < 6; ++i)
                if (!strcasecmp(t, Names[i])) { Quirks |= (uint8_t)(1u << i); Known = true; }
            Ok = Known;
        }
        if (Ok) pInfo->Quirks = Quirks;
    } else if (!strcasecmp(Key, "keys")) {
        uint8_t Keys[8];
        unsigned Count = 0;
        bool Ok = true;
        for (const char *p = Value; *p && Ok; ++p) {
            if (*p == ' ') continue;
            const int h = MiniRom_Hex(*p);
            if (Count >= 8 || (h < 0 && *p != '-')) Ok = false;
            else Keys[Count++] = h < 0 ? kMiniKeyNone : (uint8_t)h;
        }
        if (Ok && Count == 8) memcpy(pInfo->Keys, Keys, 8);
    } else if (!strcasecmp(Key, "colors") || !strcasecmp(Key, "colours")) {
        uint16_t Colors[4];
        unsigned Count = 0;
        bool Ok = true;
        for (char *Save = NULL, *t = strtok_r(Value, ", ", &Save); t && Ok; t = strtok_r(NULL, ", ", &Save)) {
            uint32_t Rgb;
            Ok = Count < 4 && MiniRom_Rgb(t, strlen(t), &Rgb);
            if (Ok) Colors[Count++] = MiniRom_Bgr555(Rgb);
        }
        if (Ok) memcpy(pInfo->Colors, Colors, Count * sizeof(Colors[0]));
    } else if (pInfo->System == kMiniSystemA26) {
        const bool On = !strcmp(Value, "1") || !strcasecmp(Value, "A") || !strcasecmp(Value, "yes");
        const bool Off = !strcmp(Value, "0") || !strcasecmp(Value, "B") || !strcasecmp(Value, "no");
        uint8_t Bit = 0, *pByte = &pInfo->Switches;
        if (!strcasecmp(Key, "left")) Bit = 0x01;
        else if (!strcasecmp(Key, "right")) Bit = 0x02;
        else if (!strcasecmp(Key, "bw")) Bit = 0x04;
        else if (!strcasecmp(Key, "pal")) { Bit = kMiniA26FlagPal; pByte = &pInfo->Flags; }
        else if (!strcasecmp(Key, "scheme")) {
            char Tag[sizeof(Value) + 2];
            snprintf(Tag, sizeof(Tag), "(%s)", Value);
            int Scheme;
            bool Sc;
            if (MiniRom_A26Tag(Tag, &Scheme, &Sc))
                pInfo->Flags = (uint8_t)((pInfo->Flags & (Scheme >= 0 ? kMiniA26FlagPal : kMiniA26FlagPal | 0x0f)) |
                                         (Scheme >= 0 ? Scheme & 0x0f : 0) | (Sc ? kMiniA26FlagSc : 0));
        }
        if (Bit && On) *pByte |= Bit;
        if (Bit && Off) *pByte &= (uint8_t)~Bit;
    }
}

static inline void MiniRom_ApplyConfig(MiniRomInfo_t *pInfo, const char *pText, size_t Length)
{
    while (Length) {
        const char *pEnd = memchr(pText, '\n', Length);
        const size_t Line = pEnd ? (size_t)(pEnd - pText) : Length;
        MiniRom_ApplyLine(pInfo, pText, Line);
        pText += Line; Length -= Line;
        if (Length) { ++pText; --Length; }
    }
}

/* SUPER-CHIP named in the file name: "(SCHIP)", "(SUPER-CHIP)", "(SUPERCHIP)". */
static inline bool MiniRom_SchipTag(const char *pPath)
{
    const char *pName = pPath ? strrchr(pPath, '/') : NULL;
    pName = pName ? pName + 1 : pPath;
    if (!pName) return false;
    static const char *const Tags[] = {"(SCHIP)", "(SUPER-CHIP)", "(SUPERCHIP)", "[SCHIP]"};
    for (unsigned i = 0; i < sizeof(Tags) / sizeof(Tags[0]); ++i)
        for (const char *p = pName; *p; ++p)
            if (!strncasecmp(p, Tags[i], strlen(Tags[i]))) return true;
    return false;
}

/* Inspects a mini core game. An Arduboy .hex file is read through for its
 * flash image size (ESP_ERR_INVALID_RESPONSE if it is not valid HEX). Scan: read the 2600 file for its bank scheme
 * (false when only the size is known, e.g. a cartridge game replayed from
 * PSRAM, whose info block is already staged). Then the options file
 * "<path>.cfg" if there is one (pConfigPath NULL: none). */
static inline esp_err_t MiniRom_Inspect(FILE *pRom, const char *pPath, const char *pConfigPath, bool Scan,
                                        MiniRomInfo_t *pInfo)
{
    const uint8_t System = MiniRom_SystemForPath(pPath);
    if (!System) return ESP_ERR_NOT_SUPPORTED;
    if (!pRom || fseek(pRom, 0, SEEK_END)) return ESP_FAIL;
    const long Size = ftell(pRom);
    if (Size <= 0 || fseek(pRom, 0, SEEK_SET)) return ESP_ERR_INVALID_SIZE;
    const uint32_t Limit = System == kMiniSystemA26 ? kMiniA26MaxBytes : System == kMiniSystemAB ? kMiniAbMaxHexBytes : kMiniC8MaxBytes;
    MiniRom_Defaults(System, (uint32_t)Size, pInfo);
    if ((uint32_t)Size > Limit) return ESP_ERR_INVALID_SIZE;
    /* Starpath Supercharger tape images (8,448 bytes a load) need its RAM and BIOS. */
    if (System == kMiniSystemA26 && Size % kMiniA26SuperchargerLoad == 0) return ESP_ERR_INVALID_RESPONSE;
    if (System == kMiniSystemAB) {
        /* The size the core gets is the flash image's, not the text's. */
        uint32_t Image = 0;
        const esp_err_t Result = MiniRom_HexSize(pRom, &Image);
        if (Result != ESP_OK) return Result;
        pInfo->Size = Image;
        if (fseek(pRom, 0, SEEK_SET)) return ESP_FAIL;
    }
    if (System == kMiniSystemA26 && Scan) {
        MiniA26Scan_t A26;
        MiniRom_A26Begin(&A26);
        uint8_t Chunk[256];
        for (long Done = 0; Done < Size;) {
            const size_t Want = (size_t)(Size - Done) < sizeof(Chunk) ? (size_t)(Size - Done) : sizeof(Chunk);
            if (fread(Chunk, 1, Want, pRom) != Want) return ESP_FAIL;
            MiniRom_A26Feed(&A26, Chunk, Want);
            Done += (long)Want;
        }
        pInfo->Flags = MiniRom_A26Flags(&A26, (uint32_t)Size, pPath);
        if (fseek(pRom, 0, SEEK_SET)) return ESP_FAIL;
    }
    if (System == kMiniSystemC8 && MiniRom_SchipTag(pPath)) MiniRom_SchipDefaults(pInfo);
    FILE *pConfig = pConfigPath ? fopen(pConfigPath, "rb") : NULL;
    if (pConfig) {
        char Text[512];
        const size_t Length = fread(Text, 1, sizeof(Text) - 1, pConfig);
        fclose(pConfig);
        Text[Length] = 0;
        MiniRom_ApplyConfig(pInfo, Text, Length);
    }
    return ESP_OK;
}

/* ------------------------------------------------ Arduboy in-game saves */

/* An Arduboy game keeps its own saves (high scores, progress, the Arduboy2
 * library's sound setting) in the ATmega32u4's 1 KiB EEPROM, which is a block
 * RAM in the FPGA. The firmware gets at it through a state image
 * (board-rtl/mini_ss_adapter.sv): word 0 the header, then the scan chain
 * (1429 bits = 23 words for the Arduboy, generated/mini_ss_table.vh), then
 * RAM 0, the EEPROM, one byte per entry (2048 entries, the first 1024 used).
 * tests/host/mini_rom_test.c checks the offset against the generated table. */
enum {
    kMiniAbStateSystem = 2,          /* the state header's system byte */
    kMiniAbStateVersion = 4,
    kMiniAbChainBits = 1429,
    kMiniAbEepImageOffset = 8 * (1 + (kMiniAbChainBits + 63) / 64),
    kMiniAbEepBytes = 1024,
};

/* The image length in bytes if pHeader (the image's first 8 bytes) is an
 * Arduboy state header, else 0. */
static inline uint32_t MiniRom_AbStateLength(const uint8_t *pHeader)
{
    if (memcmp(pHeader, "MSS1", 4) != 0 || pHeader[4] != kMiniAbStateSystem ||
        pHeader[5] != kMiniAbStateVersion) return 0;
    const uint32_t Words = (uint32_t)pHeader[6] | (uint32_t)pHeader[7] << 8;
    return Words * 8 >= kMiniAbEepImageOffset + kMiniAbEepBytes ? Words * 8 : 0;
}

/* Copy the EEPROM bytes found in one piece of the image (Length bytes at image
 * offset Offset) into Eep, or (ToImage) the other way round. */
static inline void MiniRom_AbEepTransfer(uint8_t *pPiece, uint32_t Offset, uint32_t Length,
                                         uint8_t Eep[kMiniAbEepBytes], bool ToImage)
{
    const uint32_t Start = Offset > kMiniAbEepImageOffset ? Offset : kMiniAbEepImageOffset;
    const uint32_t End = Offset + Length < kMiniAbEepImageOffset + kMiniAbEepBytes ?
        Offset + Length : kMiniAbEepImageOffset + kMiniAbEepBytes;
    for (uint32_t i = Start; i < End; ++i) {
        if (ToImage) pPiece[i - Offset] = Eep[i - kMiniAbEepImageOffset];
        else Eep[i - kMiniAbEepImageOffset] = pPiece[i - Offset];
    }
}
