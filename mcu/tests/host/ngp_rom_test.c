/* ngp_rom.h: cartridge header, launch block, BIOS check, save files. */
#include <assert.h>
#include "ngp_rom.h"

static FILE *Make(const uint8_t *pData, size_t Size) {
    FILE *f = tmpfile(); assert(f && fwrite(pData, 1, Size, f) == Size && !fflush(f)); return f;
}
static uint32_t Seed = 1;
static uint32_t Rand(void) { Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5; return Seed; }
static uint8_t Rom[0x400001], Was[0x400000], Now[0x400000], Back[0x400000];

static void Header(const char *pTitle, uint8_t Catalog, uint8_t Sub) {
    memset(Rom, 0x11, sizeof(Rom)); memset(Rom, 0, 0x40);
    memcpy(Rom, "COPYRIGHT BY SNK CORPORATION", 28);
    Rom[0x1d] = 0x01; Rom[0x1e] = 0x20; Rom[0x20] = Catalog; Rom[0x21] = Catalog ? 1 : 0; Rom[0x22] = Sub;
    memcpy(Rom + 0x24, pTitle, strlen(pTitle));
}
static esp_err_t Inspect(size_t Size, NgpRomInfo_t *pInfo) {
    FILE *f = Make(Rom, Size); const esp_err_t r = NgpRom_Inspect(f, pInfo);
    assert(r != ESP_OK || ftell(f) == 0); fclose(f); return r;
}
/* What the firmware does: every changed piece of the flagged blocks, in order. */
static FILE *Write(uint32_t Flash) {
    FILE *f = tmpfile(); NgpSaveWriter_t w; assert(f && NgpSave_Begin(&w, f) == ESP_OK);
    for (uint32_t o = 0; o < Flash; o += 1024)
        if (memcmp(Was + o, Now + o, 1024)) assert(NgpSave_Add(&w, o, Now + o) == ESP_OK);
    assert(NgpSave_End(&w) == ESP_OK && !fflush(f));
    fseek(f, 0, SEEK_END); assert((uint32_t)ftell(f) == w.Bytes); return f;
}
static void RoundTrip(uint32_t Flash) {
    FILE *f = Write(Flash); NgpSave_t s;
    assert(NgpSave_Open(f, Flash, &s) == ESP_OK);
    for (uint32_t o = 0; o < Flash; o += 1024) {
        memcpy(Back + o, Was + o, 1024); assert(NgpSave_Overlay(f, &s, o, Back + o) == ESP_OK);
        if (memcmp(Was + o, Now + o, 1024)) assert(s.Blocks >> (o / kNgpBlockBytes) & 1);
    }
    assert(!memcmp(Back, Now, Flash)); NgpSave_Free(&s); fclose(f);
}
int main(void) {
    assert(NgpRom_IsPath("/NGP/a.ngp") && NgpRom_IsPath("a.NGC") && !NgpRom_IsPath("a.ngc/b") && !NgpRom_IsPath("a.rom") && !NgpRom_IsPath(NULL));
    NgpRomInfo_t i;
    Header("TEST GAME", 0, 0);
    static const uint32_t Sizes[][2] = {{0x40000, 0x80000}, {0x80000, 0x80000}, {0x80001, 0x100000}, {0x100000, 0x100000},
        {0x200000, 0x200000}, {0x200001, 0x400000}, {0x400000, 0x400000}};
    for (size_t k = 0; k < sizeof(Sizes) / sizeof(Sizes[0]); ++k)
        assert(Inspect(Sizes[k][0], &i) == ESP_OK && i.Size == Sizes[k][0] && i.FlashBytes == Sizes[k][1] && !i.Flags && !strcmp(i.Title, "TEST GAME"));
    assert(Inspect(0x400001, &i) == ESP_ERR_INVALID_SIZE && Inspect(10, &i) == ESP_ERR_INVALID_SIZE);
    memcpy(Rom, " LICENSED BY SNK CORPORATION", 28); assert(Inspect(0x80000, &i) == ESP_OK);
    Rom[0x1e] = 0; assert(Inspect(0x80000, &i) == ESP_ERR_INVALID_RESPONSE);
    Rom[0x1e] = 0x20; Rom[3] = 'x'; assert(Inspect(0x80000, &i) == ESP_ERR_INVALID_RESPONSE);
    Header("DELTA WARP ", 3, 5); assert(Inspect(0x80000, &i) == ESP_OK && i.Flags == 1 && i.FlashBytes == 0x100000);
    uint8_t b[1024];
    assert(NgpRom_LaunchBlock(&i, b) == 16 + 15 * 4 && !memcmp(b, "NGP1", 4) && NgpSave_Le32(b + 4) == 0x80000 && b[8] == 1 && b[9] == 15);
    /* The checksum the BIOS expects is the last patch: the sum of the settings it covers. */
    assert(b[16] == 0x25 && b[17] == 0x2c && b[18] == 0xdc && b[72] == 0x14 && b[73] == 0x2c && b[74] == 0xdd && !b[75] && !b[76]);

    uint8_t v[32]; for (int k = 0; k < 32; k += 4) { v[k] = 1; v[k + 1] = 2; v[k + 2] = 0xff; v[k + 3] = 0; }
    assert(NgpRom_BiosVectorsOk(v)); v[14] = 0x20; assert(!NgpRom_BiosVectorsOk(v));

    /* Saves: nothing changed, everything changed, across the two chips, random. */
    for (uint32_t k = 0; k < sizeof(Was); ++k) Was[k] = (uint8_t)Rand();
    memcpy(Now, Was, sizeof(Now)); RoundTrip(0x80000);
    memset(Now + 0x1ff800, 0xff, 0x1000); RoundTrip(0x400000);
    FILE *f = Write(0x400000); uint8_t h[24]; fseek(f, 0, SEEK_SET); assert(fread(h, 1, 24, f) == 24);
    assert(h[0] == 0x53 && !h[1] && h[2] == 2 && NgpSave_Le32(h + 8) == 0x3ff800 && h[12] == 0 && h[13] == 8);   /* one record per chip */
    fseek(f, 8 + 8 + 2048, SEEK_SET); assert(fread(h, 1, 8, f) == 8 && NgpSave_Le32(h) == 0x800000); fclose(f);
    memset(Now, 0, 0x100000); RoundTrip(0x400000);
    for (int n = 0; n < 60; ++n) {
        memcpy(Now, Was, 0x200000);
        for (int w = Rand() % 40; w >= 0; --w) { const uint32_t at = Rand() % 0x200000; Now[at] ^= 1 + Rand() % 255; if (at + 3000 < 0x200000 && Rand() & 1) memset(Now + at, 0xff, Rand() % 3000); }
        RoundTrip(0x200000);
    }
    /* Another emulator's file: records of any length and order, several in one 1 KiB piece, the later one winning. */
    const uint8_t other[] = {0x53,0,3,0, 8+8+3+8+2+8+1,0,0,0, 0x10,0,0x20,0, 3,0,0,0, 1,2,3, 0xff,0x03,0x20,0, 2,0,9,9, 4,5, 0x11,0,0x20,0, 1,0,0,0, 7};
    f = Make(other, sizeof(other)); NgpSave_t s; assert(NgpSave_Open(f, 0x80000, &s) == ESP_OK && s.Count == 3 && s.Blocks == 1);
    uint8_t p[2048]; memset(p, 0, sizeof(p)); assert(NgpSave_Overlay(f, &s, 0, p) == ESP_OK && NgpSave_Overlay(f, &s, 1024, p + 1024) == ESP_OK);
    assert(p[16] == 1 && p[17] == 7 && p[18] == 3 && p[1023] == 4 && p[1024] == 5); NgpSave_Free(&s); fclose(f);
    /* Damaged files: every truncation, a wrong id, a record outside the cartridge; random bytes never crash. */
    for (size_t n = 0; n < sizeof(other); ++n) { f = Make(other, n); assert(NgpSave_Open(f, 0x80000, &s) == ESP_ERR_INVALID_RESPONSE && !s.pRecords); fclose(f); }
    for (int n = 0; n < 3000; ++n) {
        uint8_t bad[sizeof(other)]; memcpy(bad, other, sizeof(bad)); for (int k = Rand() % 3; k >= 0; --k) bad[Rand() % sizeof(bad)] = (uint8_t)Rand();
        f = Make(bad, sizeof(bad));
        if (NgpSave_Open(f, 0x80000, &s) == ESP_OK) { for (unsigned k = 0; k < s.Count; ++k) assert(s.pRecords[k].Offset + s.pRecords[k].Length <= 0x80000); NgpSave_Free(&s); }
        fclose(f);
    }
    uint8_t far_[sizeof(other)]; memcpy(far_, other, sizeof(far_)); far_[10] = 0x28; f = Make(far_, sizeof(far_));
    assert(NgpSave_Open(f, 0x80000, &s) == ESP_ERR_INVALID_RESPONSE); fclose(f);
    puts("PASS: Neo Geo Pocket header, launch block, BIOS check and save files");
}
