#pragma once
#include "esp_err.h"
#include "last_game.h"
#include <stdbool.h>
#include <stdint.h>

/* FPGA cores, by multiboot version minor (major 50). */
typedef enum {
    kCoreSystem_None = 0,
    kCoreSystem_GB = 1,   /* Game Boy / Game Boy Color, flash 0x000000 */
    kCoreSystem_GG = 2,   /* Game Gear, flash 0x100000 */
    kCoreSystem_Lynx = 3, /* Atari Lynx, flash 0x200000 */
    kCoreSystem_NES = 4,  /* NES, flash 0x300000 */
    kCoreSystem_Mini = 5, /* mini core: Atari 2600, Arduboy, CHIP-8 */
    kCoreSystem_Atari = 6, /* Atari core: Atari 7800, Atari 5200 */
    kCoreSystem_NGP = 7,  /* Neo Geo Pocket / Neo Geo Pocket Color */
    kCoreSystem_Pico8 = 8, /* PICO-8 */
    kCoreSystem_Last = kCoreSystem_Pico8,
} CoreSystem_t;

/* FPGA flash slots: GB/GBC always in slot 0, then four slots whose cores the
 * installer's picker chooses (installer/core.py). */
enum { kCoreSwitchSlots = 5 };

/* Only the explicitly qualified multiboot protocol advertises major 50. */
void CoreSwitch_ObserveVersion(uint8_t Major, uint8_t Minor);
bool CoreSwitch_IsSupported(void);
bool CoreSwitch_IsTarget(bool GameGear);
bool CoreSwitch_IsCore(CoreSystem_t System);
/* The Lynx, NES, mini, Atari, Neo Geo Pocket and PICO-8 cores carry a stub cartridge engine (no logic to spare):
 * the physical cartridge slot reads as empty and PC mode is tracked in software. */
static inline bool CoreSwitch_HasCartStub(void)
{
    return CoreSwitch_IsCore(kCoreSystem_Lynx) || CoreSwitch_IsCore(kCoreSystem_NES) || CoreSwitch_IsCore(kCoreSystem_Mini) ||
        CoreSwitch_IsCore(kCoreSystem_Atari) || CoreSwitch_IsCore(kCoreSystem_NGP) ||
        CoreSwitch_IsCore(kCoreSystem_Pico8);
}
CoreSystem_t CoreSwitch_Current(void);
/* The core a game file needs (.gg/.sms/.sg Game Gear; .lnx/.lyx/.o Lynx; .nes NES;
 * .a26/.hex/.ch8 mini; .a78/.a52 Atari; .ngp/.ngc Neo Geo Pocket; .p8c PICO-8; else GB). */
CoreSystem_t CoreSwitch_SystemForPath(const char *Path);
/* A reload boots the running image's static next slot, so the cores form a
 * ring in slot order, GB first: GB -> GG -> NES -> MINI -> Lynx -> GB unless
 * the installer's core picker chose others. Reaching a core can take four reloads. */
CoreSystem_t CoreSwitch_NextCore(CoreSystem_t System);
/* Whether the installer put this core in a slot (the core record the installer
 * keeps in MCU flash; an install without the list has the five classic cores).
 * Games of a missing core are hidden and refused. */
bool CoreSwitch_Installed(CoreSystem_t System);
/* The ring, slot by slot (Ring[0] is GB). From the record's "systems" list:
 * returns false and leaves the default ring for anything unexpected. */
bool CoreSwitch_ParseRecord(const uint8_t *pSector, size_t Size, uint8_t Ring[kCoreSwitchSlots]);
/* Host tests / diagnostics: use this ring instead of the record. */
void CoreSwitch_SetRing(const uint8_t Ring[kCoreSwitchSlots]);
/* Caller must have saved active battery data, stopped the core, closed files,
 * released bulk transport and unmounted SD. Success resets the device. */
esp_err_t CoreSwitch_Request(const char *Path);
/* Land on Target instead of the game's own core first (the game is then
 * launched there, e.g. GB to stage a cartridge game; see cart_store.h). */
esp_err_t CoreSwitch_RequestVia(const char *Path, CoreSystem_t Target);
/* After a reload landed on an intermediate core: reload again, at most
 * kCoreSwitchMaxHops reloads per request. */
enum { kCoreSwitchMaxHops = 4 };
esp_err_t CoreSwitch_Continue(const char *Path, uint8_t Hops);
esp_err_t CoreSwitch_ContinueTo(const char *Path, uint8_t Hops, CoreSystem_t Target);
/* Consume before launching, including failure paths, to prevent reboot loops. */
esp_err_t CoreSwitch_TakePending(char Path[LAST_GAME_PATH_SIZE]);
/* Same, and how many reloads the request has used so far (1 after the first). */
esp_err_t CoreSwitch_TakePendingHops(char Path[LAST_GAME_PATH_SIZE], uint8_t *pHops);
/* Same, and the core the request is for (its via core, or the game's own). */
esp_err_t CoreSwitch_TakePendingTarget(char Path[LAST_GAME_PATH_SIZE], uint8_t *pHops, CoreSystem_t *pTarget);
/* Diagnostics: store a pending launch without reloading (taken at the next
 * boot if that core is running, e.g. after loading a core over JTAG). */
esp_err_t CoreSwitch_SetPending(const char *Path);
/* True when a switch request is stored (does not consume it). */
bool CoreSwitch_HasPending(void);
/* Reads the pending game path without consuming it (start-up loading card). */
bool CoreSwitch_PeekPending(char *Path, size_t Size);
