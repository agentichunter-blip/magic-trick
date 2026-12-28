/* Neo Geo Pocket games end to end in the real loader and save code, against a model of the
 * core: PSRAM, the per-64 KiB "written" flags (cleared by reading a block's first 1 KiB)
 * and the read-back buffer. */
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ngp_rom.h"
static uint32_t MonoCrc;
#undef NGP_MONO_BIOS_CRC
#define NGP_MONO_BIOS_CRC MonoCrc
static char Card[64];   /* stands in for /sdcard */
static const char *OnCard(const char *p, char Out[512]) { if (strncmp(p, "/sdcard", 7)) return p; snprintf(Out, 512, "%s%s", Card, p + 7); return Out; }
static bool FailCreate;
static unsigned OpenFiles;
static FILE *CardOpen(const char *p, const char *m) { char b[512]; if (FailCreate && *m == 'w') return NULL; assert(OpenFiles < 2); /* sd_card.c kMaxOpenFiles */ FILE *f = fopen(OnCard(p, b), m); OpenFiles += f != NULL; return f; }
static int CardClose(FILE *f) { assert(OpenFiles); --OpenFiles; return fclose(f); }
static DIR *CardDir(const char *p) { char b[512]; return opendir(OnCard(p, b)); }
#define fclose CardClose
#define fopen CardOpen
#define opendir CardDir
#include "../../main/virtual_cart.c"
#undef fclose
#undef fopen
#undef opendir

static uint8_t Psram[0x800000], Snap[1024];
static uint64_t Dirty;
static uint16_t SnapSequence;
static bool Mounted, Bulk, Started, Quiesced;
static unsigned Switches, Writes, Prepares, Mounts, Errors, Remembered;
static char ErrorText[64];
static uint32_t WriteDuringCopy;      /* the game writes here after the n-th read-back */
static unsigned ReadsLeft;
static TickType_t Ticks;

static void GameWrite(uint32_t o, uint8_t v) { Psram[kRomBase + o] = v; Dirty |= 1ull << (o >> 16); }

bool CoreSwitch_IsSupported(void) { return true; }
bool CoreSwitch_IsTarget(bool GG) { (void)GG; return false; }
bool CoreSwitch_IsCore(CoreSystem_t S) { return S == kCoreSystem_NGP; }
CoreSystem_t CoreSwitch_SystemForPath(const char *P) { return NgpRom_IsPath(P) ? kCoreSystem_NGP : kCoreSystem_GB; }
esp_err_t CoreSwitch_Request(const char *P) { assert(P && !Mounted && !Bulk && !Active && !Started); ++Switches; return ESP_ERR_TIMEOUT; }
esp_err_t CoreSwitch_RequestVia(const char *P, CoreSystem_t T) { (void)P; (void)T; assert(false); return ESP_FAIL; }
esp_err_t GGCheats_Install(const CheatPlan_t *P) { (void)P; assert(false); return ESP_FAIL; }
esp_err_t GBCheats_Install(const CheatPlan_t *P) { (void)P; assert(false); return ESP_FAIL; }
esp_err_t Cheats_Prepare(const char *P, FILE *R, CheatPlan_t *C) { assert(P && R); *C = (CheatPlan_t){0}; return ESP_OK; }
esp_err_t RecentGames_Remember(const char *P) { assert(P && Active && !Mounted && !Bulk); return ESP_OK; }
esp_err_t LastGame_Remember(const char *P) { assert(P && Active && !Mounted && !Bulk); ++Remembered; return ESP_OK; }
void PwrMgr_InhibitSleep(void) {}
void PwrMgr_AllowSleep(void) {}
TickType_t xTaskGetTickCount(void) { return Ticks; }
void vTaskDelay(TickType_t T) { Ticks += T; }
static sdmmc_card_t TheCard;
static bool NoCard;
esp_err_t SDCard_Mount(sdmmc_card_t **Out) { assert(!Mounted); if (NoCard) return ESP_FAIL; Mounted = true; ++Mounts; *Out = &TheCard; return ESP_OK; }
esp_err_t SDCard_Unmount(sdmmc_card_t *V) { assert(Mounted && V == &TheCard && !OpenFiles); Mounted = false; return ESP_OK; }
bool SDCard_IsVirtual(void) { return false; }
void SDCard_TuneWrite(FILE *f) { (void)f; }
esp_err_t CartBulk_Begin(void) { assert(Mounted && !Bulk); Bulk = true; return ESP_OK; }
void CartBulk_End(void) { assert(Bulk); Bulk = false; }
esp_err_t CartBulk_WritePSRAMBlock(uint32_t A, const uint8_t *D) {
    assert(Bulk && !Started && A + 1024 <= sizeof(Psram) && !(A & 1023)); memcpy(Psram + A, D, 1024); ++Writes; return ESP_OK;
}
esp_err_t CartBulk_ReadVirtualBlock(uint16_t Sequence, uint8_t *D) {
    assert(Bulk && Sequence == SnapSequence); memcpy(D, Snap, 1024);
    if (ReadsLeft && !--ReadsLeft) GameWrite(WriteDuringCopy, 0x3c);
    return ESP_OK;
}
esp_err_t CartLink_VirtualCommand(uint8_t C, uint16_t Config, uint8_t High, CartLinkResponse_t *Out) {
    memset(Out, 0, sizeof(*Out)); Out->Count = 4;
    uint32_t r = 0;
    if (C == kVirtualCommandPrepare) { ++Prepares; Started = Quiesced = false; Dirty = 0; }
    if (C == kVirtualCommandStop) { Started = Quiesced = false; Dirty = 0; }
    if (C == kVirtualCommandStart) { assert(Prepares); Started = true; }
    if (C == 8) Quiesced = true;
    if (C == 9) Quiesced = false;
    if (C == kVirtualCommandStateBlock) {
        assert(Started && !(High & 0x80) && (Config & 0x7ff));
        const uint32_t Piece = (uint32_t)(Config >> 11) << 7 | High;
        assert(Piece < 4096);
        if (!(Piece & 63)) Dirty &= ~(1ull << (Piece >> 6));
        memcpy(Snap, Psram + kRomBase + Piece * 1024, 1024); SnapSequence = Config;
    }
    if (C == 12) r = 0x53530000u | (Dirty ? 0x20u : 0) | 0x40u;
    else if (C == 18) r = (uint32_t)Dirty;
    else if (C == 19) r = (uint32_t)(Dirty >> 32);
    else r = 0x50010000u | (Started ? 0x403bu | (Quiesced ? 0x200u : 0) : 0x0018u);
    for (int i = 0; i < 4; ++i) Out->Data[i] = (uint8_t)(r >> (8 * i));
    return ESP_OK;
}
void RomBrowserUI_SetProgress(uint32_t V, uint32_t T) { assert(V <= T); }
bool RomBrowserUI_SetComplete(void) { return true; }
void RomBrowserUI_SetError(esp_err_t E) { snprintf(ErrorText, sizeof(ErrorText), "%s", esp_err_to_name(E)); ++Errors; }
void RomBrowserUI_SetErrorText(const char *D) { snprintf(ErrorText, sizeof(ErrorText), "%s", D); ++Errors; }
/* Only reached with a state to load, which this core never has. */
int StateSaveBranch_Create(const char *S, const char *R, size_t N, char *O, size_t Z) { (void)S; (void)R; (void)N; (void)O; (void)Z; assert(false); return -1; }
esp_err_t RomBrowser_CloseMenu(void) { return ESP_OK; }

static uint8_t Rom[0x280000], Bios[65536], Want[0x400000];
static char Game[128], Save[128], BiosPath[128];
static void Put(const char *p, const void *d, size_t n) { FILE *f = fopen(p, "wb"); assert(f && fwrite(d, 1, n, f) == n && !fclose(f)); }
static bool Exists(const char *p) { return !access(p, F_OK); }
static uint32_t FileCrc(const char *p) { FILE *f = fopen(p, "rb"); assert(f); static uint8_t b[1 << 20]; size_t n = fread(b, 1, sizeof(b), f); fclose(f); return StateFile_Crc32(0, b, n); }
static void Poll(unsigned ms) { for (unsigned t = 0; t < ms; t += 250) { Ticks += pdMS_TO_TICKS(250); (void)NgpSaveCheck(); assert(!Mounted && !Bulk); } }
static void CheckCart(void) { assert(!memcmp(Psram + kRomBase, Want, sizeof(Want))); }

int main(void) {
    strcpy(Card, "/tmp/ngp-load-XXXXXX"); assert(mkdtemp(Card));
    char d[128];
    static const char *const Dirs[] = {"/CHROMAGIC", "/CHROMAGIC/BIOS", "/CHROMAGIC/BACKUPS", "/CHROMAGIC/BACKUPS/NGP"};
    for (int i = 0; i < 4; ++i) { snprintf(d, sizeof(d), "%s%s", Card, Dirs[i]); assert(!mkdir(d, 0700)); }
    snprintf(Game, sizeof(Game), "%s/CHROMAGIC/BACKUPS/NGP/Game.ngc", Card);
    snprintf(Save, sizeof(Save), "%s/CHROMAGIC/BACKUPS/NGP/Game.SAV", Card);
    for (size_t i = 0; i < sizeof(Rom); ++i) Rom[i] = (uint8_t)(i * 7 + (i >> 9));
    memcpy(Rom, "COPYRIGHT BY SNK CORPORATION\0\1\x20\0\0\0\0\0MODEL GAME  ", 48);
    Put(Game, Rom, sizeof(Rom));
    memset(Want, 0xff, sizeof(Want)); memcpy(Want, Rom, sizeof(Rom));
    for (size_t i = 0; i < sizeof(Bios); ++i) Bios[i] = (uint8_t)(i * 13 + (i >> 8));
    for (int i = 0; i < 32; i += 4) { Bios[0xff00 + i + 2] = 0xff; Bios[0xff00 + i + 3] = 0; }

    /* No BIOS, one of the wrong size, the black-and-white console's: refused with a message, core untouched. */
    assert(RunLoad(Game) == ESP_ERR_NOT_FOUND && !Prepares && !Writes && strstr(ErrorText, "CHROMAGIC/BIOS"));
    snprintf(BiosPath, sizeof(BiosPath), "%s/CHROMAGIC/BIOS/ngpcbios.rom", Card);
    Put(BiosPath, Bios, 65535); assert(RunLoad(Game) == ESP_ERR_NOT_FOUND && !Prepares);
    Put(BiosPath, Bios, 65536); MonoCrc = StateFile_Crc32(0, Bios, sizeof(Bios));
    assert(RunLoad(Game) == ESP_ERR_NOT_SUPPORTED && !Prepares && strstr(ErrorText, "NOT THE B/W")); MonoCrc = 0;
    /* Any name works in the BIOS folder. */
    unlink(BiosPath); snprintf(BiosPath, sizeof(BiosPath), "%s/CHROMAGIC/BIOS/my dump.bin", Card); Put(BiosPath, Bios, 65536);

    /* A plain launch: cartridge, erased tail, BIOS, launch block; no save file appears. */
    assert(RunLoad(Game) == ESP_OK && Active && Started && Remembered == 1);
    CheckCart(); assert(!memcmp(Psram + 0x420000, Bios, 65536));
    uint8_t Block[1024]; NgpRomInfo_t Info = ActiveInfo.NgpRom; (void)NgpRom_LaunchBlock(&Info, Block);
    assert(!memcmp(Psram + 0x430000, Block, 1024) && !strcmp(Info.Title, "MODEL GAME") && Info.FlashBytes == 0x400000);
    unsigned m = Mounts; Poll(5000); assert(Mounts == m && !Exists(Save));   /* the card is left alone */
    bool Supported = true, Uncertain; uint8_t Mask; uint32_t Session;
    assert(VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && !Supported);
    assert(VirtualCart_StateCaptureSlot(false, 1, 0) != ESP_OK && Active && Started && !Quiesced);

    /* The game saves in both chips: written once it has been quiet for a moment, then not again. */
    for (unsigned i = 0; i < 5; ++i) { GameWrite(0x1f0000 + i * 700, (uint8_t)(0x80 + i)); GameWrite(0x3f8001, 0x42); Poll(250); assert(!Exists(Save)); }
    memcpy(Want, Psram + kRomBase, sizeof(Want));
    m = Mounts; Poll(1500); assert(Exists(Save) && Mounts == m + 1 && !NgpPendingBlocks && !Dirty);
    Poll(3000); assert(Mounts == m + 1);
    /* A game that never stops writing is still saved within about ten seconds. */
    uint32_t Before = FileCrc(Save);
    for (unsigned i = 0; i < 48; ++i) { GameWrite(0x1f0000, (uint8_t)i); Poll(250); }
    assert(FileCrc(Save) != Before);
    GameWrite(0x1f0000, 0x99); Poll(1500); memcpy(Want, Psram + kRomBase, sizeof(Want));

    /* A write into a block while it is copied: that copy is dropped, the next one has it. */
    Before = FileCrc(Save); GameWrite(0x1f4000, 0x55); WriteDuringCopy = 0x1f0002; ReadsLeft = 70; Poll(1000);
    assert(!ReadsLeft && FileCrc(Save) == Before && NgpPendingBlocks);
    Poll(2500); assert(FileCrc(Save) != Before && !NgpPendingBlocks && !Dirty); memcpy(Want, Psram + kRomBase, sizeof(Want));

    /* Card out or full: the old file stays, and it is saved when the card works again. */
    Before = FileCrc(Save); GameWrite(0x1f0005, 0x77); NoCard = true; Poll(8000); NoCard = false; FailCreate = true; Poll(8000);
    assert(FileCrc(Save) == Before && NgpPendingBlocks); FailCreate = false; Poll(8000);
    assert(FileCrc(Save) != Before && !NgpPendingBlocks); memcpy(Want, Psram + kRomBase, sizeof(Want));

    /* Leaving right after a write saves at once. */
    GameWrite(0x2a0000, 0x66); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(VirtualCart_Stop() == ESP_OK && !Active && !Mounted && !Bulk);
    /* The next launch has every saved byte, also in the block saved last time but not written this time. */
    memset(Psram, 0, sizeof(Psram)); assert(RunLoad(Game) == ESP_OK); CheckCart();
    GameWrite(0x000500, 0x21); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(RunLoad(Game) == ESP_OK); CheckCart();   /* relaunch without leaving first */
    char Tmp[140]; snprintf(Tmp, sizeof(Tmp), "%s.tmp", Save); assert(!Exists(Tmp)); snprintf(Tmp, sizeof(Tmp), "%s.old", Save); assert(!Exists(Tmp));
    assert(VirtualCart_Stop() == ESP_OK);

    /* A Game Boy game picked while this one runs: its save is written before the core switch. */
    char Gb[140]; snprintf(Gb, sizeof(Gb), "%s/CHROMAGIC/BACKUPS/Other.gb", Card);
    static uint8_t GbRom[32768]; memcpy(GbRom + 0x104, NintendoLogo, sizeof(NintendoLogo));
    for (unsigned i = 0x134; i <= 0x14c; ++i) GbRom[0x14d] = (uint8_t)(GbRom[0x14d] - GbRom[i] - 1);
    Put(Gb, GbRom, sizeof(GbRom)); assert(RunLoad(Game) == ESP_OK); GameWrite(0x000600, 0x31); memcpy(Want, Psram + kRomBase, sizeof(Want));
    assert(RunLoad(Gb) == ESP_ERR_TIMEOUT && Switches == 1 && !Active); unlink(Gb);
    memset(Psram, 0, sizeof(Psram)); assert(RunLoad(Game) == ESP_OK); CheckCart(); assert(VirtualCart_Stop() == ESP_OK);

    /* Power lost between the two renames of the last save: the previous file is used. */
    assert(!rename(Save, Tmp)); memset(Psram, 0, sizeof(Psram)); assert(RunLoad(Game) == ESP_OK); CheckCart(); assert(Exists(Save) && !Exists(Tmp));
    assert(VirtualCart_Stop() == ESP_OK);

    /* A damaged save stops the launch with a message and is not written over. */
    FILE *f = fopen(Save, "r+b"); assert(f && fputc(0, f) == 0 && !fclose(f)); Before = FileCrc(Save);
    assert(RunLoad(Game) == ESP_ERR_INVALID_RESPONSE && !Active && !Started && strstr(ErrorText, "SAVE FILE") && FileCrc(Save) == Before);

    /* Not a Neo Geo Pocket game (a BIOS renamed .ngc). */
    unsigned p = Prepares; Put(Game, Bios, 65536); assert(RunLoad(Game) == ESP_ERR_INVALID_RESPONSE && Prepares == p && strstr(ErrorText, "NOT A NEO GEO"));
    unlink(Game); unlink(Save); unlink(BiosPath);
    for (int i = 3; i >= 0; --i) { snprintf(d, sizeof(d), "%s%s", Card, Dirs[i]); assert(!rmdir(d)); } assert(!rmdir(Card));
    puts("PASS: Neo Geo Pocket launch, BIOS messages, autosave, leave, relaunch, write during copy, card failure, damaged save");
}
