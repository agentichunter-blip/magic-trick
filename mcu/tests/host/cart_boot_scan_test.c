/* A cartridge's own game is not restarted by opening the menu: main/cart_store.c looks at the
 * cartridge while start-up still holds it, so the menu's first game list has nothing to read.
 * (Entering a cartridge session resets the game; that is what is counted here.) */
#undef NDEBUG
#include <assert.h>
#define ESP_PLATFORM 1   /* the real declarations, not the stand-ins other tests use */
#include "../../main/cart_store.h"
#undef ESP_PLATFORM
#include "../../main/cart_store.c"

static uint8_t Cart[0x80000];
static bool Held, Session, Playing, CardIn;
static unsigned Restarts, Reads, BlankReads, Mounts;
static char OwnKey[128];
static uint8_t DirBlob[4096];
static size_t DirLength;

bool BootResume_CartridgeHeld(void) { return Held; }
bool BootResume_TakeHeldCartridge(void) { const bool Was = Held; Held = false; return Was; }
bool CoreSwitch_IsCore(CoreSystem_t S) { return S == kCoreSystem_GB; }
CoreSystem_t CoreSwitch_Current(void) { return kCoreSystem_GB; }
CoreSystem_t CoreSwitch_SystemForPath(const char *P) { (void)P; return kCoreSystem_GB; }
bool VirtualCart_IsActive(void) { return false; }
bool VirtualCart_IsBusy(void) { return false; }
void DiagLog_Append(const char *pFormat, ...) { (void)pFormat; }
void vTaskDelay(TickType_t T) { (void)T; }
bool CartBulk_IsSessionActive(void) { return Session; }
esp_err_t CartBulk_Begin(void) { assert(!Session); Session = true; return ESP_OK; }
void CartBulk_End(void) { assert(Session); Session = false; }
esp_err_t CartBulk_CartEnter(bool *pPresent) { assert(Session && !Held); if (pPresent) *pPresent = true; if (Playing) ++Restarts; return ESP_OK; }
esp_err_t CartBulk_CartExit(void) { assert(Session && !Held); return ESP_OK; }
esp_err_t CartBulk_ReadCart(uint32_t Offset, uint8_t *pData, uint32_t Blocks) {
    assert(Session); ++Reads;
    if (Offset + Blocks * 1024 > sizeof(Cart)) { memset(pData, 0xff, Blocks * 1024); return ESP_OK; }
    if (BlankReads) { --BlankReads; memset(pData, 0, Blocks * 1024); } else memcpy(pData, Cart + Offset, Blocks * 1024);
    return ESP_OK;
}
/* Not reached here. */
esp_err_t CartBulk_CartWrite(uint16_t A, uint8_t V) { (void)A; (void)V; assert(false); return ESP_FAIL; }
esp_err_t CartBulk_ReadBlock(uint16_t A, uint8_t *D) { (void)A; (void)D; assert(false); return ESP_FAIL; }
esp_err_t CartBulk_WriteCartBlock(uint16_t A, const uint8_t *D, size_t n) { (void)A; (void)D; (void)n; assert(false); return ESP_FAIL; }
void SDCard_TuneWrite(FILE *f) { (void)f; }
uint32_t esp_rom_crc32_le(uint32_t C, const uint8_t *p, size_t n) { C = ~C; while (n--) { C ^= *p++; for (int i = 0; i < 8; ++i) C = C >> 1 ^ (C & 1 ? 0xedb88320u : 0); } return ~C; }
esp_err_t esp_vfs_register(const char *b, const esp_vfs_t *v, void *c) { (void)b; (void)v; (void)c; return ESP_OK; }
static bool Locked;
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *p) { return (SemaphoreHandle_t)p; }
int xSemaphoreTake(SemaphoreHandle_t h, TickType_t t) { (void)h; (void)t; assert(!Locked); Locked = true; return pdTRUE; }
int xSemaphoreGive(SemaphoreHandle_t h) { (void)h; assert(Locked); Locked = false; return pdTRUE; }

static sdmmc_card_t TheCard;
esp_err_t SDCard_Mount(sdmmc_card_t **Out) { ++Mounts; if (!CardIn && !CartStore_HasGames()) return ESP_ERR_NOT_FOUND; *Out = &TheCard; return ESP_OK; }
esp_err_t SDCard_Unmount(sdmmc_card_t *C) { assert(C == &TheCard); return ESP_OK; }
bool SDCard_IsVirtual(void) { return !CardIn; }

esp_err_t nvs_open(const char *n, nvs_open_mode_t m, nvs_handle_t *h) { (void)n; (void)m; *h = 1; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
esp_err_t nvs_get_str(nvs_handle_t h, const char *k, char *v, size_t *n) {
    (void)h; if (strcmp(k, "own") || !OwnKey[0]) return ESP_ERR_NVS_NOT_FOUND;
    const size_t Need = strlen(OwnKey) + 1; if (v) { assert(*n >= Need); memcpy(v, OwnKey, Need); } *n = Need; return ESP_OK;
}
esp_err_t nvs_set_str(nvs_handle_t h, const char *k, const char *v) { (void)h; assert(!strcmp(k, "own")); snprintf(OwnKey, sizeof(OwnKey), "%s", v); return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *n) {
    (void)h; if (strcmp(k, "dir2") || !DirLength) return ESP_ERR_NVS_NOT_FOUND;
    if (v) { assert(*n >= DirLength); memcpy(v, DirBlob, DirLength); } *n = DirLength; return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n) { (void)h; assert(!strcmp(k, "dir2") && n <= sizeof(DirBlob)); memcpy(DirBlob, v, n); DirLength = n; return ESP_OK; }
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k) {
    (void)h; if (!strcmp(k, "own") && OwnKey[0]) { OwnKey[0] = 0; return ESP_OK; }
    if (!strcmp(k, "dir2") && DirLength) { DirLength = 0; return ESP_OK; } return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *v) { (void)h; (void)k; (void)v; return ESP_ERR_NVS_NOT_FOUND; }
esp_err_t nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v) { (void)h; (void)k; (void)v; return ESP_OK; }
esp_err_t nvs_get_u32(nvs_handle_t h, const char *k, uint32_t *v) { (void)h; (void)k; (void)v; return ESP_ERR_NVS_NOT_FOUND; }
esp_err_t nvs_set_u32(nvs_handle_t h, const char *k, uint32_t v) { (void)h; (void)k; (void)v; return ESP_OK; }

/* Power on with this cartridge, its game starts, then the menu opens twice. */
static void PowerOn(uint8_t Mapper, bool Card, unsigned Blank, bool Forget, bool Listed) {
    for (size_t i = 0; i < sizeof(Cart); ++i) Cart[i] = (uint8_t)(i * 7);
    memset(Cart + 0x134, 0, 16); memcpy(Cart + 0x134, "TESTGAME", 8); Cart[0x147] = Mapper; Cart[0x148] = 4;
    uint8_t Sum = 0; for (unsigned i = 0x134; i <= 0x14c; ++i) Sum = (uint8_t)(Sum - Cart[i] - 1);
    Cart[0x14d] = Sum;
    if (Forget) { OwnKey[0] = 0; DirLength = 0; }
    Scanned = ScanBlank = CartHeld = false; EntryCount = 0; OwnName[0] = 0;
    CardIn = Card; BlankReads = Blank; Restarts = Reads = 0; Playing = false; Held = true;
    CartStore_BootSync();
    assert(!CartHeld && !Session && Held && Reads >= 1);
    Held = false; Playing = true;           /* start-up lets the cartridge go: its game runs */
    const unsigned Before = Reads;
    (void)CartStore_Refresh(false); (void)CartStore_Refresh(false);
    assert(Restarts == 0 && Reads == Before && Scanned);
    assert((OwnName[0] != 0) == Listed && !strcmp(OwnKey, OwnName));
}

int main(void) {
    assert(CartStore_Init() == ESP_OK);
    for (int Card = 0; Card < 2; ++Card) for (unsigned Blank = 0; Blank < 4; ++Blank) {
        PowerOn(0x13, Card, Blank, true, false);    /* MBC3, never listed: nothing is remembered between power-ons */
        PowerOn(0x03, Card, Blank, false, false);   /* MBC1 */
        PowerOn(0x1b, Card, Blank, true, true);     /* MBC5, seen for the first time */
        PowerOn(0x1b, Card, Blank, false, true);    /* and again */
        PowerOn(0x13, Card, Blank, false, false);   /* then another cartridge */
    }
    /* Not held (an empty slot at power-on): start-up reads nothing. */
    Scanned = false; Reads = 0; Held = false; Playing = false; CartStore_BootSync(); assert(!Reads && !Scanned);
    puts("cartridge looked at during start-up, never after: PASS"); return 0;
}
