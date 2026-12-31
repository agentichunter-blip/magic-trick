#pragma once
/* SD card file for one native save state ("<rom>.state", ".state2", ".state3").
 *
 * A 64-byte little-endian header followed by the engine payload:
 * - Game Boy / Game Boy Color: the FPGA snapshot slot exactly as gb_savestates
 *   wrote it to PSRAM (8-byte engine header, 128 internal 64-bit registers,
 *   WRAM, VRAM, OAM, HRAM, then cartridge RAM).
 * - Game Gear: 57 blocks of 1 KiB from gg_state_engine (block 0 header and
 *   registers, then work RAM, cartridge RAM and VRAM).
 * - Atari Lynx: 65 blocks of 1 KiB, MiSTer AtariLynx's savestate image as
 *   lynx_state_engine stages it (header, registers, 64 KiB RAM).
 * - Mini core (Atari 2600, Arduboy, CHIP-8): 17 blocks of 1 KiB from the
 *   same engine; the image starts 'M','S','S','1', system (1-3), version 1,
 *   then its length in 64-bit words (mini_ss_adapter.sv). The cartridge type
 *   byte of the file header holds the system.
 * - Atari core (Atari 7800, Atari 5200): 31 blocks of 1 KiB from the same
 *   engine; the image starts 'A','S','S','1', system (1 7800, 2 5200),
 *   version 1, then its length in 64-bit words (atari_ss_adapter.sv). The
 *   cartridge type byte of the file header holds the system.
 * - PICO-8: as many blocks of 1 KiB as the game needs (1-6 MB), from byte 1024
 *   of the file on. The core's BIOS makes the image ("P8S1" at byte 8) and
 *   reads only its own version's, so the signature is the BIOS's CRC-32. The
 *   payload CRC runs over block 1 to the last, then block 0, which the BIOS
 *   finishes last. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    kStateFileHeaderSize = 64,
    kStateFileVersion = 1,
    /* Engine header signature in payload bytes 4..7 (gb_savestates STATESIZE). */
    kStateFileEngineSignature = 0xB0CE,
    kStateFileCoreBytes = 8 + 128 * 8 + 32768 + 16384 + 160 + 128,
    kStateFileMaxRamSize = 128 * 1024,
    kStateFileSlotSize = 256 * 1024,
    /* Game Gear payload: bytes 4,5 = 'g','g', byte 6 = layout version 1. */
    kStateFileGameGearSignature = 0x00026767, /* 'g','g', layout 2 (32 KiB cart RAM) */
    kStateFileGameGearPayload = 57 * 1024,
    /* Lynx payload: bytes 4..7 = MiSTer STATESIZE (16640 32-bit words). */
    kStateFileLynxSignature = 0x00004100,
    kStateFileLynxPayload = 65 * 1024,
    /* NES payload: bytes 4..7 = the trimmed MiSTer image size (nes_savestates.sv). */
    kStateFileNesSignature = 0x00001500,
    kStateFileNesPayload = 21 * 1024,
    /* Mini payload: bytes 0..3 "MSS1", byte 4 the core's system, byte 5 version 1
     * (Arduboy: system 2, version 2);
     * bytes 6..7 (image length) depend on the system and are checked by the
     * core. The file header stores 'M','S', version, system. */
    kStateFileMiniSignature = 0x4d530100,
    kStateFileMiniVersion = 1,
    /* Arduboy (mini_rom.h kMiniSystemAB): the core's own system number and image version. */
    kStateFileMiniSystemArduboy = 4,
    kStateFileMiniCoreArduboy = 2,
    kStateFileMiniVersionArduboy = 4,
    kStateFileMiniPayload = 17 * 1024,
    /* Atari payload: "ASS1", byte 4 the system, byte 5 version 1. The file
     * header stores 'A','S', version, system. */
    kStateFileAtariSignature = 0x41530100,
    kStateFileAtariVersion = 1,
    kStateFileAtariPayload = 31 * 1024,
    /* PICO-8 (pico8_rom.h PICO8_BIOS_CRC). */
    kStateFilePico8Signature = 0x71facda8,
    kStateFilePico8Offset = 1024,
    kStateFilePico8MaxPayload = 16 * 1024 * 1024,
};

typedef enum {
    kStateEngine_GameBoy = 0,
    kStateEngine_GameGear = 1,
    kStateEngine_Lynx = 2,
    kStateEngine_NES = 3,
    kStateEngine_Mini = 4,
    kStateEngine_Atari = 5,
    kStateEngine_Pico8 = 6,
} StateEngine_t;

typedef struct {
    char Title[16];
    uint32_t RomSize;
    uint32_t RamSize;
    uint16_t GlobalChecksum;
    uint8_t CartType;
    uint8_t Engine; /* StateEngine_t; 0 (Game Boy) when left unset */
} StateFileGame_t;

typedef enum {
    kStateFile_Ok,
    kStateFile_BadMagic,
    kStateFile_BadVersion,
    kStateFile_BadHeaderCrc,
    kStateFile_WrongGame,
    kStateFile_BadLength,
    kStateFile_BadEngine,
} StateFileResult_t;

/* Bytes the Game Boy engine writes for a game with this much cartridge RAM. */
uint32_t StateFile_PayloadLength(uint32_t RamSize);
/* Payload bytes for this game's engine (0: PICO-8, it differs from state to state). */
uint32_t StateFile_GamePayloadLength(const StateFileGame_t *pGame);

void StateFile_EncodeHeader(const StateFileGame_t *pGame, uint32_t PayloadLength,
                            uint32_t PayloadCrc,
                            uint8_t Header[kStateFileHeaderSize]);

/* Checks everything except the payload CRC, which the caller verifies while
 * streaming. On success *pPayloadLength and *pPayloadCrc are filled in. */
StateFileResult_t StateFile_DecodeHeader(const uint8_t Header[kStateFileHeaderSize],
                                         const StateFileGame_t *pGame,
                                         uint32_t *pPayloadLength,
                                         uint32_t *pPayloadCrc);

/* The first payload block must carry the engine signature. */
bool StateFile_PayloadSignatureOk(const uint8_t *pPayload, size_t Size);
bool StateFile_GamePayloadSignatureOk(const StateFileGame_t *pGame,
                                      const uint8_t *pPayload, size_t Size);

uint32_t StateFile_Crc32(uint32_t Crc, const uint8_t *pData, size_t Size);

const char *StateFile_ResultName(StateFileResult_t Result);
