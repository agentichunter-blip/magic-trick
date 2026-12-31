/* Neo Geo Pocket, PICO-8 and Atari games on a cartridge, in the real loader and save code, across the
 * core switch: the GB core reads the cartridge and stages the game in PSRAM, the FPGA reloads
 * (its PSRAM self-test overwrites a few blocks), and the game's core carries on without the
 * cartridge. The storage is the internal store or an SD card: two open files at most. */
#include <assert.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_err.h"
#define CART_STORE_TEST_STAGE
static unsigned Pico8BiosCrc;
#define PICO8_BIOS_CRC Pico8BiosCrc
static char Card[64], CartDir[80];   /* stand in for /sdcard and /cart */
static const char *Real(const char *p, char Out[512]) {
    if (!strncmp(p, "/sdcard", 7)) snprintf(Out, 512, "%s%s", Card, p + 7);
    else if (!strncmp(p, "/cart/", 6)) snprintf(Out, 512, "%s/%s", CartDir, p + 6);
    else snprintf(Out, 512, "%s", p);
    return Out;
}
static FILE *CartFiles[2];
static unsigned OpenFiles, HeadOnlyReads;
static bool CartReadable;   /* the running core reads the cartridge */
static FILE *CardOpen(const char *p, const char *m) {
    char b[512];
    const bool Cart = !strncmp(p, "/cart/", 6);
    if (Cart) {
        assert(*m == 'r');
        const int i = CartFiles[0] ? 1 : 0;
        assert(!CartFiles[i]);
        /* Another core has only the staged game's first 1 KiB (and its size). */
        assert(CartReadable || !strstr(p, "[BIOS]"));
        return CartFiles[i] = fopen(Real(p, b), m);
    }
    assert(OpenFiles < 2);
    FILE *f = fopen(Real(p, b), m); OpenFiles += f != NULL; return f;
}
static int CardClose(FILE *f) {
    for (int i = 0; i < 2; ++i) if (f == CartFiles[i]) { CartFiles[i] = NULL; return fclose(f); }
    assert(OpenFiles); --OpenFiles; return fclose(f);
}
static size_t CardRead(void *d, size_t s, size_t n, FILE *f) {
    if (!CartReadable && (f == CartFiles[0] || f == CartFiles[1])) {
        ++HeadOnlyReads;
        if ((size_t)ftell(f) + s * n > 1024) return 0;
    }
    return fread(d, s, n, f);
}
static int CardUnlink(const char *p) { char b[512]; return unlink(Real(p, b)); }
static int CardRename(const char *p, const char *q) { char b[512], c[512]; return rename(Real(p, b), Real(q, c)); }
static int CardMkdir(const char *p, mode_t m) { char b[512]; return mkdir(Real(p, b), m); }
static int CardStat(const char *p, struct stat *s) { char b[512]; return stat(Real(p, b), s); }
static DIR *CardDir(const char *p) { char b[512]; return opendir(Real(p, b)); }
#define fclose CardClose
#define fopen CardOpen
#define fread CardRead
#define opendir CardDir
#define unlink CardUnlink
#define rename CardRename
#define mkdir CardMkdir
#define stat(p, s) CardStat(p, s)
#include "../../main/virtual_cart.c"
#undef fclose
#undef fopen
#undef fread
#undef opendir
#undef unlink
#undef rename
#undef mkdir
#undef stat

static uint8_t Psram[0x800000], Snap[1024];
static uint64_t Dirty;
static uint16_t SnapSequence;
static bool Mounted, Bulk, Started, Quiesced, Held, Fresh, NoCard;
static CoreSystem_t Core = kCoreSystem_GB;
static char Pending[256], Staged[256], ErrorText[64];
static uint32_t StagedCrc, WantCrc;
static struct { uint32_t Address; uint8_t Data[1024]; } Kept[16];
static unsigned KeptCount, Errors;
static uint8_t Pico8Save[512];
static bool Pico8Dirty;
static TickType_t Ticks;

static bool Hazard(uint32_t A) { return CartStore_PsramHazard(A); }
static void GameWrite(uint32_t o, uint8_t v) { Psram[kRomBase + o] = v; Dirty |= 1ull << (o >> 16); }

/* cart_store.c's rule, and its list of blocks kept in NVS (16 addresses, 6 different contents). */
bool CartStore_PsramHazard(uint32_t Address) {
    for (uint32_t k = 0; k < 8; ++k) {
        const uint32_t Start = (k * 0x80002u) & ~1023u, End = ((k * 0x80002u) + 2047u) & ~1023u;
        if (Address + 1024 > Start && Address < End) return true;
    }
    return false;
}
bool CartStore_CanReadCart(void) { return Core == kCoreSystem_GB; }
esp_err_t CartStore_HoldCart(void) { assert(CartStore_CanReadCart()); Held = true; return ESP_OK; }
void CartStore_ReleaseCart(bool Exit) { assert(Held && Exit); Held = false; }
esp_err_t CartStore_StageBegin(const char *p) { assert(Held); snprintf(Staged, sizeof(Staged), "%s", p); KeptCount = 0; Fresh = false; return ESP_OK; }
void CartStore_StageBlock(uint32_t A, const uint8_t *D) { if (!Hazard(A)) return; assert(KeptCount < 6); Kept[KeptCount].Address = A; memcpy(Kept[KeptCount++].Data, D, 1024); }
esp_err_t CartStore_StageCommit(uint32_t Crc) { if (Crc != WantCrc) return ESP_ERR_INVALID_CRC; StagedCrc = Crc; Fresh = true; return ESP_OK; }
bool CartStore_ReplayReady(const char *p, uint32_t *c, uint32_t *s) { (void)s; if (!Fresh || strcmp(p, Staged)) return false; *c = StagedCrc; return true; }
size_t CartStore_ReplayCount(void) { return KeptCount; }
bool CartStore_ReplayBlock(size_t i, uint32_t *A, const uint8_t **D) { if (i >= KeptCount) return false; *A = Kept[i].Address; *D = Kept[i].Data; return true; }
void CartStore_ReplayDone(void) { Fresh = false; }
esp_err_t CartStore_StageMirror(uint32_t a, uint32_t b) { (void)a; (void)b; assert(false); return ESP_FAIL; }
void CartStore_StageSetRotation(uint8_t r) { (void)r; }
uint8_t CartStore_ReplayRotation(void) { return 0; }
FILE *CartStore_OpenMirror(uint32_t a, uint32_t *b) { (void)a; (void)b; return NULL; }

bool CoreSwitch_IsSupported(void) { return true; }
bool CoreSwitch_IsTarget(bool GG) { (void)GG; return false; }
bool CoreSwitch_IsCore(CoreSystem_t S) { return S == Core; }
CoreSystem_t CoreSwitch_SystemForPath(const char *P) {
    return strstr(P, ".p8c") ? kCoreSystem_Pico8 : NgpRom_IsPath(P) ? kCoreSystem_NGP : AtariRom_SystemForPath(P) ? kCoreSystem_Atari : kCoreSystem_GB;
}
static esp_err_t Reload(const char *P, CoreSystem_t To) {
    assert(!Mounted && !Bulk && !Active && !Started && !Held && !OpenFiles);
    snprintf(Pending, sizeof(Pending), "%s", P);
    Core = To; CartReadable = To == kCoreSystem_GB;
    for (uint32_t A = 0; A < 0x400000; A += 1024) if (Hazard(A)) memset(Psram + A, 0xa5, 1024);   /* the self-test */
    memset(Psram, 0x11, 0x20000);                                                                /* frame buffers */
    return ESP_ERR_TIMEOUT;
}
esp_err_t CoreSwitch_Request(const char *P) { return Reload(P, CoreSwitch_SystemForPath(P)); }
esp_err_t CoreSwitch_RequestVia(const char *P, CoreSystem_t T) { return Reload(P, T); }
esp_err_t GGCheats_Install(const CheatPlan_t *P) { (void)P; assert(false); return ESP_FAIL; }
esp_err_t GBCheats_Install(const CheatPlan_t *P) { (void)P; assert(false); return ESP_FAIL; }
esp_err_t Cheats_Prepare(const char *P, FILE *R, CheatPlan_t *C) { (void)P; (void)R; *C = (CheatPlan_t){0}; return ESP_OK; }
esp_err_t RecentGames_Remember(const char *P) { (void)P; assert(false); return ESP_OK; }
esp_err_t LastGame_Remember(const char *P) { (void)P; assert(false); return ESP_OK; }
void PwrMgr_InhibitSleep(void) {}
void PwrMgr_AllowSleep(void) {}
TickType_t xTaskGetTickCount(void) { return Ticks; }
void vTaskDelay(TickType_t T) { Ticks += T; }
static sdmmc_card_t TheCard;
esp_err_t SDCard_Mount(sdmmc_card_t **Out) { assert(!Mounted); if (NoCard) return ESP_FAIL; Mounted = true; *Out = &TheCard; return ESP_OK; }
esp_err_t SDCard_Unmount(sdmmc_card_t *V) { assert(Mounted && V == &TheCard && !OpenFiles && !CartFiles[0] && !CartFiles[1]); Mounted = false; return ESP_OK; }
bool SDCard_IsVirtual(void) { return true; }
void SDCard_TuneWrite(FILE *f) { (void)f; }
esp_err_t CartBulk_Begin(void) { assert(Mounted && !Bulk); Bulk = true; return ESP_OK; }
void CartBulk_End(void) { assert(Bulk); Bulk = false; }
esp_err_t CartBulk_WritePSRAMBlock(uint32_t A, const uint8_t *D) {
    assert(Bulk && !Started && A + 1024 <= sizeof(Psram) && !(A & 1023)); memcpy(Psram + A, D, 1024); return ESP_OK;
}
esp_err_t CartBulk_ReadVirtualBlock(uint16_t S, uint8_t *D) { assert(Bulk && S == SnapSequence); memcpy(D, Snap, 1024); return ESP_OK; }
esp_err_t CartLink_VirtualCommand(uint8_t C, uint16_t Config, uint8_t High, CartLinkResponse_t *Out) {
    memset(Out, 0, sizeof(*Out)); Out->Count = 4;
    uint32_t r = 0;
    if (C == kVirtualCommandPrepare || C == kVirtualCommandStop) { Started = Quiesced = false; Dirty = 0; }
    if (C == kVirtualCommandStart) { Started = true; if (Core == kCoreSystem_Pico8) memcpy(Pico8Save, Psram + 0xfc00, 512); }
    if (C == 8) Quiesced = true;
    if (C == 9) Quiesced = false;
    if (C == kVirtualCommandStateBlock && Core == kCoreSystem_Pico8) { Pico8Dirty = false; SnapSequence = Config; memset(Snap, 0, 1024); memcpy(Snap, Pico8Save, 512); }
    else if (C == kVirtualCommandStateBlock) {
        const uint32_t Piece = (uint32_t)(Config >> 11) << 7 | High;
        if (!(Piece & 63)) Dirty &= ~(1ull << (Piece >> 6));
        memcpy(Snap, Psram + kRomBase + Piece * 1024, 1024); SnapSequence = Config;
    }
    const uint32_t Tag = Core == kCoreSystem_NGP ? 0x50010000u : Core == kCoreSystem_Atari ? 0x41010000u :
        Core == kCoreSystem_Pico8 ? 0x38010000u : 0;
    if (C == 12) r = 0x53530000u | (Dirty || Pico8Dirty ? 0x20u : 0) | 0x40u;
    else if (C == 18) r = (uint32_t)Dirty;
    else if (C == 19) r = (uint32_t)(Dirty >> 32);
    else r = Tag | (Started ? 0x403bu | (Quiesced ? 0x200u : 0) : 0x0018u);
    for (int i = 0; i < 4; ++i) Out->Data[i] = (uint8_t)(r >> (8 * i));
    return ESP_OK;
}
void RomBrowserUI_SetProgress(uint32_t V, uint32_t T) { assert(V <= T); }
bool RomBrowserUI_SetComplete(void) { return true; }
void RomBrowserUI_SetError(esp_err_t E) { snprintf(ErrorText, sizeof(ErrorText), "%s", esp_err_to_name(E)); ++Errors; }
void RomBrowserUI_SetErrorText(const char *D) { snprintf(ErrorText, sizeof(ErrorText), "%s", D); ++Errors; }
int StateSaveBranch_Create(const char *S, const char *R, size_t N, char *O, size_t Z) { (void)S; (void)R; (void)N; (void)O; (void)Z; assert(false); return -1; }
esp_err_t RomBrowser_CloseMenu(void) { return ESP_OK; }

static void Put(const char *Name, const void *d, size_t n) {
    char p[160]; snprintf(p, sizeof(p), "%s/%s", CartDir, Name);
    FILE *f = fopen(p, "wb"); assert(f && fwrite(d, 1, n, f) == n && !fclose(f)); WantCrc = StateFile_Crc32(0, d, n);
}
static long FileSize(const char *p) { char b[512]; struct stat s; return stat(Real(p, b), &s) ? -1 : (long)s.st_size; }
/* Pick the game in the menu; follow the core switches as the start-up does. */
static esp_err_t Launch(const char *Path) {
    esp_err_t Result = RunLoad(Path);
    for (int i = 0; i < 3 && Result == ESP_ERR_TIMEOUT; ++i) Result = RunLoad(Pending);
    return Result;
}
static void Poll(unsigned ms) { for (unsigned t = 0; t < ms; t += 250) { Ticks += pdMS_TO_TICKS(250); (void)NgpSaveCheck(); assert(!Mounted && !Bulk); } }

static uint8_t Rom[0x400000], Want[0x400000], Bios[65536];

static void CheckNgp(void) { assert(!memcmp(Psram + kRomBase, Want, sizeof(Want)) && !memcmp(Psram + 0x420000, Bios, 65536)); }

static void NgpGame(uint32_t Size, uint32_t Flash) {
    char Path[96], Name[64];
    snprintf(Name, sizeof(Name), "Game %lu.ngc", (unsigned long)Size); snprintf(Path, sizeof(Path), "/cart/%s", Name);
    char Save[128]; snprintf(Save, sizeof(Save), "/sdcard/CHROMAGIC/CART/Game %lu.SAV", (unsigned long)Size);
    Core = kCoreSystem_GB; CartReadable = true;
    memset(Psram, 0x77, sizeof(Psram)); memset(Want, 0xff, sizeof(Want)); memcpy(Want, Rom, Size);
    memset(Want + Flash, 0x77, sizeof(Want) - Flash);
    for (uint32_t A = Flash; A < sizeof(Want); A += 1024) if (Hazard(kRomBase + A)) memset(Want + A, 0xa5, 1024);
    Put(Name, Rom, Size);
    /* From the menu in the GB core. */
    assert(Launch(Path) == ESP_OK && Active && Started && Core == kCoreSystem_NGP);
    CheckNgp();
    uint8_t Block[1024]; (void)NgpRom_LaunchBlock(&ActiveInfo.NgpRom, Block); assert(!memcmp(Psram + 0x430000, Block, 1024));
    assert(FileSize(Save) < 0);
    /* A save, also in a piece the self-test overwrites and past the end of the file: only those pieces are kept. */
    GameWrite(Flash - 0x4000, 0x12); GameWrite(0x60001, 0x34); GameWrite(0x400, 0x56);
    Poll(1500); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(!NgpPendingBlocks && FileSize(Save) == 8 + 3 * (8 + 1024));
    /* A second one keeps the first. */
    GameWrite(0x60000, 0x35); Poll(1500); memcpy(Want, Psram + kRomBase, sizeof(Want)); assert(FileSize(Save) == 8 + 3 * (8 + 1024));
    /* Leaving right after a write, then picked again in this core: back through the GB core. */
    GameWrite(0x10000, 0x66); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(VirtualCart_Stop() == ESP_OK && FileSize(Save) == 8 + 4 * (8 + 1024));
    memset(Psram, 0x77, sizeof(Psram));
    assert(Launch(Path) == ESP_OK && Core == kCoreSystem_NGP); CheckNgp();
    /* The same without leaving first. */
    GameWrite(0x10001, 0x67); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(Launch(Path) == ESP_OK); CheckNgp();
    /* The stage file lost: the save grows to whole blocks and still has every byte. */
    CardUnlink(kNgpStagePath); GameWrite(0x10002, 0x68); Poll(1500); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(!NgpPendingBlocks && FileSize(Save) > 3 * 0x10000);
    assert(Launch(Path) == ESP_OK); CheckNgp();
    assert(VirtualCart_Stop() == ESP_OK); CardUnlink(Save);
}

static void AtariGame(const char *Name, uint32_t Size) {
    char Path[96]; snprintf(Path, sizeof(Path), "/cart/%s", Name);
    Core = kCoreSystem_GB; CartReadable = true; memset(Psram, 0x77, sizeof(Psram));
    Put(Name, Rom, Size);
    AtariRomInfo_t Info; char b[512]; FILE *f = fopen(Real(Path, b), "rb");
    assert(AtariRom_Inspect(f, Path, true, &Info) == ESP_OK); fclose(f);
    uint8_t Block[kAtariInfoSize]; AtariRom_InfoBlock(&Info, Block);
    assert(Launch(Path) == ESP_OK && Active && Core == kCoreSystem_Atari);
    /* The info block of the whole file, though this core saw only its start. */
    assert(!memcmp(Psram + kRomBase, Block, sizeof(Block)) && !memcmp(Psram + kRomBase + 0x1000, Rom, Size));
    if (Info.System == kAtariSystem5200) assert(!memcmp(Psram + kRomBase + 0x800, kAtari5200Bios, 2048));
    assert(ActiveInfo.RomSize == Size && GGRomCrc == WantCrc);
    assert(VirtualCart_Stop() == ESP_OK);
}

/* PICO-8, with its BIOS on the cartridge, the card or both. */
static uint8_t P8Bios[kPico8BiosBytes];
static void Pico8Head(uint8_t *p, uint32_t n) {
    memset(p, 0, 256); memcpy(p + 4, "P8X1", 4); p[9] = 1; for (int i = 0; i < 4; ++i) p[12 + i] = (uint8_t)((n - 256) >> (8 * i));
    strcpy((char *)p + 16, "P8V11.3.0 e8c2d88 2026-12-15");
}
static void Pico8Check(const uint8_t *g, uint32_t n) {
    assert(!memcmp(Psram + kRomBase, P8Bios, sizeof(P8Bios)) && !memcmp(Psram + kRomBase + kPico8FileAddress, g, n));
    assert(!memcmp(Psram + 0xfff0, "P8M1", 4) && Pico8Rom_Le32(Psram + 0xfff4) == n);
}
static void Pico8Game(const char *Name, uint32_t Size) {
    char Path[96], Save[128], b[512]; snprintf(Path, sizeof(Path), "/cart/%s.p8c", Name); snprintf(Save, sizeof(Save), "/sdcard/CHROMAGIC/CART/%s.SAV", Name);
    static uint8_t g[0x400000]; memcpy(g, Rom + 77, Size - 77); Pico8Head(g, Size);
    Core = kCoreSystem_GB; CartReadable = true; memset(Psram, 0x77, sizeof(Psram)); snprintf(b, sizeof(b), "%s.p8c", Name); Put(b, g, Size);
    assert(Launch(Path) == ESP_OK && Active && Started && Core == kCoreSystem_Pico8 && !KeptCount); Pico8Check(g, Size);
    assert(FileSize(Save) < 0 && ActiveInfo.RomSize == Size && GGRomCrc == WantCrc);
    for (int i = 0; i < 512; ++i) assert(!Psram[0xfc00 + i]);
    /* The game saves; it is kept without the cartridge, and there after leaving and picking it again. */
    memcpy(Pico8Save, "P8D1\4\0\0\0test", 12); Pico8Save[256] = 42; Pico8Dirty = true;
    for (unsigned t = 0; t < 8000; t += 250) { Ticks += pdMS_TO_TICKS(250); (void)Pico8SaveCheck(); assert(!Mounted && !Bulk); }
    assert(!Pico8Dirty && FileSize(Save) == 512);
    Pico8Save[256] = 43; Pico8Dirty = true; assert(VirtualCart_Stop() == ESP_OK && FileSize(Save) == 512);
    memset(Psram, 0x77, sizeof(Psram)); memset(Pico8Save, 0, 512);
    assert(Launch(Path) == ESP_OK && Core == kCoreSystem_Pico8 && Pico8Save[256] == 43); Pico8Check(g, Size);
    /* From the running game: once more through the GB core. */
    Pico8Save[256] = 44; Pico8Dirty = true; memset(Psram + kRomBase, 0x55, 0x5a0000);
    assert(Launch(Path) == ESP_OK && Pico8Save[256] == 44); Pico8Check(g, Size);
    /* A stage file that is lost or another game's is not used. */
    assert(VirtualCart_Stop() == ESP_OK); Core = kCoreSystem_GB; CartReadable = true;
    assert(RunLoad(Path) == ESP_ERR_TIMEOUT && FileSize(kPico8StagePath) > 0); assert(!CardUnlink(kPico8StagePath));
    assert(RunLoad(Path) != ESP_OK && !Active); CardUnlink(Save);
}
static void Pico8Games(void) {
    char p[160]; const char Name[] = "[BIOS] PICO-8.p8c";
    for (size_t i = 0; i < sizeof(P8Bios); ++i) P8Bios[i] = (uint8_t)(i * 7 + (i >> 11));
    memset(P8Bios + 16, 0, 32); strcpy((char *)P8Bios + 16, "P8V11.3.0 e8c2d88 2026-12-15"); Pico8BiosCrc = StateFile_Crc32(0, P8Bios, sizeof(P8Bios));
    static uint8_t g[5000]; Pico8Head(g, sizeof(g)); Core = kCoreSystem_GB; CartReadable = true; Put("Alone.p8c", g, sizeof(g));
    assert(RunLoad("/cart/Alone.p8c") == ESP_ERR_NOT_FOUND && strstr(ErrorText, "NO PICO8.ROM") && !Active);
    Put(Name, P8Bios, sizeof(P8Bios));
    Pico8Game("Tiny", 76317); Pico8Game("Middle", 1110684); Pico8Game("Large", 2711438); Pico8Game("Limit", 0x400000);
    /* The card's BIOS: of another version the cartridge's is used, the right one also alone. */
    snprintf(p, sizeof(p), "%s/CHROMAGIC/BIOS", Card); assert(!mkdir(p, 0700)); snprintf(p, sizeof(p), "%s/CHROMAGIC/BIOS/pico8.rom", Card);
    FILE *f = fopen(p, "wb"); P8Bios[20] ^= 1; assert(f && fwrite(P8Bios, 1, sizeof(P8Bios), f) == sizeof(P8Bios) && !fclose(f)); P8Bios[20] ^= 1;
    Pico8Game("Both", 300000);
    f = fopen(p, "wb"); assert(f && fwrite(P8Bios, 1, sizeof(P8Bios), f) == sizeof(P8Bios) && !fclose(f)); assert(!CardUnlink("/cart/[BIOS] PICO-8.p8c"));
    Pico8Game("Card", 300000);
    /* Damage: the BIOS, the game, a game for another version. */
    f = fopen(p, "r+b"); assert(f && !fseek(f, 900000, SEEK_SET) && fputc(P8Bios[900000] ^ 1, f) != EOF && !fclose(f));
    Core = kCoreSystem_GB; CartReadable = true; Put("Bad.p8c", g, sizeof(g));
    assert(RunLoad("/cart/Bad.p8c") == ESP_ERR_INVALID_CRC && strstr(ErrorText, "DAMAGED") && Core == kCoreSystem_GB && FileSize(kPico8StagePath) < 0);
    f = fopen(p, "wb"); assert(f && fwrite(P8Bios, 1, sizeof(P8Bios), f) == sizeof(P8Bios) && !fclose(f)); WantCrc ^= 1;
    assert(RunLoad("/cart/Bad.p8c") == ESP_ERR_INVALID_CRC && Core == kCoreSystem_GB);
    g[20] = '9'; Put("Old.p8c", g, sizeof(g)); assert(RunLoad("/cart/Old.p8c") == ESP_ERR_INVALID_VERSION && strstr(ErrorText, "ANOTHER VERSION") && Core == kCoreSystem_GB);
}

int main(void) {
    strcpy(Card, "/tmp/cart-switch-XXXXXX"); assert(mkdtemp(Card));
    char d[128]; snprintf(d, sizeof(d), "%s/CHROMAGIC", Card); assert(!mkdir(d, 0700));
    snprintf(CartDir, sizeof(CartDir), "%s/cart", Card); assert(!mkdir(CartDir, 0700));
    uint32_t x = 1;
    for (size_t i = 0; i < sizeof(Rom); ++i) { x = x * 1664525u + 1013904223u; Rom[i] = (uint8_t)(x >> 24); }

    /* Headerless and headered 7800, and 5200, of the sizes that need a look inside the file. */
    AtariGame("Plain (Europe).a78", 0x8000); AtariGame("Big.a78", 0x20000); AtariGame("Large.a78", 0x100000);
    Rom[0x1DFFC] = 0; Rom[0x1DFFD] = 0xf0; Rom[0x1FFFC] = Rom[0x1FFFD] = 0; AtariGame("Bank.a78", 0x20000);
    AtariGame("Sixteen.a52", 0x4000); AtariGame("Forty.a52", 40960); AtariGame("Super.a52", 0x80000);
    memcpy(Rom, "\3ATARI7800", 10); Rom[53] = 0; Rom[54] = 1; Rom[57] = 0; Rom[64] = 0; AtariGame("Headed.a78", 0x20080);

    memcpy(Rom, "COPYRIGHT BY SNK CORPORATION\0\1\x20\0\0\0\0\0MODEL GAME  ", 48);
    for (size_t i = 0; i < sizeof(Bios); ++i) Bios[i] = (uint8_t)(i * 13 + (i >> 8));
    for (int i = 0; i < 32; i += 4) { Bios[0xff00 + i + 2] = 0xff; Bios[0xff00 + i + 3] = 0; }
    /* No BIOS on the cartridge or the card. */
    Core = kCoreSystem_GB; CartReadable = true; Put("None.ngp", Rom, 0x80000);
    assert(RunLoad("/cart/None.ngp") == ESP_ERR_NOT_FOUND && strstr(ErrorText, "NO COLOR BIOS"));
    Put("[BIOS] Neo Geo Pocket Color.ngc", Bios, sizeof(Bios));
    NgpGame(0x80000, 0x80000); NgpGame(0x100000, 0x100000); NgpGame(0x180000 - 5, 0x200000); NgpGame(0x200000, 0x200000); NgpGame(0x400000, 0x400000);
    /* A cartridge read that went wrong is caught before the switch. */
    Core = kCoreSystem_GB; CartReadable = true; Put("Bad.ngc", Rom, 0x80000); WantCrc ^= 1;
    assert(RunLoad("/cart/Bad.ngc") == ESP_ERR_INVALID_CRC && Core == kCoreSystem_GB && !Active);
    Pico8Games();
    snprintf(d, sizeof(d), "rm -rf '%s'", Card); assert(!system(d));
    puts("PASS: Neo Geo Pocket, PICO-8 and Atari cartridge games across the core switch, saves without the cartridge");
}
