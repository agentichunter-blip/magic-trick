/* cart_banks.c against simulated carts: MBC5, MBC5 with 8 bank bits,
 * MBC3/MBC1-like controllers, and blank chips. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_banks.h"

typedef enum { kMbc5, kMbc5Bits8, kMbc3 } Controller_t;

typedef struct
{
    Controller_t Kind;
    uint8_t *pChip;
    uint32_t Size;
    unsigned Reads;
} Cart_t;

static esp_err_t Read(void *pContext, uint16_t Bank, uint16_t InBank, uint8_t *pBlock)
{
    Cart_t *pCart = pContext;
    ++pCart->Reads;
    uint32_t Physical;
    if (Bank == kCartBanksFixed) Physical = 0;
    else if (pCart->Kind == kMbc3)
    {
        /* 0x3000 and 0x2000 both set the 7-bit bank; the last write (0x2000) wins, and 0 maps as 1. */
        Physical = Bank & 0x7f;
        if (!Physical) Physical = 1;
    }
    else Physical = pCart->Kind == kMbc5Bits8 ? (Bank & 0xff) : (Bank & 0x1ff);
    const uint32_t At = (Physical * 0x4000u + InBank) % pCart->Size;
    memcpy(pBlock, pCart->pChip + At, 1024);
    return ESP_OK;
}

static Cart_t Make(Controller_t Kind, uint32_t Size, int Fill)
{
    Cart_t Cart = {Kind, malloc(Size), Size, 0};
    if (Fill == 0) memset(Cart.pChip, 0xff, Size);
    else
    {
        uint32_t X = 0x12345678u; /* xorshift32: no repeat at any power of two this small */
        for (uint32_t i = 0; i < Size; ++i)
        {
            X ^= X << 13; X ^= X >> 17; X ^= X << 5;
            Cart.pChip[i] = (uint8_t)X;
        }
    }
    return Cart;
}

static esp_err_t Check(Cart_t *pCart, uint32_t *pCapacity)
{
    uint8_t Block[1024];
    return CartBanks_Check(pCapacity, Read, pCart, Block);
}

int main(void)
{
    uint32_t Capacity;

    /* MBC5 carts with data: accepted at full size. */
    Cart_t Cart = Make(kMbc5, 8u << 20, 1);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (8u << 20));
    free(Cart.pChip);
    Cart = Make(kMbc5, 2u << 20, 1);
    Capacity = 2u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (2u << 20));
    unsigned Small = Cart.Reads;
    assert(Small <= 3); /* a 2 MB cart only needs the bank 0 test */
    free(Cart.pChip);

    /* MBC3 (BennVenn) with data, 8 MB chip: refused before anything is written. */
    Cart = Make(kMbc3, 8u << 20, 1);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_ERR_INVALID_VERSION);
    free(Cart.pChip);
    /* ... and a 2 MB one too: its erases of bank 0 would hit bank 1. */
    Cart = Make(kMbc3, 2u << 20, 1);
    Capacity = 2u << 20;
    assert(Check(&Cart, &Capacity) == ESP_ERR_INVALID_VERSION);
    free(Cart.pChip);

    /* MBC3 with bank 0 and bank 1 alike (blank start) but data higher up: caught by the 2 MB repeat. */
    Cart = Make(kMbc3, 8u << 20, 1);
    memset(Cart.pChip, 0xff, 0x8000);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_ERR_INVALID_VERSION);
    free(Cart.pChip);

    /* MBC5 with only 8 bank bits: capped at 4 MB. */
    Cart = Make(kMbc5Bits8, 8u << 20, 1);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (4u << 20));
    free(Cart.pChip);

    /* Blank chips tell nothing: left as they are. */
    Cart = Make(kMbc3, 8u << 20, 0);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (8u << 20));
    free(Cart.pChip);
    Cart = Make(kMbc5, 8u << 20, 0);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (8u << 20));
    free(Cart.pChip);

    /* An MBC5 cart whose first two banks are alike but higher banks differ: accepted at full size. */
    Cart = Make(kMbc5, 8u << 20, 1);
    memset(Cart.pChip, 0xff, 0x8000);
    Capacity = 8u << 20;
    assert(Check(&Cart, &Capacity) == ESP_OK && Capacity == (8u << 20));
    free(Cart.pChip);

    puts("cart_banks_test: OK");
    return 0;
}
