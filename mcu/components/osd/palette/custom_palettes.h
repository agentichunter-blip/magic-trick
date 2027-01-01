#pragma once

/* Custom Game Boy palettes from the SD card: Analogue Pocket "APGB" .pal files and MiSTer .gbp
 * files in CHROMAGIC/PALETTES, listed after the built-in palettes. .pal (56 bytes): BG, OBJ0, OBJ1 and
 * Window palettes of 4 colours each (3 bytes R, G, B; colour 0 darkest .. 3 brightest), the
 * LCD-off colour (3 bytes), then 0x81 'A' 'P' 'G' 'B'. The Game Boy core uses BG, OBJ0 and OBJ1.
 * .gbp (16 bytes): one palette of 4 colours (R, G, B; colour 0 brightest .. 3 darkest, the other way
 * round from .pal), used for BG, OBJ0 and OBJ1 alike, then 4 bytes we ignore. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CUSTOM_PALETTE_DIR "/sdcard/CHROMAGIC/PALETTES"

enum {
    kCustomPal_Max = 16,        /* files read at power-on, sorted by name */
    kCustomPal_NameSize = 25,   /* 24 characters fit a row of the palette list */
    kCustomPal_FileSize = 56,
    kCustomPal_GbpFileSize = 16,
};

/* One palette as three 64-bit words in the Game Boy core's format (BGR555, darkest colour in the
 * top 16 bits), in the order BG, OBJ0, OBJ1. Returns false for a file that isn't APGB. */
bool CustomPal_Parse(const uint8_t *pData, size_t Size, uint64_t Out[3]);

/* The same for a MiSTer .gbp file. It has no signature, so only its size can be checked. */
bool CustomPal_ParseGbp(const uint8_t *pData, size_t Size, uint64_t Out[3]);

/* "Kirby Dream Land.pal" -> "KIRBY DREAM LAND": upper case, no extension, cut to fit. */
void CustomPal_MakeName(const char *pFileName, char Out[kCustomPal_NameSize]);

/* Reads up to kCustomPal_Max palettes from Dir (already mounted). Replaces any loaded before.
 * Returns how many were loaded; unreadable or malformed files are skipped. */
unsigned CustomPal_LoadDir(const char *pDir);

unsigned CustomPal_Count(void);
const char *CustomPal_Name(unsigned Index);
/* Type: 0 BG, 1 OBJ0, 2 OBJ1 (PaletteType_t). */
uint64_t CustomPal_Color(unsigned Index, unsigned Type);
