/* atari_rom.h: A78 headers, 5200 types by size, 16 KB one/two chip, info block. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "atari_rom.h"

static FILE *Make(const uint8_t *pData, size_t Size)
{
    FILE *f = tmpfile();
    assert(f && fwrite(pData, 1, Size, f) == Size);
    return f;
}

int main(void)
{
    static uint8_t Rom[0x80000 + 1];
    AtariRomInfo_t Info;
    assert(AtariRom_SystemForPath("/x/Game.A78") == kAtariSystem7800 && AtariRom_SystemForPath("/x/g.a52") == kAtariSystem5200 &&
           !AtariRom_SystemForPath("/x.a78/g") && !AtariRom_SystemForPath("/x/g.a26"));

    /* 7800 with a v4 header: PAL, POKEY at $4000, mapper, title. */
    memset(Rom, 0, sizeof(Rom));
    Rom[0] = 4; memcpy(Rom + 1, "ATARI7800", 9); memcpy(Rom + 17, "Test Game  ", 11);
    Rom[53] = 0x00; Rom[54] = 0x03; Rom[57] = 1; Rom[64] = 5;
    FILE *f = Make(Rom, 128 + 0xC000);
    assert(AtariRom_Inspect(f, "/A78/Test.a78", true, &Info) == ESP_OK);
    assert(Info.System == 1 && Info.Size == 128 + 0xC000 && Info.Type == 1 && Info.CartType == 3 && Info.Mapper == 5 &&
           (Info.Flags & 1) && !strcmp(Info.Title, "Test Game"));
    uint8_t Block[kAtariInfoSize];
    AtariRom_InfoBlock(&Info, Block);
    assert(!memcmp(Block, "ATR1", 4) && Block[4] == 0x80 && Block[5] == 0xC0 && Block[8] == 1 && Block[9] == 1 &&
           Block[10] == 3 && Block[11] == 0 && Block[12] == 5 && Block[13] == 1);
    fclose(f);
    /* a v3 header: no mapper byte */
    Rom[0] = 3; f = Make(Rom, 128 + 0x4000);
    assert(AtariRom_Inspect(f, "/A78/Test.a78", true, &Info) == ESP_OK && Info.Mapper == 0);
    fclose(f);
    /* no header: by size; a PAL tag in the name */
    memset(Rom, 0xea, 0x8000);
    f = Make(Rom, 0x8000);
    assert(AtariRom_Inspect(f, "/A78/Game (Europe).a78", true, &Info) == ESP_OK && Info.Type == 0 && Info.CartType == 0 &&
           (Info.Flags & 1) && Info.Size == 0x8000);
    assert(AtariRom_Inspect(f, "/A78/Game (USA).a78", true, &Info) == ESP_OK && !(Info.Flags & 1));
    fclose(f);
    /* no header, 128 KB: Activision when the SuperGame reset vector is
     * useless and the one at 0x1DFFC is not (Rampage, Double Dragon) */
    {
        uint8_t *pBig = calloc(1, 0x20000);
        assert(pBig);
        pBig[0x1FFFC] = 0xFF; pBig[0x1FFFD] = 0xFF;   /* Rampage: $FFFF */
        pBig[0x1DFFC] = 0x3A; pBig[0x1DFFD] = 0xF0;   /* $F03A */
        f = Make(pBig, 0x20000);
        assert(AtariRom_Inspect(f, "/A78/Rampage (USA).a78", true, &Info) == ESP_OK && Info.CartType == 0x0100 && Info.Type == 0);
        AtariRom_InfoBlock(&Info, Block);
        assert(Block[10] == 0 && Block[11] == 1);
        fclose(f);
        pBig[0x1FFFC] = 0x00; pBig[0x1FFFD] = 0x00;   /* Double Dragon: $0000 */
        f = Make(pBig, 0x20000);
        assert(AtariRom_Inspect(f, "/A78/Double Dragon (USA).a78", true, &Info) == ESP_OK && Info.CartType == 0x0100);
        fclose(f);
        pBig[0x1FFFC] = 0x00; pBig[0x1FFFD] = 0xFF;   /* a SuperGame game: $FF00 */
        f = Make(pBig, 0x20000);
        assert(AtariRom_Inspect(f, "/A78/Rampart (USA) (Proto).a78", true, &Info) == ESP_OK && Info.CartType == 0);
        fclose(f);
        pBig[0x1FFFC] = 0xFF; pBig[0x1FFFD] = 0xFF; pBig[0x1DFFC] = 0xFF; pBig[0x1DFFD] = 0xFF;
        f = Make(pBig, 0x20000);   /* neither vector works: left as SuperGame */
        assert(AtariRom_Inspect(f, "/A78/Blank.a78", true, &Info) == ESP_OK && Info.CartType == 0);
        fclose(f);
        free(pBig);
    }
    /* POKEY at $4000 for headerless Ballblazer and Commando, by CRC-32 */
    {
        f = Make((const uint8_t *)"123456789", 9);
        uint32_t Crc = 0;
        assert(!fseek(f, 0, SEEK_SET) && AtariRom_Crc32(f, 9, &Crc) == ESP_OK && Crc == 0xCBF43926u);
        assert(AtariRom_Crc32(f, 1, &Crc) == ESP_FAIL);   /* past the end */
        fclose(f);
        assert(AtariRom_7800Pokey(0x8000, 0xA4C4808Bu) && AtariRom_7800Pokey(0x8000, 0xAFF85565u) &&
               AtariRom_7800Pokey(0x20000, 0xCD1A98C5u) && AtariRom_7800Pokey(0x20000, 0x7C211612u));
        assert(!AtariRom_7800Pokey(0x20000, 0xA4C4808Bu) && !AtariRom_7800Pokey(0x8000, 0x12345678u));
        /* every other 32 KB / 128 KB file stays without POKEY (above) */
    }
    f = Make(Rom, 0);
    assert(AtariRom_Inspect(f, "/A78/Empty.a78", true, &Info) == ESP_ERR_INVALID_SIZE);
    fclose(f);

    /* 5200: types by size */
    const struct { uint32_t Size; uint8_t Type; } Sizes[] = {
        {0x1000, 0x14}, {0x2000, 0x13}, {0x8000, 0x04}, {40960, 0x07}, {0x10000, 0x47}, {0x20000, 0x48}, {0x40000, 0x49}, {0x80000, 0x4a},
    };
    memset(Rom, 0, sizeof(Rom));
    for (size_t i = 0; i < sizeof(Sizes) / sizeof(Sizes[0]); ++i) {
        f = Make(Rom, Sizes[i].Size);
        assert(AtariRom_Inspect(f, "/A52/G.a52", true, &Info) == ESP_OK && Info.System == 2 && Info.Type == Sizes[i].Type &&
               Info.Flags == 0 && Info.Size == Sizes[i].Size);
        fclose(f);
    }
    f = Make(Rom, 0x3000);
    assert(AtariRom_Inspect(f, "/A52/G.a52", true, &Info) == ESP_ERR_INVALID_SIZE);
    fclose(f);
    f = Make(Rom, 0x80001);
    assert(AtariRom_Inspect(f, "/A52/G.a52", true, &Info) == ESP_ERR_INVALID_SIZE);
    fclose(f);
    /* Bounty Bob in the "type 1" order */
    Rom[0] = 0x2f; f = Make(Rom, 40960);
    assert(AtariRom_Inspect(f, "/A52/BB.a52", true, &Info) == ESP_OK && Info.Type == 7 && Info.Flags == 1);
    fclose(f);

    /* 16 KB: a start below $8000 is two chips (the name tag still wins). */
    memset(Rom, 0xea, 0x4000);
    Rom[0x3ffe] = 0x00; Rom[0x3fff] = 0x60;
    f = Make(Rom, 0x4000);
    assert(AtariRom_Inspect(f, "/A52/Low.a52", true, &Info) == ESP_OK && Info.Type == 0x06);
    assert(AtariRom_Inspect(f, "/A52/Low (One Chip).a52", true, &Info) == ESP_OK && Info.Type == 0x10);
    fclose(f);
    /* Start $8386: blank under one chip (offset $0386), code under two ($2386), as Pac-Man. */
    memset(Rom, 0xea, 0x4000);
    memset(Rom + 0x0300, 0xff, 0x200);
    Rom[0x3ffe] = 0x86; Rom[0x3fff] = 0x83;
    f = Make(Rom, 0x4000);
    assert(AtariRom_Inspect(f, "/A52/Pac.a52", true, &Info) == ESP_OK && Info.Type == 0x06);
    fclose(f);
    /* Start $8000: code at offset 0 (one chip), blank at $2000 (two chips). */
    memset(Rom, 0xea, 0x4000);
    memset(Rom + 0x2000, 0xff, 0x100);
    Rom[0x3ffe] = 0x00; Rom[0x3fff] = 0x80;
    f = Make(Rom, 0x4000);
    assert(AtariRom_Inspect(f, "/A52/Top.a52", true, &Info) == ESP_OK && Info.Type == 0x10);
    assert(AtariRom_Inspect(f, "/A52/Top [2chip].a52", true, &Info) == ESP_OK && Info.Type == 0x06);
    fclose(f);
    /* Both starts are code: JSR targets decide, two chips only by a clear margin.
     * JSR $9000: offset $1000 under one chip, $3000 under two. */
    for (int Case = 0; Case < 3; ++Case) {
        memset(Rom, 0xea, 0x4000);
        for (int i = 0; i < 10; ++i) { Rom[0x100 + i * 3] = 0x20; Rom[0x101 + i * 3] = 0x00; Rom[0x102 + i * 3] = 0x90; }
        if (Case == 0) Rom[0x1000] = 0xff;                       /* only two chips' target is code */
        if (Case == 1) Rom[0x3000] = 0xff;                       /* only one chip's */
        if (Case == 2) {                                         /* 6 of 10 vs 5 of 10: too close, one chip */
            for (int i = 0; i < 10; ++i) Rom[0x102 + i * 3] = (uint8_t)(0x90 + i);
            for (int i = 0; i < 5; ++i) Rom[0x1000 + i * 0x100] = 0xff;
            for (int i = 0; i < 4; ++i) Rom[0x3500 + i * 0x100] = 0xff;
        }
        Rom[0x3ffe] = 0x00; Rom[0x3fff] = 0xa0;
        f = Make(Rom, 0x4000);
        assert(AtariRom_Inspect(f, "/A52/Jsr.a52", true, &Info) == ESP_OK);
        assert(Info.Type == (Case == 0 ? 0x06 : 0x10));
        fclose(f);
    }
    puts("PASS: A78 headers, 5200 cartridge types, 16 KB chips, info block");
    return 0;
}
