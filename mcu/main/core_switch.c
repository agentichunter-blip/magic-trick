#include "core_switch.h"
#include "cart_store.h"
#include "fpga_tx.h"
#include "nvs.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdatomic.h>
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include "esp_flash.h"
#include "mbedtls/sha256.h"
#endif

static atomic_uchar CoreIdentity;
static const char Namespace[] = "core_switch";
static const char Key[] = "path";
static const char HopsKey[] = "hops";
/* Core to land on when it is not the game's own (cartridge staging, via GB). */
static const char ViaKey[] = "via";

void CoreSwitch_ObserveVersion(uint8_t Major, uint8_t Minor)
{
    atomic_store(&CoreIdentity, Major == 50 && Minor >= 1 && Minor <= kCoreSystem_Last ? Minor : 0);
}
bool CoreSwitch_IsSupported(void) { return atomic_load(&CoreIdentity) != 0; }
CoreSystem_t CoreSwitch_Current(void) { return (CoreSystem_t)atomic_load(&CoreIdentity); }
bool CoreSwitch_IsCore(CoreSystem_t System) { return System != kCoreSystem_None && atomic_load(&CoreIdentity) == System; }
bool CoreSwitch_IsTarget(bool GameGear) { return CoreSwitch_IsCore(GameGear ? kCoreSystem_GG : kCoreSystem_GB); }
CoreSystem_t CoreSwitch_SystemForPath(const char *Path)
{
    const char *Extension = Path ? strrchr(Path, '.') : NULL;
    /* Master System and SG-1000 games run on the Game Gear core in SMS mode. */
    if (Extension && (!strcasecmp(Extension, ".gg") || !strcasecmp(Extension, ".sms") || !strcasecmp(Extension, ".sg"))) return kCoreSystem_GG;
    if (Extension && (!strcasecmp(Extension, ".lnx") || !strcasecmp(Extension, ".lyx") ||
                      !strcasecmp(Extension, ".o"))) return kCoreSystem_Lynx;
    if (Extension && !strcasecmp(Extension, ".nes")) return kCoreSystem_NES;
    /* Atari 2600, Arduboy and CHIP-8 share the mini core. */
    if (Extension && (!strcasecmp(Extension, ".a26") || !strcasecmp(Extension, ".hex") ||
                      !strcasecmp(Extension, ".ch8"))) return kCoreSystem_Mini;
    /* Atari 7800 and Atari 5200 share the Atari core. */
    if (Extension && (!strcasecmp(Extension, ".a78") || !strcasecmp(Extension, ".a52"))) return kCoreSystem_Atari;
    if (Extension && (!strcasecmp(Extension, ".ngp") || !strcasecmp(Extension, ".ngc"))) return kCoreSystem_NGP;
    if (Extension && !strcasecmp(Extension, ".p8c")) return kCoreSystem_Pico8;
    return kCoreSystem_GB;
}

/* ---- the installed cores ----
 * installer/core.py keeps one MCU flash sector (CORE_RECORD_OFFSET): "MTCORES1",
 * the JSON body's length (2 bytes, little endian), the body, then its SHA-256.
 * The body names each slot's image by hash and, from installers with the core
 * picker, "systems": the core identity in each slot, slot 0 first. */
enum { kRecordOffset = 0x25F000, kRecordSize = 0x1000 };
static const uint8_t DefaultRing[kCoreSwitchSlots] = {kCoreSystem_GB, kCoreSystem_GG, kCoreSystem_NES, kCoreSystem_Mini, kCoreSystem_Lynx};
static uint8_t Ring[kCoreSwitchSlots];
static atomic_bool RingKnown;

bool CoreSwitch_ParseRecord(const uint8_t *pSector, size_t Size, uint8_t Out[kCoreSwitchSlots])
{
    memcpy(Out, DefaultRing, kCoreSwitchSlots);
    if (!pSector || Size < 10 || memcmp(pSector, "MTCORES1", 8)) return false;
    const size_t Length = pSector[8] | pSector[9] << 8;
    if (10 + Length + 32 > Size) return false;
    const char *pBody = (const char *)pSector + 10;
    const char Key[] = "\"systems\"";
    const char *p = NULL;
    for (size_t i = 0; i + sizeof(Key) - 1 <= Length; ++i)
        if (!memcmp(pBody + i, Key, sizeof(Key) - 1)) { p = pBody + i + sizeof(Key) - 1; break; }
    if (!p) return false;
    const char *const pEnd = pBody + Length;
    while (p < pEnd && (*p == ' ' || *p == ':')) ++p;
    if (p >= pEnd || *p++ != '[') return false;
    uint8_t Parsed[kCoreSwitchSlots];
    size_t Count = 0;
    bool Seen[kCoreSystem_Last + 1] = {false};
    while (p < pEnd) {
        while (p < pEnd && (*p == ' ' || *p == ',')) ++p;
        if (p < pEnd && *p == ']') break;
        if (p >= pEnd || *p < '0' || *p > '9' || Count == kCoreSwitchSlots) return false;
        unsigned Value = 0;
        while (p < pEnd && *p >= '0' && *p <= '9') Value = Value * 10 + (unsigned)(*p++ - '0');
        /* Each core at most once, GB/GBC only in slot 0. */
        if (Value < kCoreSystem_GB || Value > kCoreSystem_Last || Seen[Value] ||
            (Count == 0) != (Value == kCoreSystem_GB)) return false;
        Seen[Value] = true;
        Parsed[Count++] = (uint8_t)Value;
    }
    if (p >= pEnd || Count != kCoreSwitchSlots) return false;
    memcpy(Out, Parsed, kCoreSwitchSlots);
    return true;
}

void CoreSwitch_SetRing(const uint8_t NewRing[kCoreSwitchSlots])
{
    memcpy(Ring, NewRing ? NewRing : DefaultRing, kCoreSwitchSlots);
    atomic_store(&RingKnown, true);
}

static void LoadRing(void)
{
    if (atomic_load(&RingKnown)) return;
    uint8_t NewRing[kCoreSwitchSlots];
    memcpy(NewRing, DefaultRing, kCoreSwitchSlots);
#ifdef ESP_PLATFORM
    uint8_t *pSector = malloc(kRecordSize);
    if (pSector && esp_flash_read(NULL, pSector, kRecordOffset, kRecordSize) == ESP_OK) {
        const size_t Length = pSector[8] | pSector[9] << 8;
        uint8_t Digest[32];
        /* Only a record the installer wrote whole (its hash matches). */
        if (!memcmp(pSector, "MTCORES1", 8) && 10 + Length + 32 <= kRecordSize &&
            mbedtls_sha256(pSector + 10, Length, Digest, 0) == 0 && !memcmp(Digest, pSector + 10 + Length, 32))
            (void)CoreSwitch_ParseRecord(pSector, kRecordSize, NewRing);
    }
    free(pSector);
    printf("CORE_SWITCH ring=%u,%u,%u,%u,%u\n", NewRing[0], NewRing[1], NewRing[2], NewRing[3], NewRing[4]);
#endif
    CoreSwitch_SetRing(NewRing);
}

bool CoreSwitch_Installed(CoreSystem_t System)
{
    LoadRing();
    for (size_t i = 0; i < kCoreSwitchSlots; ++i)
        if (Ring[i] == System) return true;
    return false;
}

CoreSystem_t CoreSwitch_NextCore(CoreSystem_t System)
{
    LoadRing();
    for (size_t i = 0; i < kCoreSwitchSlots; ++i)
        if (Ring[i] == System) return (CoreSystem_t)Ring[(i + 1) % kCoreSwitchSlots];
    return kCoreSystem_None;
}
static esp_err_t ClearPending(void)
{
    nvs_handle_t Handle;
    esp_err_t Result = nvs_open(Namespace, NVS_READWRITE, &Handle);
    if (Result != ESP_OK) return Result;
    Result = nvs_erase_key(Handle, Key);
    if (Result == ESP_ERR_NVS_NOT_FOUND) Result = ESP_OK;
    esp_err_t HopsResult = nvs_erase_key(Handle, HopsKey);
    if (HopsResult == ESP_ERR_NVS_NOT_FOUND) HopsResult = ESP_OK;
    if (Result == ESP_OK) Result = HopsResult;
    const esp_err_t ViaResult = nvs_erase_key(Handle, ViaKey);
    if (Result == ESP_OK && ViaResult != ESP_ERR_NVS_NOT_FOUND) Result = ViaResult;
    if (Result == ESP_OK) Result = nvs_commit(Handle);
    nvs_close(Handle);
    return Result;
}
bool CoreSwitch_HasPending(void)
{
    nvs_handle_t Handle;
    if (nvs_open(Namespace, NVS_READONLY, &Handle) != ESP_OK) return false;
    size_t Size = 0;
    const esp_err_t Result = nvs_get_str(Handle, Key, NULL, &Size);
    nvs_close(Handle);
    return Result == ESP_OK;
}
bool CoreSwitch_PeekPending(char *Path, size_t Size)
{
    if (!Path || !Size) return false;
    Path[0] = 0;
    nvs_handle_t Handle;
    if (nvs_open(Namespace, NVS_READONLY, &Handle) != ESP_OK) return false;
    const esp_err_t Result = nvs_get_str(Handle, Key, Path, &Size);
    nvs_close(Handle);
    if (Result != ESP_OK) Path[0] = 0;
    return Result == ESP_OK;
}
esp_err_t CoreSwitch_TakePendingHops(char Path[LAST_GAME_PATH_SIZE], uint8_t *pHops)
{
    return CoreSwitch_TakePendingTarget(Path, pHops, NULL);
}
esp_err_t CoreSwitch_TakePendingTarget(char Path[LAST_GAME_PATH_SIZE], uint8_t *pHops, CoreSystem_t *pTarget)
{
    if (!Path) return ESP_ERR_INVALID_ARG;
    Path[0] = 0;
    if (pHops) *pHops = 1;
    if (pTarget) *pTarget = kCoreSystem_None;
    nvs_handle_t Handle;
    esp_err_t Result = nvs_open(Namespace, NVS_READONLY, &Handle);
    if (Result != ESP_OK) return Result;
    size_t Size = LAST_GAME_PATH_SIZE;
    Result = nvs_get_str(Handle, Key, Path, &Size);
    uint8_t Hops = 1, Via = 0;
    if (Result == ESP_OK && nvs_get_u8(Handle, HopsKey, &Hops) != ESP_OK) Hops = 1;
    if (Result == ESP_OK && nvs_get_u8(Handle, ViaKey, &Via) != ESP_OK) Via = 0;
    nvs_close(Handle);
    if (Result == ESP_ERR_NVS_NOT_FOUND) return Result;
    if (pHops) *pHops = Hops;
    /* Clear corrupt/oversized records too. A failed clear never authorizes launch. */
    const esp_err_t ClearResult = ClearPending();
    if (ClearResult != ESP_OK) Result = ClearResult;
    if (Result == ESP_OK && !LastGame_ValidPath(Path) && !CartStore_IsCartPath(Path)) Result = ESP_ERR_INVALID_ARG;
    if (Result != ESP_OK) Path[0] = 0;
    if (Result == ESP_OK && pTarget)
        *pTarget = Via >= kCoreSystem_GB && Via <= kCoreSystem_Last ? (CoreSystem_t)Via : CoreSwitch_SystemForPath(Path);
    return Result;
}
esp_err_t CoreSwitch_TakePending(char Path[LAST_GAME_PATH_SIZE])
{
    return CoreSwitch_TakePendingHops(Path, NULL);
}
static const char *Name(CoreSystem_t System)
{
    return System == kCoreSystem_GG ? "GG" : System == kCoreSystem_Lynx ? "LYNX" : System == kCoreSystem_NES ? "NES" :
        System == kCoreSystem_Mini ? "MINI" : System == kCoreSystem_Atari ? "ATARI" :
        System == kCoreSystem_NGP ? "NGP" : System == kCoreSystem_Pico8 ? "PICO8" : "GB_GBC";
}
static esp_err_t Reload(const char *Path, uint8_t Hops, CoreSystem_t Target)
{
    if (!LastGame_ValidPath(Path) && !CartStore_IsCartPath(Path)) return ESP_ERR_INVALID_ARG;
    if (!CoreSwitch_IsSupported()) return ESP_ERR_NOT_SUPPORTED;
    if (Target == kCoreSystem_None) Target = CoreSwitch_SystemForPath(Path);
    if (CoreSwitch_IsCore(Target)) return ESP_ERR_INVALID_STATE;
    /* A core the installer didn't put in a slot is never reached: don't hop around the ring for it. */
    if (!CoreSwitch_Installed(Target)) return ESP_ERR_NOT_FOUND;
    if (Hops > kCoreSwitchMaxHops) return ESP_ERR_INVALID_STATE;
    nvs_handle_t Handle;
    esp_err_t Result = nvs_open(Namespace, NVS_READWRITE, &Handle);
    if (Result != ESP_OK) return Result;
    Result = nvs_set_str(Handle, Key, Path);
    if (Result == ESP_OK && Hops > 1) Result = nvs_set_u8(Handle, HopsKey, Hops);
    if (Result == ESP_OK && Target != CoreSwitch_SystemForPath(Path)) Result = nvs_set_u8(Handle, ViaKey, (uint8_t)Target);
    if (Result == ESP_OK) Result = nvs_commit(Handle);
    nvs_close(Handle);
    if (Result != ESP_OK) {
        (void)ClearPending();
        return Result;
    }
    const uint16_t Nonce = (uint16_t)esp_random();
    const CoreSystem_t Next = CoreSwitch_NextCore(CoreSwitch_Current());
    printf("CORE_SWITCH target=%s next=%s hop=%u pending=committed\n", Name(Target), Name(Next), (unsigned)Hops);
    /* The target byte is informational: the FPGA boots its static next slot. */
    const uint8_t TargetByte = Next == kCoreSystem_GG ? 1 : 0;
    Result = FPGA_Tx_CoreReload(0xa1, TargetByte, Nonce);
    if (Result == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(20));
        Result = FPGA_Tx_CoreReload(0xa2, TargetByte, Nonce);
    }
    if (Result == ESP_OK) {
        /* Real reconfiguration resets the ESP32. Never restart it to conceal
         * a rejected FPGA request or boot the wrong core in a retry loop. */
        vTaskDelay(pdMS_TO_TICKS(5000));
        Result = ESP_ERR_TIMEOUT;
    }
    const esp_err_t ClearResult = ClearPending();
    printf("CORE_SWITCH failed=%s pending_clear=%s\n", esp_err_to_name(Result), esp_err_to_name(ClearResult));
    return ClearResult == ESP_OK ? Result : ClearResult;
}
esp_err_t CoreSwitch_Request(const char *Path) { return Reload(Path, 1, kCoreSystem_None); }
esp_err_t CoreSwitch_RequestVia(const char *Path, CoreSystem_t Target) { return Reload(Path, 1, Target); }
esp_err_t CoreSwitch_Continue(const char *Path, uint8_t Hops)
{
    return CoreSwitch_ContinueTo(Path, Hops, kCoreSystem_None);
}
esp_err_t CoreSwitch_ContinueTo(const char *Path, uint8_t Hops, CoreSystem_t Target)
{
    if (Hops >= kCoreSwitchMaxHops) return ESP_ERR_INVALID_STATE;
    return Reload(Path, (uint8_t)(Hops + 1), Target);
}

esp_err_t CoreSwitch_SetPending(const char *Path)
{
    if (!LastGame_ValidPath(Path) && !CartStore_IsCartPath(Path)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t Handle;
    esp_err_t Result = nvs_open(Namespace, NVS_READWRITE, &Handle);
    if (Result != ESP_OK) return Result;
    Result = nvs_set_str(Handle, Key, Path);
    if (Result == ESP_OK) Result = nvs_commit(Handle);
    nvs_close(Handle);
    return Result;
}
