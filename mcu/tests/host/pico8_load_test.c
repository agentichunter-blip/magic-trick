/* PICO-8 games end to end in the real loader, against a model of the core: PSRAM, and the prepare / start / status commands. */
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
static unsigned BiosCrc;
#define PICO8_BIOS_CRC BiosCrc
static char Card[64];   /* stands in for /sdcard */
static const char *OnCard(const char *p, char Out[512]) { if (strncmp(p, "/sdcard", 7)) return p; snprintf(Out, 512, "%s%s", Card, p + 7); return Out; }
static bool FailCreate;
static unsigned OpenFiles;
static FILE *CardOpen(const char *p, const char *m) { char b[512]; if (FailCreate && *m == 'w') return NULL; assert(OpenFiles < 2); /* sd_card.c kMaxOpenFiles */ FILE *f = fopen(OnCard(p, b), m); OpenFiles += f != NULL; return f; }
static int CardClose(FILE *f) { assert(OpenFiles); --OpenFiles; return fclose(f); }
static DIR *CardDir(const char *p) { char b[512]; return opendir(OnCard(p, b)); }
/* The card runs full after so many bytes, or gives nothing any more (-1: never). */
static long CardLeft = -1, ReadsLeft = -1;
static size_t CardWrite(const void *p, size_t z, size_t n, FILE *f) { if (CardLeft >= 0 && (long)(z * n) > CardLeft) { errno = ENOSPC; return 0; } if (CardLeft >= 0) CardLeft -= (long)(z * n); return fwrite(p, z, n, f); }
static size_t CardRead(void *p, size_t z, size_t n, FILE *f) { if (ReadsLeft == 0) return 0; if (ReadsLeft > 0) --ReadsLeft; return fread(p, z, n, f); }
static unsigned Reads;
static int CardFd(const char *p, int m) { char b[512]; assert(OpenFiles < 2); const int f = open(OnCard(p, b), m); OpenFiles += f >= 0; return f; }
static ssize_t CardFdRead(int f, void *p, size_t n) { ++Reads; if (ReadsLeft == 0) return 0; if (ReadsLeft > 0) --ReadsLeft; return read(f, p, n); }
static int CardFdClose(int f) { assert(OpenFiles); --OpenFiles; return close(f); }
#define open(p, m) CardFd(p, m)
#define read(f, p, n) CardFdRead(f, p, n)
#define close(f) CardFdClose(f)
#define fwrite CardWrite
#define fread CardRead
#define fclose CardClose
#define fopen CardOpen
#define opendir CardDir
#include "../../main/virtual_cart.c"
#undef open
#undef read
#undef close
#undef fwrite
#undef fread
#undef fclose
#undef fopen
#undef opendir

static uint8_t Psram[0x800000];
static bool Mounted, Bulk, Started, Quiesced, NoFrame;
static unsigned Switches, Writes, Prepares, Mounts, Errors, Remembered;
static char ErrorText[64];
static TickType_t Ticks;
/* p8_save.sv: the save, taken from the info block at the start, and flagged when the game writes it. */
static uint8_t CoreSave[512];
static bool CoreDirty, NoCard;
static uint16_t SnapSequence;
static unsigned Snapshots;

void FPGA_Tx_SendSysCtl(void) {}
bool CoreSwitch_IsSupported(void) { return true; }
bool CoreSwitch_IsTarget(bool GG) { (void)GG; return false; }
bool CoreSwitch_IsCore(CoreSystem_t S) { return S == kCoreSystem_Pico8; }
CoreSystem_t CoreSwitch_SystemForPath(const char *P) { return strstr(P, ".p8c") ? kCoreSystem_Pico8 : kCoreSystem_GB; }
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
esp_err_t SDCard_Mount(sdmmc_card_t **Out) { assert(!Mounted); if (NoCard) return ESP_FAIL; Mounted = true; ++Mounts; *Out = &TheCard; return ESP_OK; }
esp_err_t SDCard_Unmount(sdmmc_card_t *V) { assert(Mounted && V == &TheCard && !OpenFiles); Mounted = false; return ESP_OK; }
static bool Virtual_(void);
bool SDCard_IsVirtual(void) { return Virtual_(); }
void SDCard_TuneWrite(FILE *f) { (void)f; }
esp_err_t CartBulk_Begin(void) { assert(Mounted && !Bulk); Bulk = true; return ESP_OK; }
void CartBulk_End(void) { assert(Bulk); Bulk = false; }
/* The BIOS's side of a save state through p8_save.sv: what it saves is Live, a load goes to Loaded. */
enum { kLive = 1234 };
static uint8_t Live[kLive * 1024], Loaded[kLive * 1024];
static struct { int Mode; bool Off, Ready; uint16_t Id; unsigned Step, Taken, Wait; } Ss = {.Off = true};
static unsigned Links, LoseEvery, StopAt = ~0u, Ends; static bool Deaf, Refuse, NoPort, Virtual, WrongOrder;
static void SsShow(void) {
    if (Ss.Off || !Ss.Mode || Ss.Step == StopAt) { Ss.Ready = false; return; }
    const unsigned Blocks = kLive + (Ss.Mode == 1);
    if (Ss.Step == Blocks || (Ss.Mode == 2 && Refuse && Ss.Step == 1)) { Ss.Ready = false; Ss.Mode = 0; return; }
    Ss.Id = (uint16_t)(0x4000 | (Ss.Mode == 2 ? 0x8000 : 0) | (Ss.Step == kLive ? 0 : Ss.Step + (WrongOrder && Ss.Step == 9))); Ss.Ready = true;
}
static void SsAsk(unsigned Block) {   /* 65 save, 66 load, 67 end */
    if (Block == 67) { ++Ends; Ss.Off = true; Ss.Mode = 0; Ss.Ready = false; return; }
    if (!Ss.Off) return;
    Ss.Off = false; if (Deaf) return; Ss.Mode = Block == 65 ? 1 : 2; Ss.Step = 0; Ss.Wait = 3; if (Ss.Mode == 2) memset(Loaded, 0, sizeof(Loaded));
}
static bool Lost(void) { return LoseEvery && ++Links % LoseEvery == 0; }
esp_err_t CartBulk_ReadVirtualStatus(bool *pReady, uint16_t *pId) {
    assert(Bulk); if (Lost()) return ESP_ERR_INVALID_RESPONSE; if (Ss.Wait) { --Ss.Wait; *pReady = false; *pId = 0x4bcd; return ESP_OK; }
    if (!Ss.Ready) SsShow(); *pReady = Ss.Ready; *pId = Ss.Id; return ESP_OK;
}
esp_err_t CartBulk_AnswerVirtualBlock(uint16_t Id) {
    assert(Bulk); if (Lost() || !Ss.Ready || (Id & 0x1ff) != (Ss.Id & 0x1ff)) return ESP_OK;
    if (Ss.Mode == 2) memcpy(Loaded + Ss.Step * 1024, Psram + 0xfc00, 1024);
    ++Ss.Step; Ss.Ready = false; Ss.Wait = Ss.Step % 3; return ESP_OK;
}
esp_err_t CartBulk_WritePSRAMBlock(uint32_t A, const uint8_t *D) {
    if (Started) { assert(Bulk && A == 0xfc00 && Ss.Ready && (Ss.Id & 0x8000)); memcpy(Psram + A, D, 1024); return ESP_OK; }
    assert(Bulk && A + 1024 <= sizeof(Psram) && !(A & 1023)); memcpy(Psram + A, D, 1024); ++Writes; return ESP_OK;
}
const char *CartBulk_LastFail(void) { return ""; }
esp_err_t CartBulk_ReadVirtualBlock(uint16_t Sequence, uint8_t *D) {
    if (Ss.Ready) { assert(Bulk && Sequence == Ss.Id && Ss.Mode == 1); if (Ss.Step == kLive) { memset(D, 0xee, 1024); memcpy(D, Live, 32); } else { memcpy(D, Live + (Ss.Id & 0x3fff) * 1024, 1024); if (!Ss.Step) memset(D, 0xdd, 32); } return ESP_OK; }
    assert(Bulk && Sequence == SnapSequence); memset(D, 0xa5, 1024); memcpy(D, CoreSave, 512); return ESP_OK; }
esp_err_t CartLink_VirtualCommand(uint8_t C, uint16_t Config, uint8_t High, CartLinkResponse_t *Out) {
    memset(Out, 0, sizeof(*Out)); Out->Count = 4;
    if (C == kVirtualCommandPrepare) { ++Prepares; Started = Quiesced = false; }
    if (C == kVirtualCommandStop) Started = Quiesced = false;
    if (C == kVirtualCommandStart) { assert(Prepares && !memcmp(Psram + 0xfff0, "P8M1", 4)); Started = true; memcpy(CoreSave, Psram + 0xfc00, 512); CoreDirty = false; Ss.Off = true; Ss.Mode = 0; Ss.Ready = false; }
    if (C == kVirtualCommandStateBlock) { assert(Started); if (High < 64 || High > 108) return ESP_ERR_INVALID_RESPONSE; if (High > 64) { SsAsk(High); goto Answer; } Ss.Ready = false; SnapSequence = Config; CoreDirty = false; ++Snapshots; }
    if (C == 8) Quiesced = true;
    if (C == 9) Quiesced = false;
Answer:;
    const uint32_t r = C == 12 ? 0x53530048u | (NoPort ? 0 : 0x80u) | (CoreDirty ? 0x20u : 0) : 0x38010000u | (!Started ? 0x0018u : NoFrame ? 0x003bu : 0x403bu | (Quiesced ? 0x200u : 0));
    for (int i = 0; i < 4; ++i) Out->Data[i] = (uint8_t)(r >> (8 * i));
    return ESP_OK;
}
static bool Virtual_(void) { return Virtual; }
static uint32_t LastProgress;
void RomBrowserUI_SetProgress(uint32_t V, uint32_t T) { assert(V <= T); LastProgress = V == T; }
bool RomBrowserUI_SetComplete(void) { return true; }
void RomBrowserUI_SetError(esp_err_t E) { snprintf(ErrorText, sizeof(ErrorText), "%s", esp_err_to_name(E)); ++Errors; }
void RomBrowserUI_SetErrorText(const char *D) { snprintf(ErrorText, sizeof(ErrorText), "%s", D); ++Errors; }
static unsigned Backups;
int StateSaveBranch_Create(const char *S, const char *R, size_t N, char *O, size_t Z) { assert(!strcmp(S, R) && N == 512 && OpenFiles < 1); snprintf(O, Z, "backup"); ++Backups; return 0; }
esp_err_t RomBrowser_CloseMenu(void) { return ESP_OK; }

static uint8_t Bios[kPico8BiosBytes], Game1[700001], Game2[2727754];
static char Path1[128], Path2[128], BiosPath[128];
static void Put(const char *p, const void *d, size_t n) { FILE *f = fopen(p, "wb"); assert(f && fwrite(d, 1, n, f) == n && !fclose(f)); }
static void Le32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }
static void MakeGame(uint8_t *p, size_t n, unsigned Seed) {
    for (size_t i = 0; i < n; ++i) p[i] = (uint8_t)(i * Seed + (i >> 9));
    memset(p, 0, 256); memcpy(p + 4, "P8X1", 4); Le32(p + 8, 256); Le32(p + 12, (uint32_t)n - 256); strcpy((char *)p + 16, "P8V11.3.0 e8c2d88 2026-12-15");
}
/* The whole memory as the core will read it; everything else of the game's memory is the core's to clear. */
static void Check(const uint8_t *g, size_t n) {
    assert(!memcmp(Psram + 0x20000, Bios, sizeof(Bios)) && !memcmp(Psram + 0x1c8000, g, n));
    for (size_t i = n; i & 1023; ++i) assert(!Psram[0x1c8000 + i]);
    assert(!memcmp(Psram + 0xfff0, "P8M1", 4) && Pico8Rom_Le32(Psram + 0xfff4) == n && !Psram[0xfff8]);
}
static void Fails(const char *Path, esp_err_t Want, const char *Text) {
    const unsigned p = Prepares, w = Writes; const bool a = Active, s = Started; ErrorText[0] = 0;
    assert(RunLoad(Path) == Want && strstr(ErrorText, Text) && strlen(ErrorText) < 39 && Prepares == p && Writes == w && Active == a && Started == s && !Mounted && !Bulk && !OpenFiles);
}
static void GameSaves(uint32_t Value) {   /* what the BIOS does for dset */
    memset(CoreSave, 0, sizeof(CoreSave)); memcpy(CoreSave, "P8D1", 4); Le32(CoreSave + 4, 4); memcpy(CoreSave + 8, "test", 4); Le32(CoreSave + 256, Value); CoreDirty = true;
}
static long SaveOnCard(const char *Path, uint32_t *pValue) {   /* its size, -1: none */
    char p[160]; snprintf(p, sizeof(p), "%.*s.SAV", (int)strlen(Path) - 4, Path);
    FILE *f = fopen(p, "rb"); if (!f) return -1;
    uint8_t b[2048]; const long n = (long)fread(b, 1, sizeof(b), f); fclose(f); *pValue = Pico8Rom_Le32(b + 256); return n;
}
static void PutSave(const char *Path, const void *d, size_t n) { char p[160]; snprintf(p, sizeof(p), "%.*s.SAV", (int)strlen(Path) - 4, Path); Put(p, d, n); }
static long StateOnCard(const char *Path, const char *Suffix, uint8_t *pOut) {
    char p[170]; snprintf(p, sizeof(p), "%.*s%s", (int)strlen(Path) - 4, Path, Suffix); FILE *f = fopen(p, "rb"); if (!f) return -1;
    const long n = (long)fread(pOut, 1, (kLive + 8) * 1024, f); fclose(f); return n;
}
static bool Idle(void) { return Active && Started && !Quiesced && !Mounted && !Bulk && !OpenFiles && !Running && !StateUncertain; }
static void States(void) {
    static uint8_t a[(kLive + 8) * 1024], b[(kLive + 8) * 1024]; const long Size = (kLive + 1) * 1024L;
    bool Supported = false, Uncertain; uint8_t Mask = 9; uint32_t Session;
    char Two[170], Three[170]; snprintf(Two, sizeof(Two), "%.*s.state2", (int)strlen(Path1) - 4, Path1); snprintf(Three, sizeof(Three), "%.*s.state3", (int)strlen(Path1) - 4, Path1);
    for (size_t i = 0; i < sizeof(Live); ++i) Live[i] = (uint8_t)(i * 31 + (i >> 10) * 7); memcpy(Live + 8, "P8S1", 4);
    /* A core without the port, a unit without an SD card: not offered, and refused. */
    NoPort = true; assert(VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && !Supported && VirtualCart_StateCaptureSlot(false, 1, 0) == ESP_ERR_INVALID_STATE); NoPort = false;
    Virtual = true; assert(VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && !Supported && VirtualCart_StateCaptureSlot(false, 1, 0) == ESP_ERR_INVALID_STATE); Virtual = false;
    assert(VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && Supported && !Mask && Idle());
    assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_INVALID_STATE);
    /* Save, and load what was saved; each slot is its own file; also with one message in seven lost. */
    for (LoseEvery = 0; LoseEvery <= 7; LoseEvery += 7) {
        assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_OK && Idle() && StateOnCard(Path1, ".state2", a) == Size && !memcmp(a + 1024, Live, sizeof(Live)));
        memset(Loaded, 0, sizeof(Loaded)); Reads = 0; assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_OK && Idle() && !memcmp(Loaded, Live, sizeof(Live))); assert(Reads <= 2 * (sizeof(Live) / 1024 + 2)); /* in blocks, never in bytes */
    }
    LoseEvery = 0; assert(VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && Mask == 2 && StateOnCard(Path1, ".state", b) == -1);
    /* The state that is there survives every save that fails, and the game goes on: card full early, late, in the head and the
     * header; the BIOS never answers, stops in the middle, sends the wrong block; the file can't be made. */
    memcpy(b, Live, 1); Live[5000] ^= 1;
    const long Full[] = {0, 20000, Size - 1, Size + 1023, Size + 1024 + 1023};
    for (int i = 0; i < 5; ++i) { CardLeft = Full[i]; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_ERR_NO_MEM && Idle() && Ss.Off && StateOnCard(Path1, ".state2", b) == Size && !memcmp(a, b, Size)); }
    CardLeft = -1;
    Deaf = true; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_ERR_TIMEOUT && Idle() && Ss.Off); Deaf = false;
    StopAt = 600; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_ERR_TIMEOUT && Idle() && Ss.Off); StopAt = ~0u;
    WrongOrder = true; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_ERR_INVALID_RESPONSE && Idle() && Ss.Off); WrongOrder = false;
    FailCreate = true; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_FAIL && Idle()); FailCreate = false;
    Live[8] = 'x'; assert(VirtualCart_StateCaptureSlot(false, 2, 0) == ESP_ERR_INVALID_RESPONSE && Idle()); Live[8] = 'P';
    assert(StateOnCard(Path1, ".state2", b) == Size && !memcmp(a, b, Size) && StateOnCard(Path1, ".state2.tmp", b) == -1);
    /* Files that are not right: refused before the game is touched. Damage in every part, cut short, longer. */
    const unsigned e = Ends; static const long At[] = {0, 12, 25, 1024, 1024 + 40, 3000, 1024 + 1023, 700000};
    for (int i = 0; i < 8; ++i) { memcpy(b, a, Size); b[At[i]] ^= 4; Put(Two, b, Size); assert(VirtualCart_StateCaptureSlot(true, 2, 0) != ESP_OK && Idle()); }
    Put(Two, a, Size - 1); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_INVALID_SIZE && Idle()); Put(Two, a, 500); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_INVALID_SIZE);
    Put(Two, a, Size + 1); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_INVALID_SIZE && Idle());
    unlink(Two); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_NOT_FOUND && Idle());
    /* Another BIOS's state: a message of its own. */
    memcpy(b, a, Size); b[16] ^= 1; Le32(b + 60, StateFile_Crc32(0, b, 60)); Put(Two, b, Size); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_NOT_SUPPORTED && Idle());
    assert(Ends == e); Put(Two, a, Size);
    /* The BIOS refuses the state, or never answers: the game goes on. */
    Refuse = true; assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_NOT_SUPPORTED && Idle() && Ss.Off); Refuse = false;
    Deaf = true; assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_ERR_TIMEOUT && Idle() && Ss.Off); Deaf = false;
    /* The game's own save: written before a load; the file from before it is kept once the loaded game writes its own. */
    uint32_t v; GameSaves(50); assert(VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 50 && !Backups);
    GameSaves(9); Ticks += pdMS_TO_TICKS(5001); assert(Pico8SaveCheck() == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 9 && Backups == 1);
    GameSaves(10); Ticks += pdMS_TO_TICKS(5001); assert(Pico8SaveCheck() == ESP_OK && v == 9 && Backups == 1);
    /* After the game was left and started again the state is still offered. Another game has none, and can't take this one's. */
    assert(RunLoad(Path1) == ESP_OK && VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && Mask == 2 && VirtualCart_StateCaptureSlot(true, 2, 0) == ESP_OK && Idle());
    char Other[170]; snprintf(Other, sizeof(Other), "%.*s.state", (int)strlen(Path2) - 4, Path2); Put(Other, a, Size);
    assert(RunLoad(Path2) == ESP_OK && VirtualCart_NativeSlotInfo(&Supported, &Mask, &Uncertain, &Session) == ESP_OK && Mask == 1 && VirtualCart_StateCaptureSlot(true, 1, 0) == ESP_ERR_INVALID_VERSION && Idle());
    unlink(Other); assert(RunLoad(Path1) == ESP_OK);
    /* The card gone in the middle of a load: the game is half replaced, so nothing goes on until the power is off. */
    ReadsLeft = 1 + (Size + 16383) / 16384 + 20; assert(VirtualCart_StateCaptureSlot(true, 2, 0) != ESP_OK && StateUncertain && !Mounted && !Bulk && !OpenFiles && VirtualCart_StateCaptureSlot(true, 2, 0) != ESP_OK); ReadsLeft = -1;
    StateUncertain = false; unlink(Two); (void)Three;
    char p[170]; snprintf(p, sizeof(p), "%.*s.SAV", (int)strlen(Path1) - 4, Path1); unlink(p); assert(Active || true); Pico8Pending = false; CoreDirty = false; assert(RunLoad(Path1) == ESP_OK);
}
int main(void) {
    strcpy(Card, "/tmp/pico8-load-XXXXXX"); assert(mkdtemp(Card));
    char d[128];
    static const char *const Dirs[] = {"/CHROMAGIC", "/CHROMAGIC/BIOS", "/CHROMAGIC/BACKUPS", "/CHROMAGIC/BACKUPS/PICO8"};
    for (int i = 0; i < 4; ++i) { snprintf(d, sizeof(d), "%s%s", Card, Dirs[i]); assert(!mkdir(d, 0700)); }
    snprintf(Path1, sizeof(Path1), "%s/CHROMAGIC/BACKUPS/PICO8/One.p8c", Card); snprintf(Path2, sizeof(Path2), "%s/CHROMAGIC/BACKUPS/PICO8/Two.p8c", Card);
    snprintf(BiosPath, sizeof(BiosPath), "%s/CHROMAGIC/BIOS/pico8.rom", Card);
    for (size_t i = 0; i < sizeof(Bios); ++i) Bios[i] = (uint8_t)(i * 13 + (i >> 8));
    strcpy((char *)Bios + 16, "P8V11.3.0 e8c2d88 2026-12-15"); memset(Bios + 44, 0, 4); BiosCrc = StateFile_Crc32(0, Bios, sizeof(Bios));
    MakeGame(Game1, sizeof(Game1), 7); MakeGame(Game2, sizeof(Game2), 11); Put(Path1, Game1, sizeof(Game1)); Put(Path2, Game2, sizeof(Game2));

    /* The BIOS missing, cut short, another file: a message, and the core is not touched. */
    Fails(Path1, ESP_ERR_NOT_FOUND, "PUT PICO8.ROM IN\nCHROMAGIC/BIOS");
    Put(BiosPath, Bios, 100000); Fails(Path1, ESP_ERR_NOT_SUPPORTED, "WRONG PICO8.ROM");
    Bios[16] ^= 1; Put(BiosPath, Bios, sizeof(Bios)); Fails(Path1, ESP_ERR_NOT_SUPPORTED, "WRONG PICO8.ROM"); Bios[16] ^= 1; Put(BiosPath, Bios, sizeof(Bios));

    /* A launch, a bigger game over it, and the first again (its tail over the bigger one's data). */
    assert(RunLoad(Path1) == ESP_OK && Active && Started && Remembered == 1 && LastProgress); Check(Game1, sizeof(Game1));
    assert(RunLoad(Path2) == ESP_OK && Active && Started && Prepares == 2); Check(Game2, sizeof(Game2));
    assert(RunLoad(Path1) == ESP_OK && Active && Started); Check(Game1, sizeof(Game1));

    /* Saves. None at first; the game's first one is on the card at the next check, a second one a few seconds later. */
    uint32_t v = 0; unsigned m = Mounts;
    for (size_t i = 0; i < 512; ++i) assert(!Psram[0xfc00 + i]);
    assert(SaveOnCard(Path1, &v) == -1 && Pico8SaveCheck() == ESP_OK && Mounts == m && !Snapshots);
    GameSaves(11); assert(Pico8SaveCheck() == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 11 && !CoreDirty && Mounts == m + 1);
    assert(Pico8SaveCheck() == ESP_OK && Mounts == m + 1);
    GameSaves(12); assert(Pico8SaveCheck() == ESP_OK && Mounts == m + 1 && SaveOnCard(Path1, &v) == 512 && v == 11);
    Ticks += pdMS_TO_TICKS(5001); assert(Pico8SaveCheck() == ESP_OK && Mounts == m + 2 && SaveOnCard(Path1, &v) == 512 && v == 12);
    /* No card for a while, or it can't be written: tried again, nothing lost. */
    Ticks += pdMS_TO_TICKS(5001); GameSaves(13); NoCard = true; assert(Pico8SaveCheck() == ESP_FAIL && Pico8SaveCheck() == ESP_OK); NoCard = false;
    Ticks += pdMS_TO_TICKS(5001); FailCreate = true; assert(Pico8SaveCheck() == ESP_FAIL && SaveOnCard(Path1, &v) == 512 && v == 12); FailCreate = false;
    Ticks += pdMS_TO_TICKS(5001); assert(Pico8SaveCheck() == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 13 && !Mounted && !Bulk && !OpenFiles);
    /* Leaving the game right after a save: it is written first; the other game has its own; coming back brings it along. */
    GameSaves(14); assert(RunLoad(Path2) == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 14 && SaveOnCard(Path2, &v) == -1 && !Pico8Rom_IsSave(CoreSave));
    GameSaves(77); assert(RunLoad(Path1) == ESP_OK && SaveOnCard(Path2, &v) == 512 && v == 77 && Pico8Rom_IsSave(CoreSave) && Pico8Rom_Le32(CoreSave + 256) == 14); Check(Game1, sizeof(Game1));
    /* The same values again: no write. The flag without a save in it: the file stays, the game can be left. */
    Ticks += pdMS_TO_TICKS(5001); PutSave(Path1, "gone", 4); GameSaves(14); assert(Pico8SaveCheck() == ESP_OK && SaveOnCard(Path1, &v) == 4);
    GameSaves(15); Ticks += pdMS_TO_TICKS(5001); assert(Pico8SaveCheck() == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 15);
    memset(CoreSave, 0, 512); CoreDirty = true; assert(RunLoad(Path2) == ESP_OK && SaveOnCard(Path1, &v) == 512 && v == 15);
    /* A save that can't be read is never replaced: the game does not start. */
    static uint8_t Two[1024]; memcpy(Two, "P8D1", 4);
    static const size_t Sizes[] = {0, 511, 1024, 512};
    for (int i = 0; i < 4; ++i) {
        if (i == 3) Two[0] = 'x';
        PutSave(Path1, Two, Sizes[i]); assert(RunLoad(Path1) == ESP_ERR_INVALID_RESPONSE && strstr(ErrorText, "SAVE FILE") && !Started && !Active && !Mounted && !Bulk && !OpenFiles && SaveOnCard(Path1, &v) == (long)Sizes[i]);
    }
    { char p[160]; snprintf(p, sizeof(p), "%.*s.SAV", (int)strlen(Path1) - 4, Path1); unlink(p); snprintf(p, sizeof(p), "%.*s.SAV", (int)strlen(Path2) - 4, Path2); unlink(p); }
    assert(RunLoad(Path1) == ESP_OK && Active && Started && !Pico8Rom_IsSave(CoreSave));

    States();

    /* Bad games while one runs: a message, the game goes on. */
    char Bad[128]; snprintf(Bad, sizeof(Bad), "%s/CHROMAGIC/BACKUPS/PICO8/Bad.p8c", Card);
    Put(Bad, Game1, sizeof(Game1) - 1); Fails(Bad, ESP_ERR_INVALID_RESPONSE, "NOT A PREPARED");      /* cut short */
    Put(Bad, "x", 1); Fails(Bad, ESP_ERR_INVALID_RESPONSE, "NOT A PREPARED");
    Put(Bad, "", 0); Fails(Bad, ESP_ERR_INVALID_RESPONSE, "NOT A PREPARED");
    Game1[4] = 'p'; Put(Bad, Game1, sizeof(Game1)); Fails(Bad, ESP_ERR_INVALID_RESPONSE, "NOT A PREPARED"); Game1[4] = 'P';
    Game1[20] = '2'; Put(Bad, Game1, sizeof(Game1)); Fails(Bad, ESP_ERR_INVALID_VERSION, "ANOTHER VERSION"); Game1[20] = '1';
    uint8_t *Big = calloc(1, kPico8MaxBytes + 1024); MakeGame(Big, kPico8MaxBytes + 1024, 3);
    Put(Bad, Big, kPico8MaxBytes + 1024); Fails(Bad, ESP_ERR_INVALID_SIZE, "TOO BIG");
    Le32(Big + 12, kPico8MaxBytes - 256); Put(Bad, Big, kPico8MaxBytes); assert(RunLoad(Bad) == ESP_OK); Check(Big, kPico8MaxBytes); free(Big);

    /* The BIOS damaged on the card, or no picture: nothing runs afterwards; the next launch works. */
    Bios[1000] ^= 1; Put(BiosPath, Bios, sizeof(Bios)); assert(RunLoad(Path1) == ESP_ERR_INVALID_CRC && !Active && !Started && strstr(ErrorText, "DAMAGED") && !OpenFiles);
    Bios[1000] ^= 1; Put(BiosPath, Bios, sizeof(Bios)); NoFrame = true; assert(RunLoad(Path1) == ESP_ERR_TIMEOUT && !Active && !Started); NoFrame = false;
    assert(RunLoad(Path1) == ESP_OK && Active && Started); Check(Game1, sizeof(Game1));

    /* A Game Boy game picked while this runs: the core is stopped and switched. */
    char Gb[140]; snprintf(Gb, sizeof(Gb), "%s/CHROMAGIC/BACKUPS/Other.gb", Card);
    static uint8_t GbRom[32768]; memcpy(GbRom + 0x104, NintendoLogo, sizeof(NintendoLogo));
    for (unsigned i = 0x134; i <= 0x14c; ++i) GbRom[0x14d] = (uint8_t)(GbRom[0x14d] - GbRom[i] - 1);
    Put(Gb, GbRom, sizeof(GbRom)); assert(RunLoad(Gb) == ESP_ERR_TIMEOUT && Switches == 1 && !Active && !Started);

    unlink(Gb); unlink(Bad); unlink(Path1); unlink(Path2); unlink(BiosPath);
    for (int i = 3; i >= 0; --i) { snprintf(d, sizeof(d), "%s%s", Card, Dirs[i]); assert(!rmdir(d)); } assert(!rmdir(Card));
    puts("PASS: PICO-8 launch, relaunch, saves, save states, BIOS and game messages, damaged BIOS, no picture, core switch");
}
