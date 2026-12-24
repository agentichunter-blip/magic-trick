#include "cart_banks.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

enum { kBlock = 1024 };

/* Banks sampled for the repeat tests. Their 0x2000 values stay clear of
 * flash command bytes (0x90, 0x98, 0xB0, 0xF0): bank writes reach the chip. */
static const uint16_t kSamples[] = {0x01, 0x23, 0x45, 0x67};
/* Past 8 MiB bank 0 too (through the window): it holds the header of any
 * cart's game, so a cart with one small game still tells. */
static const uint16_t kHighSamples[] = {0x00, 0x01, 0x23, 0x45, 0x67};
static const uint16_t kInBank[] = {0x0000, 0x2000};

typedef struct
{
    uint32_t Hash;
    bool Blank;
} Sample_t;

static esp_err_t Take(CartBanksRead_t Read, void *pContext, uint16_t Bank, uint16_t InBank, uint8_t *pBlock,
                      Sample_t *pSample)
{
    const esp_err_t Result = Read(pContext, Bank, InBank, pBlock);
    if (Result != ESP_OK) return Result;
    uint32_t Hash = 2166136261u;
    bool Blank = true;
    for (size_t i = 0; i < kBlock; ++i)
    {
        Hash = (Hash ^ pBlock[i]) * 16777619u;
        Blank = Blank && pBlock[i] == 0xff;
    }
    pSample->Hash = Hash;
    pSample->Blank = Blank;
    printf("CARTADD bank_sample bank=0x%x at=0x%x hash=%08lx head=%02x%02x%02x%02x%02x%02x%02x%02x\n", Bank, InBank,
           (unsigned long)Hash, pBlock[0], pBlock[1], pBlock[2], pBlock[3], pBlock[4], pBlock[5], pBlock[6], pBlock[7]);
    return ESP_OK;
}

typedef enum { kVerdictUnknown, kVerdictDistinct, kVerdictRepeats } Verdict_t;

/* Whether bank b and bank b|Bit read the same for every sample: Distinct if
 * any pair differs, Repeats if all match and some hold data. */
static esp_err_t RepeatsAt(const uint16_t *pSamples, size_t Samples, CartBanksRead_t Read, void *pContext,
                           uint16_t Bit, uint8_t *pBlock, Verdict_t *pVerdict)
{
    bool Data = false;
    for (size_t s = 0; s < Samples; ++s)
        for (size_t o = 0; o < sizeof(kInBank) / sizeof(kInBank[0]); ++o)
        {
            Sample_t Low, High;
            esp_err_t Result = Take(Read, pContext, pSamples[s], kInBank[o], pBlock, &Low);
            if (Result == ESP_OK) Result = Take(Read, pContext, (uint16_t)(pSamples[s] | Bit), kInBank[o], pBlock, &High);
            if (Result != ESP_OK) return Result;
            if (Low.Hash != High.Hash || Low.Blank != High.Blank) { *pVerdict = kVerdictDistinct; return ESP_OK; }
            Data = Data || !Low.Blank;
        }
    *pVerdict = Data ? kVerdictRepeats : kVerdictUnknown;
    return ESP_OK;
}

static esp_err_t Repeats(CartBanksRead_t Read, void *pContext, uint16_t Bit, uint8_t *pBlock, Verdict_t *pVerdict)
{
    return RepeatsAt(kSamples, sizeof(kSamples) / sizeof(kSamples[0]), Read, pContext, Bit, pBlock, pVerdict);
}

esp_err_t CartBanks_Check(uint32_t *pCapacity, CartBanksRead_t Read, void *pContext, uint8_t *pBlock)
{
    if (!pCapacity || !Read || !pBlock) return ESP_ERR_INVALID_ARG;
    /* Bank 0 in the window: the real bank 0 on an MBC5, bank 1 on MBC1/MBC3. */
    Verdict_t Zero = kVerdictUnknown; /* Distinct: MBC5 (bank 0 maps), Repeats: MBC1/MBC3 */
    for (size_t o = 0; o < sizeof(kInBank) / sizeof(kInBank[0]) && Zero == kVerdictUnknown; ++o)
    {
        Sample_t Fixed, Window, One;
        esp_err_t Result = Take(Read, pContext, kCartBanksFixed, kInBank[o], pBlock, &Fixed);
        if (Result == ESP_OK) Result = Take(Read, pContext, 0, kInBank[o], pBlock, &Window);
        if (Result == ESP_OK) Result = Take(Read, pContext, 1, kInBank[o], pBlock, &One);
        if (Result != ESP_OK) return Result;
        if (Fixed.Hash == One.Hash) continue; /* e.g. both blank: tells nothing */
        if (Window.Hash == Fixed.Hash) Zero = kVerdictDistinct;
        else if (Window.Hash == One.Hash) Zero = kVerdictRepeats;
        else
        {
            printf("CARTADD banks: bank 0 window matches neither bank 0 nor bank 1\n");
            return ESP_ERR_INVALID_VERSION;
        }
    }
    if (Zero == kVerdictRepeats)
    {
        printf("CARTADD banks: bank 0 maps as bank 1 (MBC1/MBC3-like controller)\n");
        return ESP_ERR_INVALID_VERSION;
    }
    if (*pCapacity > 2u * 1024u * 1024u && Zero == kVerdictUnknown)
    {
        Verdict_t Bit7 = kVerdictUnknown;
        const esp_err_t Result = Repeats(Read, pContext, 0x80, pBlock, &Bit7);
        if (Result != ESP_OK) return Result;
        if (Bit7 == kVerdictRepeats)
        {
            printf("CARTADD banks: banks repeat every 2 MB (MBC1/MBC3-like controller)\n");
            return ESP_ERR_INVALID_VERSION;
        }
    }
    if (*pCapacity > 4u * 1024u * 1024u)
    {
        Verdict_t Bit8 = kVerdictUnknown;
        const esp_err_t Result = Repeats(Read, pContext, 0x100, pBlock, &Bit8);
        if (Result != ESP_OK) return Result;
        if (Bit8 == kVerdictRepeats)
        {
            printf("CARTADD banks: banks repeat every 4 MB: capacity 0x%lx -> 0x400000\n", (unsigned long)*pCapacity);
            *pCapacity = 4u * 1024u * 1024u;
        }
    }
    /* Past 8 MiB: only a controller with more bank bits at 0x3000 (the
     * ChisFlash-MBC5 MAX has 3) reaches there; a plain MBC5 repeats. Without
     * data to tell (blank samples), stay at the 8 MiB every MBC5 reaches. */
    static const struct { uint16_t Bit; uint32_t Limit; } kHigh[] = {{0x200, 8u << 20}, {0x400, 16u << 20}};
    for (size_t h = 0; h < sizeof(kHigh) / sizeof(kHigh[0]); ++h)
    {
        if (*pCapacity <= kHigh[h].Limit) break;
        Verdict_t High = kVerdictUnknown;
        const esp_err_t Result = RepeatsAt(kHighSamples, sizeof(kHighSamples) / sizeof(kHighSamples[0]), Read,
                                           pContext, kHigh[h].Bit, pBlock, &High);
        if (Result != ESP_OK) return Result;
        if (High != kVerdictDistinct)
        {
            printf("CARTADD banks: %s at %lu MB: capacity 0x%lx -> 0x%lx\n",
                   High == kVerdictRepeats ? "banks repeat" : "can't tell (blank)", (unsigned long)(kHigh[h].Limit >> 20),
                   (unsigned long)*pCapacity, (unsigned long)kHigh[h].Limit);
            *pCapacity = kHigh[h].Limit;
        }
    }
    printf("CARTADD banks: bank0=%s capacity=0x%lx\n",
           Zero == kVerdictDistinct ? "mbc5" : "unknown", (unsigned long)*pCapacity);
    return ESP_OK;
}
