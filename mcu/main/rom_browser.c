#include "rom_browser.h"

#include "rom_browser_ui.h"
#include "button.h"
#include "fpga_tx.h"
#include "osd.h"
#include "sd_card.h"
#include "virtual_cart.h"
#include "rom_title.h"
#include "cheats.h"
#include "recent_games.h"
#include "last_game.h"
#include "cart_store.h"
#include "core_switch.h"

#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
static void TraceCatalog(const char *Phase, esp_err_t Error)
{
    printf("ROM_BROWSER_SCAN phase=%s error=%s time_ms=%lld heap=%lu stack=%u\n",
           Phase, esp_err_to_name(Error), (long long)(esp_timer_get_time() / 1000),
           (unsigned long)esp_get_free_heap_size(),
           (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
#else
#define TraceCatalog(Phase, Error) ((void)0)
#endif

#ifndef ROM_BROWSER_ROOT
#define ROM_BROWSER_ROOT "/sdcard/CHROMAGIC/BACKUPS"
#endif
static const char *const RomDirectory = ROM_BROWSER_ROOT;
enum { kPathSize = 320, kSavePathReserve = 5 };
static char CurrentDirectory[kPathSize] = ROM_BROWSER_ROOT;
static bool RecentView;
/* The inserted cartridge's Magic Trick games (cart_store.c), shown as a
 * "Cartridge" folder at the library root. */
static bool CartView;
static const char kCartFolder[] = "Cartridge";
/* A folder with more games than fit in memory (~95 KB free while browsing, about
 * 50 bytes a game) lists letter ranges instead ("A-F", "G-L", ...), each holding at
 * most kRangeTarget games where the letters allow; opening one reads only its games.
 * Buckets: 0 = titles starting below 'A' (digits, symbols), 1-26 = A-Z, 27 = later. */
enum { kListLimit = 600, kRangeTarget = 400, kBuckets = 28 };
static struct { bool Active; unsigned char Lo, Hi; } Range;

typedef struct {
    char *pName;
    char *pPath;
    bool Directory;
    bool Recent;
    bool Cart;
    bool Pinned; /* the cartridge's own game: first in the Cartridge list */
    bool Range;  /* a letter range of a big folder; Lo/Hi are buckets */
    unsigned char Lo, Hi;
} RomEntry_t;

typedef struct RomCatalog {
    RomEntry_t *pEntries;
    size_t Count;
    size_t Capacity;
} RomCatalog_t;

static RomCatalog_t Catalog;
/* Bounded session-only location cache: no flash writes while browsing. */
static struct { char Directory[kPathSize], Name[kPathSize]; bool Recent; int Range; } Locations[8];
static unsigned NextLocation;
/* The game a core switch is about to start: the list first opens on it (ResumeAt). */
static char ResumeName[kPathSize];

static bool IsRomName(const char *pName)
{
    if (pName == NULL || RomTitle_IsDemo(pName))
    {
        return false;
    }
    /* No-Intro BIOS dumps share cartridge extensions but are system firmware,
     * not launchable games. Keep them on disk while excluding them from play. */
    if (strncasecmp(pName, "[BIOS]", 6) == 0)
    {
        return false;
    }
    const char *pDot = strrchr(pName, '.');
    return pDot != NULL &&
           (strcasecmp(pDot, ".gb") == 0 || strcasecmp(pDot, ".gbc") == 0 || strcasecmp(pDot, ".gg") == 0 ||
            strcasecmp(pDot, ".sms") == 0 || strcasecmp(pDot, ".sg") == 0 || strcasecmp(pDot, ".nes") == 0 ||
            strcasecmp(pDot, ".lnx") == 0 || strcasecmp(pDot, ".lyx") == 0 || strcasecmp(pDot, ".o") == 0 ||
            strcasecmp(pDot, ".a26") == 0 || strcasecmp(pDot, ".hex") == 0 || strcasecmp(pDot, ".ch8") == 0 ||
            strcasecmp(pDot, ".a78") == 0 || strcasecmp(pDot, ".a52") == 0 ||
            strcasecmp(pDot, ".ngp") == 0 || strcasecmp(pDot, ".ngc") == 0 ||
            strcasecmp(pDot, ".p8c") == 0);
}

/* The core a system folder at the library root needs (none: not a system folder). */
static CoreSystem_t FolderCore(const char *pName)
{
    static const struct { const char *Name; CoreSystem_t Core; } Folders[] = {
        {"GB", kCoreSystem_GB}, {"GBC", kCoreSystem_GB}, {"GG", kCoreSystem_GG}, {"SMS", kCoreSystem_GG},
        {"SG", kCoreSystem_GG}, {"NES", kCoreSystem_NES}, {"LYNX", kCoreSystem_Lynx}, {"A26", kCoreSystem_Mini},
        {"ARDUBOY", kCoreSystem_Mini}, {"CH8", kCoreSystem_Mini}, {"A78", kCoreSystem_Atari}, {"A52", kCoreSystem_Atari},
        {"NGP", kCoreSystem_NGP},
        {"PICO8", kCoreSystem_Pico8},
    };
    for (size_t i = 0; i < sizeof(Folders) / sizeof(Folders[0]); ++i)
        if (!strcasecmp(pName, Folders[i].Name)) return Folders[i].Core;
    return kCoreSystem_None;
}

static int CompareNames(const void *pLeft, const void *pRight)
{
    const RomEntry_t *Left = pLeft, *Right = pRight;
    if (Left->Pinned != Right->Pinned) return Left->Pinned ? -1 : 1;
    if (Left->Recent != Right->Recent) return Left->Recent ? -1 : 1;
    if (Left->Range != Right->Range) return Left->Range ? -1 : 1;   /* ranges keep letter order, then folders */
    if (Left->Directory != Right->Directory) return Left->Directory ? -1 : 1;
    return RomTitle_Compare(Left->pName, Right->pName, Left->Directory);
}

static void CloseCatalog(void)
{
    for (size_t i = 0; i < Catalog.Count; ++i)
    {
        free(Catalog.pEntries[i].pName);
        free(Catalog.pEntries[i].pPath);
    }
    free(Catalog.pEntries);
    Catalog.pEntries = NULL;
    Catalog.Count = 0;
    Catalog.Capacity = 0;
}

static esp_err_t AppendName(const char *pName, bool Directory)
{
    if (Catalog.Count == Catalog.Capacity)
    {
        const size_t Capacity = Catalog.Capacity ? Catalog.Capacity * 2 : 32;
        RomEntry_t *Expanded = realloc(Catalog.pEntries, Capacity * sizeof(*Expanded));
        if (!Expanded) return ESP_ERR_NO_MEM;
        Catalog.pEntries = Expanded;
        Catalog.Capacity = Capacity;
    }
    Catalog.pEntries[Catalog.Count] = (RomEntry_t){.pName = strdup(pName)};
    if (Catalog.pEntries[Catalog.Count].pName == NULL)
    {
        return ESP_ERR_NO_MEM;
    }
    Catalog.pEntries[Catalog.Count++].Directory = Directory;
    return ESP_OK;
}

static bool AtRoot(void)
{
    return !CartView && !Range.Active && strcmp(CurrentDirectory, RomDirectory) == 0;
}

static unsigned Bucket(const char *pName)
{
    char First[2];
    RomTitle_Make(pName, false, First, sizeof(First));   /* sort order is by this title */
    const unsigned char C = (unsigned char)First[0];
    return C < 'A' ? 0 : C <= 'Z' ? C - 'A' + 1 : kBuckets - 1;
}

static char BucketLetter(unsigned B)
{
    return B == 0 ? '0' : B < kBuckets - 1 ? (char)('A' + B - 1) : '#';
}

/* Over the limit: free the games read so far, keep the folders. */
static void DropGames(void)
{
    size_t Kept = 0;
    for (size_t I = 0; I < Catalog.Count; ++I) {
        if (Catalog.pEntries[I].Directory) { Catalog.pEntries[Kept++] = Catalog.pEntries[I]; continue; }
        free(Catalog.pEntries[I].pName);
        free(Catalog.pEntries[I].pPath);
    }
    Catalog.Count = Kept;
}

/* Consecutive letters merged up to kRangeTarget games; a single letter may hold more. */
static esp_err_t AppendRanges(const size_t Counts[kBuckets])
{
    esp_err_t Result = ESP_OK;
    for (unsigned B = 0; B < kBuckets && Result == ESP_OK;) {
        if (!Counts[B]) { ++B; continue; }
        const unsigned Lo = B;
        size_t Games = Counts[B++];
        while (B < kBuckets && (!Counts[B] || Games + Counts[B] <= kRangeTarget)) Games += Counts[B++];
        unsigned Hi = B - 1;
        while (Hi > Lo && !Counts[Hi]) --Hi;
        char Label[8];
        if (Lo == 0 && Hi == 0) strcpy(Label, "0-9");
        else if (Lo == Hi) snprintf(Label, sizeof(Label), "%c", BucketLetter(Lo));
        else snprintf(Label, sizeof(Label), "%c-%c", BucketLetter(Lo), BucketLetter(Hi));
        Result = AppendName(Label, true);
        if (Result == ESP_OK) {
            RomEntry_t *pEntry = &Catalog.pEntries[Catalog.Count - 1];
            pEntry->Range = true; pEntry->Lo = (unsigned char)Lo; pEntry->Hi = (unsigned char)Hi;
        }
    }
    return Result;
}

static RecentSystem_t CurrentSystem(void)
{
    if (AtRoot() || CartView) return kRecentNone;
    const char *Name=CurrentDirectory+strlen(RomDirectory)+1;
    return !strcasecmp(Name,"GB") ? kRecentGB : !strcasecmp(Name,"GBC") ? kRecentGBC :
        !strcasecmp(Name,"GG") ? kRecentGG : !strcasecmp(Name,"SMS") ? kRecentSMS : !strcasecmp(Name,"SG") ? kRecentSG : !strcasecmp(Name,"NES") ? kRecentNES :
        !strcasecmp(Name,"LYNX") ? kRecentLynx : !strcasecmp(Name,"A26") ? kRecentA26 :
        !strcasecmp(Name,"ARDUBOY") ? kRecentAB : !strcasecmp(Name,"CH8") ? kRecentCH8 :
        !strcasecmp(Name,"A78") ? kRecentA78 : !strcasecmp(Name,"A52") ? kRecentA52 :
        !strcasecmp(Name,"NGP") ? kRecentNGP :
        !strcasecmp(Name,"PICO8") ? kRecentP8 : kRecentNone;
}

/* At most 20 stat calls, on the existing worker-owned SD mount. */
static esp_err_t AppendRecent(void)
{
    RecentSystem_t System=CurrentSystem();
    if (!System) return ESP_OK;
    RecentGames_t *Games=malloc(sizeof(*Games));
    if (!Games) return ESP_ERR_NO_MEM;
    esp_err_t Result=RecentGames_Read(System,Games);
    if (Result!=ESP_OK) {
        printf("RECENT_GAMES read_error=%s\n",esp_err_to_name(Result));
        free(Games); return ESP_OK; /* History never prevents ordinary browsing. */
    }
    for (size_t I=0;I<Games->Count;++I) {
        struct stat Stat;
        const char *Path=Games->Paths[I];
        if (!IsRomName(strrchr(Path,'/')+1)) continue;
        if (strlen(Path)+kSavePathReserve>=kPathSize || stat(Path,&Stat) || !S_ISREG(Stat.st_mode)) continue;
        if (!RecentView) {
            Result=AppendName("Recent",true);
            if (Result==ESP_OK) Catalog.pEntries[Catalog.Count-1].Recent=true;
            break;
        }
        Result=AppendName(strrchr(Path,'/')+1,false);
        if (Result!=ESP_OK) break;
        Catalog.pEntries[Catalog.Count-1].pPath=strdup(Path);
        if (!Catalog.pEntries[Catalog.Count-1].pPath) { Result=ESP_ERR_NO_MEM; break; }
    }
    free(Games);
    return Result;
}

static esp_err_t ReadCatalog(size_t *pCount, bool ResumeLocation)
{
    if (pCount == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    CloseCatalog();
    TraceCatalog("mount", ESP_OK);

    /* Read the cartridge's directory first: with no microSD card, a cartridge
     * carrying Magic Trick games gets the internal store (sd_card.h). */
    (void)CartStore_Refresh(false);
    sdmmc_card_t *pCard = NULL;
    esp_err_t Result = SDCard_Mount(&pCard);
    if (Result != ESP_OK)
    {
        TraceCatalog("mount_failed", Result);
        return Result;
    }

    TraceCatalog("directory", ESP_OK);

    /* No microSD card: the cartridge's games are the whole library. */
    if (CartView || SDCard_IsVirtual()) {
        const size_t Count = CartStore_Refresh(false);
        char Own[kPathSize];
        if (CartStore_OwnGame(Own, sizeof(Own))) {
            Result = AppendName(strrchr(Own, '/') + 1, false);
            if (Result == ESP_OK && !(Catalog.pEntries[Catalog.Count-1].pPath = strdup(Own))) Result = ESP_ERR_NO_MEM;
            if (Result == ESP_OK) Catalog.pEntries[Catalog.Count-1].Pinned = true;
        }
        for (size_t I = 0; Result == ESP_OK && I < Count; ++I) {
            CartStoreEntry_t Entry;
            char Path[kPathSize];
            if (!CartStore_Entry(I, &Entry) || !IsRomName(Entry.Name)) continue;
            snprintf(Path, sizeof(Path), "%s/%s", CART_STORE_ROOT, Entry.Name);
            Result = AppendName(Entry.Name, false);
            if (Result == ESP_OK && !(Catalog.pEntries[Catalog.Count-1].pPath = strdup(Path))) Result = ESP_ERR_NO_MEM;
        }
        goto Cleanup;
    }

    if (RecentView) {
        struct stat Stat;
        if (ResumeLocation && (stat(CurrentDirectory,&Stat) || !S_ISDIR(Stat.st_mode))) {
            RecentView=false; strcpy(CurrentDirectory,RomDirectory);
        } else {
            Result=AppendRecent();
            goto Cleanup;
        }
    }

    DIR *pDirectory = opendir(CurrentDirectory);
    if (pDirectory == NULL && ResumeLocation && !AtRoot() &&
        (errno == ENOENT || errno == ENOTDIR))
    {
        strcpy(CurrentDirectory, RomDirectory);
        Range.Active = false;
        ResumeName[0] = '\0';
        pDirectory = opendir(CurrentDirectory);
    }
    if (pDirectory == NULL)
    {
        Result = errno == ENOENT && AtRoot() ? ESP_OK : ESP_FAIL;
        goto Cleanup;
    }

    size_t Counts[kBuckets] = {0};
    size_t Games = 0;
    bool Over = false;
    for (;;)
    {
        errno = 0;
        struct dirent *pEntry = readdir(pDirectory);
        if (pEntry == NULL)
        {
            if (errno != 0) Result = ESP_FAIL;
            break;
        }
        /* Finder's AppleDouble files retain .gb/.gbc extensions but contain
         * metadata, not ROMs. Hidden folders are not library entries either. */
        if (pEntry->d_name[0] == '.')
        {
            continue;
        }

        char Path[kPathSize];
        const int Length = snprintf(Path, sizeof(Path), "%s/%s", CurrentDirectory,
                                    pEntry->d_name);
        if (Length < 0 || Length >= (int)sizeof(Path))
        {
            continue;
        }
        /* ESP-IDF FATFS supplies d_type from the directory entry. Calling
         * stat for every name rescans the directory and makes this quadratic. */
        bool Directory = pEntry->d_type == DT_DIR;
        bool Regular = pEntry->d_type == DT_REG;
        if (pEntry->d_type == DT_UNKNOWN)
        {
            struct stat Stat;
            if (stat(Path, &Stat) != 0) continue;
            Directory = S_ISDIR(Stat.st_mode);
            Regular = S_ISREG(Stat.st_mode);
        }
        if (!Directory && (!Regular || !IsRomName(pEntry->d_name) ||
                           Length + kSavePathReserve >= kPathSize)) continue;
        if (Directory) {
            if (Range.Active) continue;   /* folders are listed beside the ranges */
            /* A system whose core the installer left out (core picker): its folder stays on the card, hidden. */
            if (AtRoot()) {
                const CoreSystem_t Core = FolderCore(pEntry->d_name);
                if (Core != kCoreSystem_None && !CoreSwitch_Installed(Core)) continue;
            }
            Result = AppendName(pEntry->d_name, true);
            if (Result != ESP_OK) break;
            continue;
        }
        const unsigned B = Bucket(pEntry->d_name);
        if (Range.Active && (B < Range.Lo || B > Range.Hi)) continue;
        ++Counts[B];
        if (Over) continue;
        if (!Range.Active && ++Games > kListLimit) { Over = true; DropGames(); continue; }
        Result = AppendName(pEntry->d_name, false);
        if (Result == ESP_ERR_NO_MEM && !Range.Active) {
            /* Out of memory below the limit (little free heap): fall back to ranges. */
            Over = true; DropGames(); Result = ESP_OK; continue;
        }
        if (Result != ESP_OK) break;
    }
    if (Result == ESP_OK && Over) Result = AppendRanges(Counts);
    if (closedir(pDirectory) != 0 && Result == ESP_OK)
    {
        Result = ESP_FAIL;
    }
    if (Result==ESP_OK && !Range.Active) Result=AppendRecent();
    /* The cartridge folder, when the inserted cart carries Magic Trick games
     * or a game of its own. */
    char OwnPath[kPathSize];
    if (Result == ESP_OK && AtRoot() && (CartStore_Refresh(false) > 0 || CartStore_OwnGame(OwnPath, sizeof(OwnPath)))) {
        Result = AppendName(kCartFolder, true);
        if (Result == ESP_OK) Catalog.pEntries[Catalog.Count-1].Cart = true;
    }

Cleanup:
    TraceCatalog("unmount", Result);
    {
        const esp_err_t UnmountResult = SDCard_Unmount(pCard);
        if (Result == ESP_OK && UnmountResult != ESP_OK)
        {
            Result = UnmountResult;
        }
    }
    if (Result != ESP_OK)
    {
        CloseCatalog();
        return Result;
    }

    if (Catalog.Count > 1 && !RecentView)
    {
        TraceCatalog("sort", ESP_OK);
        qsort(Catalog.pEntries, Catalog.Count, sizeof(*Catalog.pEntries),
              CompareNames);
    }
    *pCount = Catalog.Count;
    TraceCatalog("complete", ESP_OK);
    return ESP_OK;
}


static const char *NameAt(size_t Index)
{
    return Index < Catalog.Count ? Catalog.pEntries[Index].pName : NULL;
}

static bool IsDirectory(size_t Index)
{
    return Index < Catalog.Count && Catalog.pEntries[Index].Directory;
}

static esp_err_t EnterDirectory(size_t Index, size_t *pCount)
{
    if (!IsDirectory(Index) || pCount == NULL) return ESP_ERR_INVALID_ARG;
    if (Catalog.pEntries[Index].Recent) {
        RecentView=true;
        return ReadCatalog(pCount,false);
    }
    if (Catalog.pEntries[Index].Cart) {
        CartView=true;
        (void)CartStore_Refresh(true);
        return ReadCatalog(pCount,false);
    }
    if (Catalog.pEntries[Index].Range) {
        Range.Active=true; Range.Lo=Catalog.pEntries[Index].Lo; Range.Hi=Catalog.pEntries[Index].Hi;
        return ReadCatalog(pCount,false);
    }
    char Path[kPathSize];
    const int Length = snprintf(Path, sizeof(Path), "%s/%s", CurrentDirectory,
                                NameAt(Index));
    if (Length < 0 || Length >= (int)sizeof(Path)) return ESP_ERR_INVALID_SIZE;
    memcpy(CurrentDirectory, Path, Length + 1);
    return ReadCatalog(pCount, false);
}

static esp_err_t ParentDirectory(size_t *pCount, size_t *pSelected)
{
    if (AtRoot() || pCount == NULL || pSelected == NULL) return ESP_ERR_INVALID_ARG;
    if (CartView) {
        CartView=false;
        const esp_err_t Result=ReadCatalog(pCount,false);
        *pSelected=0;
        for (size_t I=0; Result==ESP_OK && I<Catalog.Count; ++I) if (Catalog.pEntries[I].Cart) *pSelected=I;
        return Result;
    }
    if (RecentView) {
        RecentView=false;
        *pSelected=0;
        return ReadCatalog(pCount,false);
    }
    if (Range.Active) {
        const unsigned char Lo=Range.Lo;
        Range.Active=false;
        const esp_err_t Result=ReadCatalog(pCount,false);
        *pSelected=0;
        for (size_t I=0; Result==ESP_OK && I<Catalog.Count; ++I) if (Catalog.pEntries[I].Range && Catalog.pEntries[I].Lo<=Lo && Lo<=Catalog.pEntries[I].Hi) *pSelected=I;
        return Result;
    }
    char *pSlash = strrchr(CurrentDirectory, '/');
    char Previous[kPathSize];
    strcpy(Previous, pSlash + 1);
    *pSlash = '\0';
    const esp_err_t Result = ReadCatalog(pCount, false);
    *pSelected = 0;
    for (size_t Index = 0; Result == ESP_OK && Index < Catalog.Count; ++Index)
    {
        if (IsDirectory(Index) && strcmp(NameAt(Index), Previous) == 0)
        {
            *pSelected = Index;
            break;
        }
    }
    return Result;
}

static esp_err_t StartRom(const char *pName)
{
    printf("ROM_BROWSER_LOAD name=\"%s\"\n", pName != NULL ? pName : "");

    if (pName == NULL) return ESP_ERR_INVALID_ARG;
    char Path[kPathSize];
    const int Length = snprintf(Path, sizeof(Path), "%s/%s", CartView ? CART_STORE_ROOT : CurrentDirectory, pName);
    if (Length < 0 || Length + kSavePathReserve >= (int)sizeof(Path)) return ESP_ERR_INVALID_SIZE;
    return VirtualCart_Start(Path);
}

esp_err_t RomBrowser_CloseMenu(void)
{
    return OSD_IsVisible()
        ? FPGA_Tx_PulseButtons(kButtonBits_MenuEnAlt) : ESP_OK;
}

/* Remembered locations tell a range view apart from its folder's top level. */
static int RangeKey(void) { return Range.Active ? Range.Lo : -1; }

static void Remember(size_t Index)
{
    if (Index >= Catalog.Count) return;
    unsigned Slot;
    for (Slot = 0; Slot < 8; ++Slot)
        if (Locations[Slot].Recent==RecentView && Locations[Slot].Range==RangeKey() && !strcmp(Locations[Slot].Directory, CurrentDirectory)) break;
    if (Slot == 8) Slot = NextLocation++ % 8;
    snprintf(Locations[Slot].Directory, kPathSize, "%s", CurrentDirectory);
    Locations[Slot].Recent=RecentView;
    Locations[Slot].Range=RangeKey();
    snprintf(Locations[Slot].Name, sizeof(Locations[Slot].Name), "%s", Catalog.pEntries[Index].pPath ? Catalog.pEntries[Index].pPath : NameAt(Index));
}

/* After a power-on nothing is remembered yet: start on the console of the last
 * game played, which last_game.c keeps in flash. The console order never changes. */
static size_t LastConsole(void)
{
    static char Path[LAST_GAME_PATH_SIZE]; /* off the worker's stack */
    const size_t Root = strlen(RomDirectory);
    if (LastGame_Read(Path) != ESP_OK || strncmp(Path, RomDirectory, Root) || Path[Root] != '/') return 0;
    char *pFolder = Path + Root + 1, *pSlash = strchr(pFolder, '/');
    if (!pSlash) return 0;
    *pSlash = '\0';
    for (size_t I = 0; I < Catalog.Count; ++I)
        if (Catalog.pEntries[I].Directory && !Catalog.pEntries[I].Cart && !strcasecmp(Catalog.pEntries[I].pName, pFolder)) return I;
    return 0; /* that console's core or folder is gone */
}

/* Switching cores resets this chip, and the folder the game was picked in with it.
 * The switch's record still has the game's path: open there instead of at the root. */
static void ResumeAt(const char *pPath)
{
    const size_t Root = strlen(RomDirectory);
    if (strncmp(pPath, RomDirectory, Root) || pPath[Root] != '/' || strlen(pPath) >= kPathSize) return;
    const char *pName = strrchr(pPath, '/');
    snprintf(CurrentDirectory, sizeof(CurrentDirectory), "%.*s", (int)(pName - pPath), pPath);
    snprintf(ResumeName, sizeof(ResumeName), "%s", pName + 1);
}

static esp_err_t OpenCatalog(size_t *pCount)
{
    esp_err_t Result = ReadCatalog(pCount, true);
    /* A card that couldn't be read keeps the name for the next try. */
    if (Result != ESP_OK || !ResumeName[0]) return Result;
    /* A big folder opens as letter ranges: go on to the one with the game. */
    const unsigned B = Bucket(ResumeName);
    for (size_t I = 0; I < Catalog.Count; ++I)
        if (Catalog.pEntries[I].Range && Catalog.pEntries[I].Lo <= B && B <= Catalog.pEntries[I].Hi) {
            Range.Active = true; Range.Lo = Catalog.pEntries[I].Lo; Range.Hi = Catalog.pEntries[I].Hi;
            Result = ReadCatalog(pCount, false);
            if (Result != ESP_OK) { Range.Active = false; return Result; }
            break;
        }
    for (size_t I = 0; I < Catalog.Count; ++I)
        if (!Catalog.pEntries[I].Directory && !strcmp(NameAt(I), ResumeName)) { Remember(I); break; }
    ResumeName[0] = '\0';
    return ESP_OK;
}

static size_t Restore(void)
{
    for (unsigned Slot = 0; Slot < 8; ++Slot)
        if (Locations[Slot].Recent==RecentView && Locations[Slot].Range==RangeKey() && !strcmp(Locations[Slot].Directory, CurrentDirectory))
            for (size_t I = 0; I < Catalog.Count; ++I)
                if (!strcmp(Locations[Slot].Name, Catalog.pEntries[I].pPath ? Catalog.pEntries[I].pPath : NameAt(I))) return I;
    return AtRoot() && !CartView && !RecentView ? LastConsole() : 0;
}

static bool RomPath(size_t Index, char *Path, size_t Size)
{
    if(Index>=Catalog.Count || IsDirectory(Index)) return false;
    int Length=Catalog.pEntries[Index].pPath ? snprintf(Path,Size,"%s",Catalog.pEntries[Index].pPath) :
        snprintf(Path,Size,"%s/%s",CurrentDirectory,NameAt(Index));
    return Length>=0 && (size_t)Length<Size;
}

static esp_err_t StartIndex(size_t Index)
{
    char Path[kPathSize];
    if (!RomPath(Index,Path,sizeof(Path))) return ESP_ERR_INVALID_ARG;
    return VirtualCart_Start(Path);
}

static bool ArtPath(size_t Index, char *Path, size_t Size)
{
    char Rom[kPathSize];
    if (!RomPath(Index,Rom,sizeof(Rom))) return false;
    if (CartStore_IsCartPath(Rom)) {
        /* Cart games, and the cart's own game ("/cart/.cartridge/<name>"): art copied off the cartridge. */
        const char *pName = CartStore_IsOwnGamePath(Rom) ? Rom + sizeof(CART_STORE_OWN_ROOT) : Rom + sizeof(CART_STORE_ROOT);
        const int Length = snprintf(Path, Size, "%s/%s.cma", CART_STORE_ART_ROOT, pName);
        return Length >= 0 && (size_t)Length < Size;
    }
    if (strncmp(Rom,RomDirectory,strlen(RomDirectory))) return false;
    const int Length = snprintf(Path, Size, "/sdcard/CHROMAGIC/ART%s.cma", Rom+strlen(RomDirectory));
    return Length >= 0 && (size_t)Length < Size;
}

static bool VideoPath(size_t Index, char *Path, size_t Size)
{
    char Rom[kPathSize];
    if (!RomPath(Index,Rom,sizeof(Rom)) || strncmp(Rom,RomDirectory,strlen(RomDirectory))) return false;
    const int Length = snprintf(Path, Size, "/sdcard/CHROMAGIC/VIDEO%s.cmv", Rom+strlen(RomDirectory));
    return Length >= 0 && (size_t)Length < Size;
}

static RomPlatform_t FolderPlatform(size_t Index)
{
    if (!IsDirectory(Index) || CartView) return kRomPlatformUnknown;
    if (Catalog.pEntries[Index].Cart) return kRomPlatformCart;
    /* Use the top-level system, so every range/nested folder inherits it. */
    const char *Name = AtRoot() ? NameAt(Index) : CurrentDirectory + strlen(RomDirectory) + 1;
    const size_t Length = strcspn(Name, "/");
    if (Length == 2 && strncasecmp(Name, "GB", 2) == 0) return kRomPlatformGB;
    if (Length == 3 && strncasecmp(Name, "GBC", 3) == 0) return kRomPlatformGBC;
    if (Length == 2 && strncasecmp(Name, "GG", 2) == 0) return kRomPlatformGG;
    if (Length == 3 && strncasecmp(Name, "SMS", 3) == 0) return kRomPlatformSMS;
    if (Length == 2 && strncasecmp(Name, "SG", 2) == 0) return kRomPlatformSG;
    if (Length == 3 && strncasecmp(Name, "NES", 3) == 0) return kRomPlatformNES;
    if (Length == 4 && strncasecmp(Name, "LYNX", 4) == 0) return kRomPlatformLynx;
    if (Length == 3 && strncasecmp(Name, "A26", 3) == 0) return kRomPlatformA26;
    if (Length == 7 && strncasecmp(Name, "ARDUBOY", 7) == 0) return kRomPlatformAB;
    if (Length == 3 && strncasecmp(Name, "CH8", 3) == 0) return kRomPlatformCH8;
    if (Length == 3 && strncasecmp(Name, "A78", 3) == 0) return kRomPlatformA78;
    if (Length == 3 && strncasecmp(Name, "A52", 3) == 0) return kRomPlatformA52;
    if (Length == 3 && strncasecmp(Name, "NGP", 3) == 0) return kRomPlatformNGP;
    if (Length == 5 && strncasecmp(Name, "PICO8", 5) == 0) return kRomPlatformP8;
    return kRomPlatformUnknown;
}

static esp_err_t CheatMenu(CheatAction_t Action, size_t Index, CheatView_t *View)
{
    char Path[kPathSize];
    if(Action == kCheatOpen) {
        if(Index >= Catalog.Count || IsDirectory(Index)) return ESP_ERR_INVALID_ARG;
        if(!RomPath(Index,Path,sizeof(Path))) return ESP_ERR_INVALID_SIZE;
    }
    return Cheats_Menu(Action,Action==kCheatOpen?Path:NULL,Action==kCheatOpen?0:Index,View);
}

static const RomBrowserDataSource_t Source = {
    .Open = OpenCatalog, .NameAt = NameAt, .Close = CloseCatalog, .Start = StartRom,
    .IsDirectory = IsDirectory, .Enter = EnterDirectory, .Parent = ParentDirectory,
    .AtRoot = AtRoot, .Remember = Remember, .Restore = Restore, .ArtPath = ArtPath,
    .FolderPlatform = FolderPlatform, .VideoPath = VideoPath,
    .Cheats = CheatMenu, .CloseCheats = Cheats_Close, .RomPath = RomPath,
    .StartIndex = StartIndex,
};

const RomBrowserDataSource_t *RomBrowser_GetDataSource(void) { return &Source; }

esp_err_t RomBrowser_Init(void)
{
    /* Before BootResume_Run takes the record. A cartridge game's path isn't in the library. */
    char Path[LAST_GAME_PATH_SIZE];
    if (CoreSwitch_PeekPending(Path, sizeof(Path)) && LastGame_ValidPath(Path)) ResumeAt(Path);
    RomBrowserUI_RegisterDataSource(&Source);
    return ESP_OK;
}
