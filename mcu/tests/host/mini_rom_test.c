/* Mini core games (main/mini_rom.h): info block, 2600 bank schemes, Arduboy .hex files, options file. */
#include <assert.h>
#include <unistd.h>
#include "mini_rom.h"

static uint8_t Rom[65536];

/* One Intel HEX line (with its checksum) for type/address/data. */
static void HexLine(FILE *f, unsigned Type, unsigned Address, const uint8_t *pData, unsigned n)
{
    unsigned Sum = n + (Address >> 8) + (Address & 255) + Type;
    fprintf(f, ":%02X%04X%02X", n, Address & 0xffff, Type);
    for (unsigned i = 0; i < n; ++i) { fprintf(f, "%02X", pData[i]); Sum += pData[i]; }
    fprintf(f, "%02X\r\n", (256 - (Sum & 255)) & 255);
}

static uint32_t SumCrc(uint32_t Crc, const uint8_t *p, size_t n) { while (n--) Crc += *p++; return Crc; }

static uint8_t Flags(uint32_t Size, const char *Name)
{
    MiniA26Scan_t Scan;
    MiniRom_A26Begin(&Scan);
    /* Fed in odd pieces: instructions across piece boundaries still count. */
    for (uint32_t Done = 0; Done < Size;) {
        const uint32_t n = Size - Done < 333 ? Size - Done : 333;
        MiniRom_A26Feed(&Scan, Rom + Done, n);
        Done += n;
    }
    return MiniRom_A26Flags(&Scan, Size, Name);
}

/* Code-like filler: distinct bytes, no hotspot patterns. */
static void Fill(uint32_t Size)
{
    for (uint32_t i = 0; i < Size; ++i) Rom[i] = (uint8_t)(i * 7 + 3 + (i >> 8));
    for (uint32_t i = 0; i < Size; ++i)
        if (Rom[i] == 0xad || Rom[i] == 0x8d || Rom[i] == 0x2c || Rom[i] == 0x0c || Rom[i] == 0x20 || Rom[i] == 0x85 ||
            Rom[i] == 0xbd || Rom[i] == 0x9d || Rom[i] == 0xb9 || Rom[i] == 0x99) Rom[i] = 0xea;
}

static void Put(uint32_t At, uint8_t a, uint8_t b, uint8_t c) { Rom[At] = a; Rom[At + 1] = b; Rom[At + 2] = c; }

/* Arduboy saves: the EEPROM's place in a state image (mini_rom.h) must match
 * the scan chain the FPGA netlist was generated with. */
static void ArduboySaveTest(void)
{
#ifdef MINI_SS_TABLE
    FILE *f = fopen(MINI_SS_TABLE, "r");
    assert(f);
    char Line[256];
    unsigned Chain = 0, Rams = 0, Words = 0;
    while (fgets(Line, sizeof(Line), f))
        if (sscanf(Line, "// ab_sys: chain %u bits, %u RAMs, image %u words", &Chain, &Rams, &Words) == 3) break;
    fclose(f);
    assert(Chain == kMiniAbChainBits);
    assert(Words * 8 >= kMiniAbEepImageOffset + kMiniAbEepBytes);
#endif
    assert(kMiniAbEepImageOffset == 192);
    uint8_t Header[8] = {'M', 'S', 'S', '1', 2, 4, 0x18, 0x04};   /* 1048 words */
    assert(MiniRom_AbStateLength(Header) == 8384);
    Header[4] = 1; assert(MiniRom_AbStateLength(Header) == 0);       /* a 2600 state */
    Header[4] = 2; Header[5] = 1; assert(MiniRom_AbStateLength(Header) == 0);
    Header[5] = 2; assert(MiniRom_AbStateLength(Header) == 0);       /* before the EEPROM fixes */
    Header[5] = 3; assert(MiniRom_AbStateLength(Header) == 0);
    Header[5] = 4; Header[6] = 10; Header[7] = 0; assert(MiniRom_AbStateLength(Header) == 0);

    static uint8_t Image[3 * 1024], Eep[kMiniAbEepBytes], Back[kMiniAbEepBytes];
    for (unsigned i = 0; i < sizeof(Image); ++i) Image[i] = (uint8_t)(i * 7);
    for (unsigned i = 0; i < sizeof(Eep); ++i) Eep[i] = (uint8_t)(i ^ 0x5a);
    for (uint32_t Offset = 0; Offset < sizeof(Image); Offset += 1024)
        MiniRom_AbEepTransfer(Image + Offset, Offset, 1024, Eep, true);
    for (unsigned i = 0; i < sizeof(Image); ++i)
        assert(Image[i] == (i >= 192 && i < 192 + 1024 ? (uint8_t)((i - 192) ^ 0x5a) : (uint8_t)(i * 7)));
    memset(Back, 0, sizeof(Back));
    for (uint32_t Offset = 0; Offset < sizeof(Image); Offset += 1024)
        MiniRom_AbEepTransfer(Image + Offset, Offset, 1024, Back, false);
    assert(memcmp(Back, Eep, sizeof(Eep)) == 0);
}

int main(void)
{
    ArduboySaveTest();
    uint8_t Info[kMiniInfoSize];
    MiniRomInfo_t I;

    assert(MiniRom_SystemForPath("/sdcard/CHROMAGIC/BACKUPS/A26/Pitfall! (USA).A26") == kMiniSystemA26);
    assert(MiniRom_SystemForPath("x/Game.HEX") == kMiniSystemAB && MiniRom_SystemForPath("Pong.ch8") == kMiniSystemC8);
    assert(!MiniRom_SystemForPath("x/Crystball.sv"));   /* the Supervision is no longer in the core */
    assert(!MiniRom_SystemForPath("Game.bin") && !MiniRom_SystemForPath("/a.ch8/game") && !MiniRom_SystemForPath(NULL));

    /* Info block layout. */
    MiniRom_Defaults(kMiniSystemC8, 246, &I);
    MiniRom_InfoBlock(&I, Info);
    assert(!memcmp(Info, "MNC1", 4) && Info[4] == 246 && Info[5] == 0 && Info[8] == 3 && Info[9] == 0 && Info[10] == 0);
    assert(Info[11] == 15 && Info[12] == 0 && Info[13] == (kMiniQuirkLogic | kMiniQuirkClip | kMiniQuirkVblank));
    assert(Info[14] == 5 && Info[15] == 8 && Info[16] == 7 && Info[17] == 9 && Info[18] == 6 && Info[19] == 4);
    assert(Info[20] == 0x80 && Info[21] == 0x80);
    assert(Info[22] == 0 && Info[23] == 0 && Info[24] == 0xff && Info[25] == 0x7f);
    assert(MiniRom_Bgr555(0xff0000) == 0x001f && MiniRom_Bgr555(0x00ff00) == 0x03e0 && MiniRom_Bgr555(0x0000ff) == 0x7c00);
    MiniRom_Defaults(kMiniSystemAB, 0x7000, &I);
    MiniRom_InfoBlock(&I, Info);
    assert(Info[8] == 4 && Info[9] == 0 && Info[4] == 0 && Info[5] == 0x70);
    assert(Info[22] == 0 && Info[23] == 0 && Info[24] == 0xff && Info[25] == 0x7f);   /* black, white */

    /* 2600: by size, with explicit schemes. */
    Fill(65536);
    assert(Flags(2048, "Combat.a26") == kMiniBank2K);
    assert(Flags(4096, "Combat (USA).a26") == kMiniBank00);
    assert(Flags(4096, "Combat (Europe).a26") == kMiniA26FlagPal);
    assert(Flags(4096, "Combat (USA, Europe).a26") == 0);
    assert(Flags(8192, "Asteroids.a26") == kMiniBankF8);
    assert(Flags(12288, "Omega Race.a26") == kMiniBankFA);
    assert(Flags(16384, "x.a26") == kMiniBankF6);
    assert(Flags(32768, "x.a26") == kMiniBankF4);
    assert(Flags(65536, "x.a26") == kMiniBank00);
    assert(Flags(10495, "Pitfall II (USA).a26") == kMiniBankP2 && Flags(10240, "p2.a26") == kMiniBankP2);

    /* F8 hotspot use keeps an 8 KiB game F8 even with a stray E0-like access. */
    Fill(8192);
    Put(0x100, 0xad, 0xf8, 0x1f); Put(0x1100, 0x2c, 0xf9, 0xff); Put(0x200, 0x8d, 0xe5, 0x1f);
    assert(Flags(8192, "x.a26") == kMiniBankF8);
    /* E0: slice hotspots. */
    Fill(8192);
    Put(0x100, 0xad, 0xe0, 0x1f); Put(0x500, 0x8d, 0xe9, 0xff); Put(0x1100, 0x2c, 0xf3, 0xbf);
    assert(Flags(8192, "Frogger II (USA).a26") == kMiniBankE0);
    /* Indexed slice base counts too. */
    Fill(8192);
    Put(0x100, 0xb9, 0xe0, 0x1f); Put(0x500, 0xbd, 0xe8, 0x1f); Put(0x900, 0x9d, 0xf0, 0x1f);
    assert(Flags(8192, "x.a26") == kMiniBankE0);
    /* 3F: STA $3F, across a piece boundary (333). */
    Fill(8192);
    Rom[332] = 0x85; Rom[333] = 0x3f; Rom[0x1500] = 0x85; Rom[0x1501] = 0x3f;
    assert(Flags(8192, "Espial.a26") == kMiniBank3F);
    Rom[0x1501] = 0x00;
    assert(Flags(8192, "x.a26") == kMiniBankF8);
    /* UA. */
    Fill(8192);
    Put(0x300, 0x8d, 0x40, 0x02); Put(0x1300, 0xad, 0x20, 0x02);
    assert(Flags(8192, "Pleiades.a26") == kMiniBankUA);
    /* FE: only Stella's signatures (JSR $D000; DEC $C5 in Decathlon), across a piece boundary. */
    Fill(8192);
    memcpy(Rom + 330, (const uint8_t[]){0x20, 0x00, 0xd0, 0xc6, 0xc5}, 5);
    assert(Flags(8192, "Decathlon.a26") == kMiniBankFE);
    /* JSR targets alone (no F8 hotspots, halves calling $Fxxx and $Dxxx) stay F8: the
     * old guess from them picked Blueprint, Solar Fox, Tapper... */
    Fill(8192);
    Put(0x100, 0x20, 0x00, 0xf1); Put(0x200, 0x20, 0x40, 0xf2); Put(0x300, 0x20, 0x00, 0xd0);
    Put(0x1100, 0x20, 0x00, 0xd1); Put(0x1200, 0x20, 0x40, 0xd2); Put(0x1300, 0x20, 0x00, 0xd3); Put(0x1400, 0x20, 0x00, 0xf0);
    assert(Flags(8192, "Blueprint.a26") == kMiniBankF8);
    /* 8 KiB E7 (Bump 'n' Jump): an E7 signature beats the E0 slice count its hotspots make. */
    Fill(8192);
    Put(0x100, 0xad, 0xe5, 0xff); Put(0x200, 0xad, 0xe4, 0xff); Put(0x1300, 0xad, 0xe6, 0xff); Put(0x1400, 0xad, 0xe0, 0xff);
    assert(Flags(8192, "Bump 'n' Jump.a26") == kMiniBankE7);
    /* Starpath Supercharger tape images (8,448 bytes a load) are refused. */
    {
        char Path[] = "/tmp/mini_ar_XXXXXX.a26";
        const int Fd = mkstemps(Path, 4);
        assert(Fd >= 0);
        static uint8_t Load[2 * 8448];
        assert(write(Fd, Load, sizeof(Load)) == (ssize_t)sizeof(Load));
        close(Fd);
        FILE *f = fopen(Path, "rb");
        MiniRomInfo_t Info;
        assert(MiniRom_Inspect(f, Path, NULL, true, &Info) == ESP_ERR_INVALID_RESPONSE);
        fclose(f);
        unlink(Path);
    }
    /* CommaVid: RAM writes through $F3FF,X (2 KiB) or $F400,Y (4 KiB). */
    Fill(2048);
    Put(0x100, 0x9d, 0xff, 0xf3);
    assert(Flags(2048, "MagiCard.a26") == kMiniBankCV);
    Fill(4096);
    Put(0x100, 0x99, 0x00, 0xf4);
    assert(Flags(4096, "Video Life.a26") == kMiniBankCV);
    /* E7 vs F6 (16 KiB). */
    Fill(16384);
    Put(0x100, 0xad, 0xe4, 0x1f); Put(0x2100, 0x8d, 0xe8, 0x1f); Put(0x3100, 0x2c, 0xe7, 0xff);
    assert(Flags(16384, "BurgerTime.a26") == kMiniBankE7);
    Put(0x110, 0xad, 0xf6, 0x1f); Put(0x120, 0xad, 0xf7, 0x1f); Put(0x130, 0xad, 0xf8, 0x1f); Put(0x140, 0xad, 0xf9, 0x1f);
    assert(Flags(16384, "x.a26") == kMiniBankF6);
    /* F0 (64 KiB). */
    Fill(65536);
    Put(0x100, 0xad, 0xf0, 0x1f); Put(0x8100, 0xad, 0xf0, 0xff);
    assert(Flags(65536, "Megaboy.a26") == kMiniBankF0);
    /* Superchip: every bank's RAM area is one repeated byte. */
    Fill(32768);
    for (uint32_t Bank = 0; Bank < 8; ++Bank) memset(Rom + Bank * 4096, Bank == 3 ? 0x00 : 0xff, 256);
    assert(Flags(32768, "Fatal Run.a26") == (kMiniBankF4 | kMiniA26FlagSc));
    Rom[3 * 4096 + 200] = 1;
    assert(Flags(32768, "x.a26") == kMiniBankF4);
    Fill(8192);
    memset(Rom, 0, 256); memset(Rom + 4096, 0, 256);
    assert(Flags(8192, "Dig Dug (Europe).a26") == (kMiniBankF8 | kMiniA26FlagSc | kMiniA26FlagPal));
    /* Name tags win. */
    assert(Flags(8192, "Dig Dug (F8).a26") == kMiniBankF8);
    assert(Flags(8192, "Thing [FE].a26") == kMiniBankFE);
    assert(Flags(16384, "Crystal Castles (F6SC).a26") == (kMiniBankF6 | kMiniA26FlagSc));
    assert(Flags(4096, "Magicard (CV).a26") == kMiniBankCV);
    assert(Flags(8192, "x (E0) (PAL).a26") == (kMiniBankE0 | kMiniA26FlagPal));
    Fill(8192);
    assert(Flags(8192, "x (SC).a26") == (kMiniBankF8 | kMiniA26FlagSc));
    assert(Flags(8192, "Thing (1983) (Rev 1).a26") == kMiniBankF8);

    /* Options file. */
    MiniRom_Defaults(kMiniSystemC8, 300, &I);
    static const char Config[] = "# CHIP-8 Archive\nplatform=schip\r\nipf = 200\nquirks=shift, clip\nkeys=5879 64-C\n"
                                 "colors=#113152,acd5ff\nbogus=1\nipf=abc\n";
    MiniRom_ApplyConfig(&I, Config, strlen(Config));
    assert(I.Ipf == 200 && I.Quirks == (kMiniQuirkShift | kMiniQuirkClip));
    assert(I.Keys[0] == 5 && I.Keys[5] == 4 && I.Keys[6] == kMiniKeyNone && I.Keys[7] == 0xc);
    assert(I.Colors[0] == MiniRom_Bgr555(0x113152) && I.Colors[1] == MiniRom_Bgr555(0xacd5ff));
    MiniRom_Defaults(kMiniSystemC8, 300, &I);
    MiniRom_ApplyConfig(&I, "platform=schip", strlen("platform=schip"));
    assert(I.Ipf == 30 && I.Quirks == (kMiniQuirkShift | kMiniQuirkLoadStore | kMiniQuirkJump | kMiniQuirkClip));
    MiniRom_ApplyConfig(&I, "quirks=none\nkeys=123\nquirks=warp\nipf=0", strlen("quirks=none\nkeys=123\nquirks=warp\nipf=0"));
    assert(I.Quirks == 0 && I.Keys[0] == 5 && I.Ipf == 30);
    MiniRom_ApplyConfig(&I, "ipf=99999", strlen("ipf=99999"));
    assert(I.Ipf == 65535);
    /* 2600 switches and scheme. */
    MiniRom_Defaults(kMiniSystemA26, 8192, &I);
    I.Flags = kMiniBankE0;
    MiniRom_ApplyConfig(&I, "left=A\nbw=1\npal=1\n", strlen("left=A\nbw=1\npal=1\n"));
    assert(I.Switches == 0x05 && I.Flags == (kMiniBankE0 | kMiniA26FlagPal));
    MiniRom_ApplyConfig(&I, "scheme=F8SC\nleft=B", strlen("scheme=F8SC\nleft=B"));
    assert(I.Flags == (kMiniBankF8 | kMiniA26FlagSc | kMiniA26FlagPal) && I.Switches == 0x04);
    assert(MiniRom_SchipTag("/x/Octopeg (SCHIP).ch8") && !MiniRom_SchipTag("/x/Octopeg.ch8"));

    /* Inspect: sizes, the options file next to the game. */
    char Dir[] = "/tmp/mini_rom_test.XXXXXX";
    assert(mkdtemp(Dir));
    char Path[128], Cfg[140];
    snprintf(Path, sizeof(Path), "%s/Pong.ch8", Dir);
    snprintf(Cfg, sizeof(Cfg), "%s.cfg", Path);
    FILE *f = fopen(Path, "wb"); fwrite(Rom, 1, 246, f); fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, Cfg, true, &I) == ESP_OK && I.System == kMiniSystemC8 && I.Size == 246 && I.Ipf == 15);
    fclose(f);
    f = fopen(Cfg, "wb"); fputs("ipf=7\nplatform=chip8\nquirks=vblank\n", f); fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, Cfg, true, &I) == ESP_OK && I.Ipf == 15 && I.Quirks == kMiniQuirkVblank);
    fclose(f);
    f = fopen(Path, "wb"); fwrite(Rom, 1, 0xE01, f); fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_SIZE);
    fclose(f);
    unlink(Cfg); unlink(Path);
    snprintf(Path, sizeof(Path), "%s/Espial (USA).a26", Dir);
    Fill(8192); Rom[10] = 0x85; Rom[11] = 0x3f; Rom[20] = 0x85; Rom[21] = 0x3f;
    f = fopen(Path, "wb"); fwrite(Rom, 1, 8192, f); fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_OK && I.Flags == kMiniBank3F && ftell(f) == 0);
    assert(MiniRom_Inspect(f, Path, NULL, false, &I) == ESP_OK && I.Flags == 0 && I.Size == 8192);
    fclose(f);
    unlink(Path);
    f = fopen(Path, "wb"); fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_SIZE);
    fclose(f);
    unlink(Path);

    /* Arduboy: .hex records become the flash image; its size is the core's. */
    snprintf(Path, sizeof(Path), "%s/Arduventure.hex", Dir);
    uint8_t Bytes[16];
    for (unsigned i = 0; i < 16; ++i) Bytes[i] = (uint8_t)(0x40 + i);
    f = fopen(Path, "wb");
    HexLine(f, 0, 0x0000, Bytes, 16);
    HexLine(f, 0, 0x0010, Bytes, 16);
    HexLine(f, 0, 0x6ff0, Bytes, 16);      /* last line ends at 0x7000 */
    HexLine(f, 3, 0x0000, Bytes, 4);       /* start address: ignored */
    HexLine(f, 1, 0x0000, NULL, 0);
    fputs("\r\n", f);
    fclose(f);
    f = fopen(Path, "rb");
    assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_OK && I.System == kMiniSystemAB && I.Size == 0x7000 && ftell(f) == 0);
    {
        MiniHex_t Hex;
        MiniRom_HexBegin(&Hex, f, SumCrc);
        uint8_t Data[kMiniHexRecordMax];
        uint32_t At, Seen = 0;
        int n;
        while ((n = MiniRom_HexNext(&Hex, &At, Data)) > 0) { assert(n == 16 && Data[15] == 0x4f); Seen += At; }
        assert(n == 0 && Seen == 0x0000 + 0x0010 + 0x6ff0);
        /* the CRC covers every byte of the file */
        fseek(f, 0, SEEK_END);
        const long Length = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint32_t Sum = 0; int c;
        while ((c = fgetc(f)) != EOF) Sum += (uint8_t)c;
        assert(Hex.CrcValue == Sum && Hex.Bytes == (uint32_t)Length);
    }
    fclose(f);
    /* an extended linear address past the flash, a bad checksum, no end record, too big: refused */
    f = fopen(Path, "wb");
    const uint8_t Upper[2] = {0x00, 0x01};
    HexLine(f, 4, 0, Upper, 2); HexLine(f, 0, 0, Bytes, 16); HexLine(f, 1, 0, NULL, 0);
    fclose(f);
    f = fopen(Path, "rb"); assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_SIZE); fclose(f);
    f = fopen(Path, "wb"); fputs(":10000000404142434445464748494A4B4C4D4E4F00\n:00000001FF\n", f); fclose(f);
    f = fopen(Path, "rb"); assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_RESPONSE); fclose(f);
    f = fopen(Path, "wb"); HexLine(f, 0, 0, Bytes, 16); fclose(f);
    f = fopen(Path, "rb"); assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_RESPONSE); fclose(f);
    f = fopen(Path, "wb"); HexLine(f, 0, 0x7ff8, Bytes, 16); HexLine(f, 1, 0, NULL, 0); fclose(f);
    f = fopen(Path, "rb"); assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_SIZE); fclose(f);
    f = fopen(Path, "wb"); fputs("not a hex file\n", f); fclose(f);
    f = fopen(Path, "rb"); assert(MiniRom_Inspect(f, Path, NULL, true, &I) == ESP_ERR_INVALID_RESPONSE); fclose(f);
    unlink(Path);
    rmdir(Dir);
    puts("PASS: mini core info block, 2600 bank schemes, Arduboy .hex, options file");
    return 0;
}
