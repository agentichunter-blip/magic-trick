#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "rom_browser.h"
#include "rom_browser_ui.h"
#include "sd_card.h"
#include "recent_games.h"
#include "last_game.h"
#include "nvs.h"
#include "core_switch.h"

static RomBrowserDataSource_t Source;
static RecentGames_t History[3];
static char CheatPath[320];
/* The last game played, as kept in flash (none: nothing played yet). */
static const char *pLastGame;
esp_err_t LastGame_Read(char Path[LAST_GAME_PATH_SIZE]) {
    Path[0]='\0';
    if (!pLastGame) return ESP_ERR_NVS_NOT_FOUND;
    snprintf(Path,LAST_GAME_PATH_SIZE,"%s",pLastGame); return ESP_OK;
}
bool LastGame_ValidPath(const char *Path) { return !strstr(Path,"/../"); }
/* The game a core switch is carrying, as kept in flash (none: an ordinary start). */
static const char *pSwitchGame;
bool CoreSwitch_PeekPending(char *Path, size_t Size) { snprintf(Path,Size,"%s",pSwitchGame ? pSwitchGame : ""); return pSwitchGame != NULL; }
/* The chip restarts with this game on its way; the browser's memory is gone. */
static void SwitchTo(const char *Path) { Source.Close(); pSwitchGame=Path; assert(RomBrowser_Init()==ESP_OK); pSwitchGame=NULL; }
/* The installer's core record: the Atari core in a slot or not. */
static bool AtariInstalled;
bool CoreSwitch_Installed(CoreSystem_t System) { return (System != kCoreSystem_Atari && System != kCoreSystem_NGP) || AtariInstalled; }
esp_err_t RecentGames_Read(RecentSystem_t System,RecentGames_t *Games) { assert(System==kRecentGB || System==kRecentGBC || System==kRecentGG || System==kRecentNGP); if(System==kRecentNGP) *Games=(RecentGames_t){0}; else *Games=History[System-1]; return ESP_OK; }
static bool Mounted;
static unsigned Mounts, Unmounts, Starts;
static esp_err_t MountResult;
static char StartedPath[320];

void RomBrowserUI_RegisterDataSource(const RomBrowserDataSource_t *pSource) { Source = *pSource; }
esp_err_t SDCard_Mount(sdmmc_card_t **ppCard) {
    assert(!Mounted);
    if (MountResult != ESP_OK) return MountResult;
    Mounted = true; ++Mounts; *ppCard = (sdmmc_card_t *)&Mounted;
    return ESP_OK;
}
esp_err_t SDCard_Unmount(sdmmc_card_t *pCard) {
    assert(Mounted && pCard == (sdmmc_card_t *)&Mounted);
    Mounted = false; ++Unmounts; return ESP_OK;
}
bool SDCard_IsVirtual(void) { return false; }
void SDCard_TuneWrite(FILE *pFile) { (void)pFile; }
bool OSD_IsVisible(void) { return false; }
esp_err_t FPGA_Tx_PulseButtons(uint16_t Buttons) { assert(false); return ESP_FAIL; }
esp_err_t VirtualCart_Start(const char *pPath) {
    assert(!Mounted && Mounts == Unmounts);
    ++Starts; snprintf(StartedPath, sizeof(StartedPath), "%s", pPath);
    return ESP_OK;
}
static void FileAt(const char *pName) {
    FILE *pFile = fopen(pName, "wb"); assert(pFile); assert(fclose(pFile) == 0);
}
static void Row(size_t Index, const char *pName, bool Directory) {
    if (!Source.NameAt(Index) || strcmp(Source.NameAt(Index), pName)) fprintf(stderr, "row %zu: want \"%s\" got \"%s\"\n", Index, pName, Source.NameAt(Index) ? Source.NameAt(Index) : "(none)");
    assert(strcmp(Source.NameAt(Index), pName) == 0);
    assert(Source.IsDirectory(Index) == Directory);
}

int main(void) {
    assert(mkdir(ROM_BROWSER_ROOT, 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/Empty.folder", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/Japan.v1", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/Japan.v1/Deeper", 0700) == 0);
    FileAt(ROM_BROWSER_ROOT "/Pokemon.gbc");
    FileAt(ROM_BROWSER_ROOT "/Pokemon.sav");
    FileAt(ROM_BROWSER_ROOT "/._Pokemon.gbc");
    FileAt(ROM_BROWSER_ROOT "/.DS_Store");
    assert(mkdir(ROM_BROWSER_ROOT "/.hidden", 0700) == 0);
    FileAt(ROM_BROWSER_ROOT "/Japan.v1/Pokemon.gbc");
    FileAt(ROM_BROWSER_ROOT "/Japan.v1/Pokemon.rtc");
    FileAt(ROM_BROWSER_ROOT "/Japan.v1/Deeper/Pokemon.gbc");
    assert(RomBrowser_Init() == ESP_OK);
    size_t Count = 0, Selected = 99;
    assert(Source.AtRoot());
    assert(Source.Open(&Count) == ESP_OK && Count == 3);
    Row(0, "Empty.folder", true); Row(1, "Japan.v1", true); Row(2, "Pokemon.gbc", false);
    /* Just powered on: the list keeps its order and opens on the last game's folder. */
    assert(Source.Restore() == 0);
    pLastGame = ROM_BROWSER_ROOT "/japan.v1/Deeper/Pokemon.gbc"; assert(Source.Restore() == 1);
    Row(0, "Empty.folder", true); Row(1, "Japan.v1", true); Row(2, "Pokemon.gbc", false);
    pLastGame = ROM_BROWSER_ROOT "/Removed/Pokemon.gbc"; assert(Source.Restore() == 0);
    pLastGame = ROM_BROWSER_ROOT "/Japan/Pokemon.gbc"; assert(Source.Restore() == 0);
    pLastGame = ROM_BROWSER_ROOT "/Pokemon.gbc"; assert(Source.Restore() == 0);
    pLastGame = "/elsewhere/Japan.v1/Pokemon.gbc"; assert(Source.Restore() == 0);
    /* A row picked since then wins; inside a folder the last game doesn't matter. */
    pLastGame = ROM_BROWSER_ROOT "/Japan.v1/Pokemon.gbc";
    Source.Remember(0); assert(Source.Restore() == 0);
    assert(Source.Enter(1, &Count) == ESP_OK && Source.Restore() == 0);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Selected == 1 && Count == 3);
    assert(Source.Enter(2, &Count) == ESP_ERR_INVALID_ARG);
    assert(Source.Parent(&Count, &Selected) == ESP_ERR_INVALID_ARG);
    assert(Source.Enter(0, &Count) == ESP_OK && Count == 0 && !Source.AtRoot());
    assert(Starts == 0 && !Mounted);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 3 && Selected == 0);
    assert(Source.Enter(1, &Count) == ESP_OK && Count == 2);
    Row(0, "Deeper", true); Row(1, "Pokemon.gbc", false);
    Source.Remember(1);
    char Art[320];
    assert(Source.ArtPath(1, Art, sizeof(Art)));
    assert(!strcmp(Art, "/sdcard/CHROMAGIC/ART/Japan.v1/Pokemon.gbc.cma"));
    assert(!Source.ArtPath(0, Art, sizeof(Art)) && !Source.ArtPath(1, Art, 4));
    Source.Close();
    assert(!Source.AtRoot() && Source.NameAt(0) == NULL && !Mounted);
    assert(Source.Open(&Count) == ESP_OK && Count == 2);
    Row(0, "Deeper", true); Row(1, "Pokemon.gbc", false);
    assert(Source.Restore() == 1);
    assert(Source.Start(Source.NameAt(1)) == ESP_OK);
    assert(strcmp(StartedPath, ROM_BROWSER_ROOT "/Japan.v1/Pokemon.gbc") == 0);
    assert(Source.Enter(0, &Count) == ESP_OK && Count == 1);
    for (unsigned Reopen = 0; Reopen < 3; ++Reopen) {
        Source.Close();
        assert(!Source.AtRoot() && Source.NameAt(0) == NULL && !Mounted);
        assert(Source.Open(&Count) == ESP_OK && Count == 1);
        Row(0, "Pokemon.gbc", false);
    }
    assert(Source.Start(Source.NameAt(0)) == ESP_OK);
    assert(strcmp(StartedPath, ROM_BROWSER_ROOT "/Japan.v1/Deeper/Pokemon.gbc") == 0);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 2 && Selected == 0);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 3 && Selected == 1);
    assert(Source.AtRoot());
    assert(Source.Start(Source.NameAt(2)) == ESP_OK);
    assert(strcmp(StartedPath, ROM_BROWSER_ROOT "/Pokemon.gbc") == 0 && Starts == 3);

    /* After a core switch the list opens in the game's folder, on the game; B goes up as usual. */
    SwitchTo(ROM_BROWSER_ROOT "/Japan.v1/Deeper/Pokemon.gbc");
    assert(Source.Open(&Count) == ESP_OK && Count == 1 && !Source.AtRoot());
    Row(0, "Pokemon.gbc", false); assert(Source.Restore() == 0);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 2 && Selected == 0);
    Source.Remember(0);
    SwitchTo(ROM_BROWSER_ROOT "/Japan.v1/Pokemon.gbc");
    /* An unreadable card at first: the next try still opens there. */
    MountResult = ESP_ERR_NOT_FOUND; assert(Source.Open(&Count) == ESP_ERR_NOT_FOUND); MountResult = ESP_OK;
    assert(Source.Open(&Count) == ESP_OK && Count == 2 && Source.Restore() == 1);
    /* Only the first time: a row picked since then wins. */
    Source.Remember(0); assert(Source.Open(&Count) == ESP_OK && Count == 2 && Source.Restore() == 0);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 3 && Selected == 1 && Source.AtRoot());
    /* A game right in the library folder; a game or folder that's gone; paths outside the library. */
    SwitchTo(ROM_BROWSER_ROOT "/Pokemon.gbc");
    assert(Source.Open(&Count) == ESP_OK && Count == 3 && Source.AtRoot() && Source.Restore() == 2);
    Source.Remember(0);
    SwitchTo(ROM_BROWSER_ROOT "/Japan.v1/Deeper/Gone.gbc");
    assert(Source.Open(&Count) == ESP_OK && Count == 1 && !Source.AtRoot() && Source.Restore() == 0);
    SwitchTo(ROM_BROWSER_ROOT "/Gone/Pokemon.gbc");
    assert(Source.Open(&Count) == ESP_OK && Count == 3 && Source.AtRoot() && Source.Restore() == 0);
    SwitchTo("/cart/Pokemon.gbc"); assert(Source.Open(&Count) == ESP_OK && Count == 3 && Source.AtRoot());
    SwitchTo(ROM_BROWSER_ROOT "/../Pokemon.gbc"); assert(Source.Open(&Count) == ESP_OK && Count == 3 && Source.AtRoot());

    MountResult = ESP_ERR_INVALID_STATE;
    assert(Source.Enter(1, &Count) == ESP_ERR_INVALID_STATE);
    assert(!Mounted && Starts == 3);
    MountResult = ESP_ERR_NOT_FOUND;
    assert(Source.Open(&Count) == ESP_ERR_NOT_FOUND);
    MountResult = ESP_OK;
    assert(Source.Open(&Count) == ESP_OK && Count == 2);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Selected == 1);
    assert(rmdir(ROM_BROWSER_ROOT "/Empty.folder") == 0);
    assert(Source.Enter(0, &Count) == ESP_FAIL);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 2);
    assert(Source.Enter(0, &Count) == ESP_OK);
    Source.Close();
    assert(!Source.AtRoot() && Source.NameAt(0) == NULL);
    MountResult = ESP_ERR_INVALID_STATE;
    assert(Source.Open(&Count) == ESP_ERR_INVALID_STATE && !Source.AtRoot());
    MountResult = ESP_OK;
    assert(Source.Open(&Count) == ESP_OK && Count == 2);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Source.AtRoot());

    char Folder[512], LongRom[512], ShortRom[512];
    char Name[181]; memset(Name, 'x', 180); Name[180] = '\0';
    snprintf(Folder, sizeof(Folder), "%s/%s", ROM_BROWSER_ROOT, Name);
    assert(mkdir(Folder, 0700) == 0);
    char LongName[256];
    const size_t Stem = 315 - strlen(Folder) - 1 - strlen(".gb");
    assert(Stem > 0 && Stem + 4 < sizeof(LongName));
    memset(LongName, 'L', Stem); strcpy(LongName + Stem, ".gb");
    snprintf(LongRom, sizeof(LongRom), "%s/%s", Folder, LongName);
    assert(strlen(LongRom) == 315);
    snprintf(ShortRom, sizeof(ShortRom), "%s/a.gb", Folder);
    FileAt(LongRom); FileAt(ShortRom);
    assert(Source.Open(&Count) == ESP_OK && Count == 3);
    assert(Source.Enter(1, &Count) == ESP_OK && Count == 1);
    Row(0, "a.gb", false);
    assert(Source.Start(Source.NameAt(0)) == ESP_OK && strcmp(StartedPath, ShortRom) == 0);
    Source.Close();
    assert(unlink(LongRom) == 0 && unlink(ShortRom) == 0 && rmdir(Folder) == 0);
    assert(!Source.AtRoot());
    assert(Source.Open(&Count) == ESP_OK && Count == 2 && Source.AtRoot());
    assert(mkdir(Folder, 0700) == 0);
    assert(Source.Open(&Count) == ESP_OK && Count == 3);
    assert(Source.Enter(1, &Count) == ESP_OK && Count == 0);
    Source.Close();
    assert(rmdir(Folder) == 0);
    FileAt(Folder);
    assert(Source.Open(&Count) == ESP_OK && Count == 2 && Source.AtRoot());
    assert(unlink(Folder) == 0);
    Source.Close();
    assert(unlink(ROM_BROWSER_ROOT "/Pokemon.gbc") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/Pokemon.sav") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/._Pokemon.gbc") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/.DS_Store") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/.hidden") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/Japan.v1/Pokemon.gbc") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/Japan.v1/Pokemon.rtc") == 0);
    assert(unlink(ROM_BROWSER_ROOT "/Japan.v1/Deeper/Pokemon.gbc") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/Japan.v1/Deeper") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/Japan.v1") == 0);
    for (unsigned I = 0; I < 2000; ++I) {
        char Path[320]; snprintf(Path, sizeof(Path), "%s/Game_%04u.gb", ROM_BROWSER_ROOT, I);
        FileAt(Path);
        snprintf(Path, sizeof(Path), "%s/._Game_%04u.gb", ROM_BROWSER_ROOT, I);
        FileAt(Path);
    }
    /* Over the list limit, all under one letter: a single "G" range holding them all. */
    assert(Source.Open(&Count) == ESP_OK && Count == 1 && Source.AtRoot());
    Row(0, "G", true);
    assert(Source.Enter(0, &Count) == ESP_OK && Count == 2000 && !Source.AtRoot());
    Row(0, "Game_0000.gb", false); Row(1999, "Game_1999.gb", false);
    Source.Remember(1955); Source.Close();
    assert(Source.Open(&Count) == ESP_OK && Count == 2000 && Source.Restore() == 1955);
    assert(Source.Parent(&Count, &Selected) == ESP_OK && Count == 1 && Selected == 0 && Source.AtRoot());
    Source.Close();
    for (unsigned I = 0; I < 2000; ++I) {
        char Path[320]; snprintf(Path, sizeof(Path), "%s/Game_%04u.gb", ROM_BROWSER_ROOT, I);
        assert(unlink(Path) == 0);
        snprintf(Path, sizeof(Path), "%s/._Game_%04u.gb", ROM_BROWSER_ROOT, I);
        assert(unlink(Path) == 0);
    }
    assert(mkdir(ROM_BROWSER_ROOT "/gb", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/GBC", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/gb/0-F", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/gb/0-F/Nested", 0700) == 0);
    assert(mkdir(ROM_BROWSER_ROOT "/GBC/M-R", 0700) == 0);
    FileAt(ROM_BROWSER_ROOT "/gb/0-F/Game.gb");
    /* A system folder whose core isn't installed is hidden at the root. */
    assert(mkdir(ROM_BROWSER_ROOT "/A78", 0700) == 0);
    assert(Source.Open(&Count) == ESP_OK && Count == 2);
    AtariInstalled = true;
    assert(Source.Open(&Count) == ESP_OK && Count == 3 && Source.FolderPlatform(0) == kRomPlatformA78);
    /* Neo Geo Pocket: the folder, its two extensions, and a BIOS dump that is no game. */
    assert(mkdir(ROM_BROWSER_ROOT "/NGP", 0700) == 0);
    FileAt(ROM_BROWSER_ROOT "/NGP/Mono.ngp"); FileAt(ROM_BROWSER_ROOT "/NGP/Color.ngc");
    FileAt(ROM_BROWSER_ROOT "/NGP/[BIOS] System.ngc"); FileAt(ROM_BROWSER_ROOT "/NGP/ngpcbios.rom");
    assert(Source.Open(&Count) == ESP_OK && Count == 4);
    size_t Ngp = 0;
    while (Ngp < Count && Source.FolderPlatform(Ngp) != kRomPlatformNGP) ++Ngp;
    assert(Ngp < Count && Source.Enter(Ngp, &Count) == ESP_OK && Count == 2);
    assert(!strcmp(Source.NameAt(0), "Color.ngc") && !strcmp(Source.NameAt(1), "Mono.ngp"));
    size_t Back;
    assert(Source.Parent(&Count, &Back) == ESP_OK && Count == 4);
    assert(!unlink(ROM_BROWSER_ROOT "/NGP/Mono.ngp") && !unlink(ROM_BROWSER_ROOT "/NGP/Color.ngc") &&
           !unlink(ROM_BROWSER_ROOT "/NGP/[BIOS] System.ngc") && !unlink(ROM_BROWSER_ROOT "/NGP/ngpcbios.rom") &&
           !rmdir(ROM_BROWSER_ROOT "/NGP"));
    AtariInstalled = false;
    assert(rmdir(ROM_BROWSER_ROOT "/A78") == 0);
    assert(Source.Open(&Count) == ESP_OK && Count == 2);
    assert(Source.FolderPlatform(0) == kRomPlatformGB);
    assert(Source.FolderPlatform(1) == kRomPlatformGBC);
    assert(Source.FolderPlatform(99) == kRomPlatformUnknown);
    assert(Source.Enter(0, &Count) == ESP_OK && Count == 1);
    assert(Source.FolderPlatform(0) == kRomPlatformGB);
    assert(Source.Enter(0, &Count) == ESP_OK && Count == 2);
    assert(Source.FolderPlatform(0) == kRomPlatformGB);
    assert(Source.FolderPlatform(1) == kRomPlatformUnknown);
    assert(Source.Parent(&Count, &Selected) == ESP_OK);
    assert(Source.Parent(&Count, &Selected) == ESP_OK);
    assert(Source.Enter(1, &Count) == ESP_OK && Count == 1);
    assert(Source.FolderPlatform(0) == kRomPlatformGBC);
    assert(Source.Parent(&Count, &Selected) == ESP_OK);
    assert(Source.FolderPlatform(0) == kRomPlatformGB);
    Source.Close();
    /* Recent is first, newest-first across real folders, and keeps full paths
     * even when two games have identical filenames. */
    FileAt(ROM_BROWSER_ROOT "/gb/0-F/Nested/Game.gb");
    FileAt(ROM_BROWSER_ROOT "/GBC/M-R/Color.gbc");
    FileAt(ROM_BROWSER_ROOT "/gb/0-F/Game (Demo).gb");
    History[0].Count=4;
    strcpy(History[0].Paths[0],ROM_BROWSER_ROOT "/gb/0-F/Nested/Game.gb");
    strcpy(History[0].Paths[1],ROM_BROWSER_ROOT "/gb/0-F/Game.gb");
    strcpy(History[0].Paths[2],ROM_BROWSER_ROOT "/gb/Missing.gb");
    strcpy(History[0].Paths[3],ROM_BROWSER_ROOT "/gb/0-F/Game (Demo).gb");
    History[1].Count=1; strcpy(History[1].Paths[0],ROM_BROWSER_ROOT "/GBC/M-R/Color.gbc");
    assert(Source.Open(&Count)==ESP_OK && Count==2);
    assert(Source.Enter(0,&Count)==ESP_OK && Count==2);
    Row(0,"Recent",true); Row(1,"0-F",true);
    assert(Source.FolderPlatform(0)==kRomPlatformGB && !Source.RomPath(0,Art,sizeof(Art)));
    assert(Source.Enter(0,&Count)==ESP_OK && Count==2);
    Row(0,"Game.gb",false); Row(1,"Game.gb",false);
    assert(Source.RomPath(0,Art,sizeof(Art)) && !strcmp(Art,History[0].Paths[0]));
    assert(Source.RomPath(1,Art,sizeof(Art)) && !strcmp(Art,History[0].Paths[1]));
    assert(Source.StartIndex(0)==ESP_OK && !strcmp(StartedPath,History[0].Paths[0]));
    assert(Source.StartIndex(1)==ESP_OK && !strcmp(StartedPath,History[0].Paths[1]));
    assert(Source.ArtPath(0,Art,sizeof(Art)) && !strcmp(Art,"/sdcard/CHROMAGIC/ART/gb/0-F/Nested/Game.gb.cma"));
    assert(Source.VideoPath(1,Art,sizeof(Art)) && !strcmp(Art,"/sdcard/CHROMAGIC/VIDEO/gb/0-F/Game.gb.cmv"));
    CheatView_t View;
    assert(Source.Cheats(kCheatOpen,0,&View)==ESP_ERR_NOT_FOUND && !strcmp(CheatPath,History[0].Paths[0]));
    Source.Remember(1); Source.Close();
    assert(Source.Open(&Count)==ESP_OK && Count==2 && Source.Restore()==1);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==2 && Selected==0);
    Row(0,"Recent",true);
    assert(Source.Enter(1,&Count)==ESP_OK && Count==2); /* physical range still works */
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Selected==1);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==2);
    assert(Source.Enter(1,&Count)==ESP_OK && Count==2);
    Row(0,"Recent",true); assert(Source.FolderPlatform(0)==kRomPlatformGBC);
    assert(Source.Enter(0,&Count)==ESP_OK && Count==1); Row(0,"Color.gbc",false);
    assert(Source.StartIndex(0)==ESP_OK && !strcmp(StartedPath,History[1].Paths[0]));
    assert(unlink(ROM_BROWSER_ROOT "/GBC/M-R/Color.gbc")==0);
    Source.Close(); assert(Source.Open(&Count)==ESP_OK && Count==0);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==1); Row(0,"M-R",true);
    assert(Source.Parent(&Count,&Selected)==ESP_OK);
    Source.Close();
    assert(unlink(ROM_BROWSER_ROOT "/gb/0-F/Nested/Game.gb")==0);
    assert(unlink(ROM_BROWSER_ROOT "/gb/0-F/Game (Demo).gb")==0);
    memset(History,0,sizeof(History));
    assert(unlink(ROM_BROWSER_ROOT "/gb/0-F/Game.gb") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/gb/0-F/Nested") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/gb/0-F") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/gb") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/GBC/M-R") == 0);
    assert(rmdir(ROM_BROWSER_ROOT "/GBC") == 0);
    /* Game Gear has its own Recent row in the GG folder. */
    assert(mkdir(ROM_BROWSER_ROOT "/GG",0700)==0 && mkdir(ROM_BROWSER_ROOT "/GG/S",0700)==0);
    FileAt(ROM_BROWSER_ROOT "/GG/S/Sonic.gg");
    History[2].Count=1; strcpy(History[2].Paths[0],ROM_BROWSER_ROOT "/GG/S/Sonic.gg");
    assert(Source.Open(&Count)==ESP_OK && Count==1); Row(0,"GG",true);
    assert(Source.Enter(0,&Count)==ESP_OK && Count==2);
    Row(0,"Recent",true); Row(1,"S",true); assert(Source.FolderPlatform(0)==kRomPlatformGG);
    assert(Source.Enter(0,&Count)==ESP_OK && Count==1); Row(0,"Sonic.gg",false);
    assert(Source.StartIndex(0)==ESP_OK && !strcmp(StartedPath,History[2].Paths[0]));
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==2 && Selected==0);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==1);
    Source.Close(); memset(History,0,sizeof(History));
    assert(unlink(ROM_BROWSER_ROOT "/GG/S/Sonic.gg")==0);
    assert(rmdir(ROM_BROWSER_ROOT "/GG/S")==0 && rmdir(ROM_BROWSER_ROOT "/GG")==0);
    /* Filter metadata-tagged demos/kiosks, without hiding similarly named full games. */
    const char *Demos[]={"Game (Demo).gb","Game (Kiosk).gbc","Game [dEmO].gb","Game (Demo v2).gbc"};
    for(unsigned I=0;I<4;++I) { char P[320]; snprintf(P,sizeof(P),"%s/%s",ROM_BROWSER_ROOT,Demos[I]); FileAt(P); }
    FileAt(ROM_BROWSER_ROOT "/Demolition Man (World).gb");
    assert(Source.Open(&Count)==ESP_OK && Count==1); Row(0,"Demolition Man (World).gb",false);
    Source.Close();
    for(unsigned I=0;I<4;++I) { char P[320]; snprintf(P,sizeof(P),"%s/%s",ROM_BROWSER_ROOT,Demos[I]); assert(unlink(P)==0); }
    assert(unlink(ROM_BROWSER_ROOT "/Demolition Man (World).gb")==0);
    /* BIOS dumps must not become game entries; the filter is only a leading
     * tag on files, so similarly named games and directories stay accessible. */
    const char *BiosFiles[] = {
        ROM_BROWSER_ROOT "/[BIOS] Nintendo Game Boy Pocket Boot ROM (World).gb",
        ROM_BROWSER_ROOT "/[bIoS] Nintendo Game Boy Color Boot ROM (World).GBC",
        ROM_BROWSER_ROOT "/[BIOS].gb",
    };
    for (unsigned I=0;I<sizeof(BiosFiles)/sizeof(BiosFiles[0]);++I) FileAt(BiosFiles[I]);
    FileAt(ROM_BROWSER_ROOT "/Bio Sensor.gb");
    FileAt(ROM_BROWSER_ROOT "/Game [BIOS] Mode.gbc");
    assert(mkdir(ROM_BROWSER_ROOT "/[BIOS] Reference",0700)==0);
    FileAt(ROM_BROWSER_ROOT "/[BIOS] Reference/Playable.gb");
    FileAt(ROM_BROWSER_ROOT "/[BIOS] Reference/[BIOS] Stub.gb");
    assert(Source.Open(&Count)==ESP_OK && Count==3);
    Row(0,"[BIOS] Reference",true); Row(1,"Bio Sensor.gb",false); Row(2,"Game [BIOS] Mode.gbc",false);
    assert(Source.Enter(0,&Count)==ESP_OK && Count==1);
    Row(0,"Playable.gb",false);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==3 && Selected==0);
    Source.Close();
    for (unsigned I=0;I<sizeof(BiosFiles)/sizeof(BiosFiles[0]);++I) {
        assert(access(BiosFiles[I],F_OK)==0); /* hidden, never deleted */
        assert(unlink(BiosFiles[I])==0);
    }
    assert(unlink(ROM_BROWSER_ROOT "/Bio Sensor.gb")==0);
    assert(unlink(ROM_BROWSER_ROOT "/Game [BIOS] Mode.gbc")==0);
    assert(unlink(ROM_BROWSER_ROOT "/[BIOS] Reference/Playable.gb")==0);
    assert(unlink(ROM_BROWSER_ROOT "/[BIOS] Reference/[BIOS] Stub.gb")==0);
    assert(rmdir(ROM_BROWSER_ROOT "/[BIOS] Reference")==0);
    FileAt(ROM_BROWSER_ROOT "/Sonic Chaos.GG");
    FileAt(ROM_BROWSER_ROOT "/._Sonic Chaos.GG");
    FileAt(ROM_BROWSER_ROOT "/[BIOS] Gear.gg");
    assert(Source.Open(&Count)==ESP_OK && Count==1);
    Row(0,"Sonic Chaos.GG",false);
    assert(Source.ArtPath(0,Art,sizeof(Art)));
    assert(!strcmp(Art,"/sdcard/CHROMAGIC/ART/Sonic Chaos.GG.cma"));
    assert(Source.VideoPath(0,Art,sizeof(Art)));
    assert(!strcmp(Art,"/sdcard/CHROMAGIC/VIDEO/Sonic Chaos.GG.cmv"));
    CheatView_t ggView={0};
    assert(Source.Cheats(kCheatOpen,0,&ggView)==ESP_ERR_NOT_FOUND);
    assert(!strcmp(CheatPath,ROM_BROWSER_ROOT "/Sonic Chaos.GG"));
    assert(Source.Start("Sonic Chaos.GG")==ESP_OK);
    assert(!strcmp(StartedPath,ROM_BROWSER_ROOT "/Sonic Chaos.GG"));
    Source.Close();
    assert(!unlink(ROM_BROWSER_ROOT "/Sonic Chaos.GG"));
    assert(!unlink(ROM_BROWSER_ROOT "/._Sonic Chaos.GG"));
    assert(!unlink(ROM_BROWSER_ROOT "/[BIOS] Gear.gg"));
    assert(mkdir(ROM_BROWSER_ROOT "/GG",0700)==0);
    assert(Source.Open(&Count)==ESP_OK && Count==1);
    assert(Source.FolderPlatform(0)==kRomPlatformGG);
    Source.Close();
    assert(rmdir(ROM_BROWSER_ROOT "/GG")==0);

    /* A folder over the 600-game list limit shows letter ranges (at most 400 games
     * each unless one letter has more); entering a range lists only its games. */
    assert(mkdir(ROM_BROWSER_ROOT "/Big",0700)==0);
    assert(mkdir(ROM_BROWSER_ROOT "/Big/Hacks",0700)==0);
    char BigName[512];
    for (unsigned I=0;I<1000;++I) {
        const char Letter = I<100 ? '9' : I<400 ? 'S' : (char)('a' + (I-400)%18);   /* lower case: titles are upper-cased */
        snprintf(BigName,sizeof(BigName),ROM_BROWSER_ROOT "/Big/%c%03u game.gb",Letter,I);
        FileAt(BigName);
    }
    assert(Source.Open(&Count)==ESP_OK && Count==1);
    assert(Source.Enter(0,&Count)==ESP_OK && !Source.AtRoot());
    const size_t Ranges=Count;
    Row(Ranges-1,"Hacks",true);                       /* ranges first, then real folders */
    assert(Ranges>=4 && Ranges<=6);
    assert(Source.NameAt(0)[0]=='0');
    size_t Total=0;
    char Labels[8][8];
    char Previous=0;
    for (size_t R=0;R+1<Ranges;++R) {
        assert(Source.IsDirectory(R));
        snprintf(Labels[R],sizeof(Labels[R]),"%s",Source.NameAt(R));
        assert(Labels[R][0]>Previous); Previous=Labels[R][0];
        assert(Source.Enter(R,&Count)==ESP_OK && Count>0 && !Source.AtRoot());
        assert(Count<=400 || !strcmp(Labels[R],"S"));
        const char Lo=Labels[R][0]=='0' ? '0' : Labels[R][0], Hi=Labels[R][1]=='-' ? Labels[R][2] : Labels[R][0];
        for (size_t I=0;I<Count;++I) {
            assert(!Source.IsDirectory(I));
            char First=Source.NameAt(I)[0]; if (First>='a' && First<='z') First-=32;
            if (Lo=='0') assert((First>='0' && First<='9') || First<=Hi);
            else assert(First>=Lo && First<=Hi);
        }
        Total+=Count;
        if (R==Ranges-2) {
            Source.Remember(Count-1);
            assert(Source.Start(Source.NameAt(Count-1))==ESP_OK);
            assert(!strncmp(StartedPath,ROM_BROWSER_ROOT "/Big/",strlen(ROM_BROWSER_ROOT "/Big/")));
            Source.Close();                                  /* back from the game */
            size_t Again=0;
            assert(Source.Open(&Again)==ESP_OK && Again==Count && Source.Restore()==Count-1);
        }
        assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==Ranges && Selected==R);
    }
    assert(Total==1000);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Source.AtRoot() && Count==1);
    /* After a core switch a big folder opens in the letter range with the game; B shows the ranges. */
    SwitchTo(ROM_BROWSER_ROOT "/Big/S250 game.gb");
    assert(Source.Open(&Count)==ESP_OK && Count==300 && !Source.AtRoot());
    assert(!strcmp(Source.NameAt(Source.Restore()),"S250 game.gb"));
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Count==Ranges && !strcmp(Source.NameAt(Selected),"S"));
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Source.AtRoot() && Count==1);
    Source.Close();
    for (unsigned I=0;I<1000;++I) {
        const char Letter = I<100 ? '9' : I<400 ? 'S' : (char)('a' + (I-400)%18);
        snprintf(BigName,sizeof(BigName),ROM_BROWSER_ROOT "/Big/%c%03u game.gb",Letter,I);
        assert(unlink(BigName)==0);
    }
    /* Exactly at the limit: an ordinary list. */
    for (unsigned I=0;I<600;++I) { snprintf(BigName,sizeof(BigName),ROM_BROWSER_ROOT "/Big/g%03u.gb",I); FileAt(BigName); }
    assert(Source.Open(&Count)==ESP_OK && Source.Enter(0,&Count)==ESP_OK && Count==601);
    Row(0,"Hacks",true); Row(1,"g000.gb",false);
    assert(Source.Parent(&Count,&Selected)==ESP_OK && Source.AtRoot());
    Source.Close();
    for (unsigned I=0;I<600;++I) { snprintf(BigName,sizeof(BigName),ROM_BROWSER_ROOT "/Big/g%03u.gb",I); assert(unlink(BigName)==0); }
    assert(rmdir(ROM_BROWSER_ROOT "/Big/Hacks")==0 && rmdir(ROM_BROWSER_ROOT "/Big")==0);
    assert(rmdir(ROM_BROWSER_ROOT) == 0);
    assert(Mounts == Unmounts && !Mounted);
    puts("PASS: real folder enumeration, full ROM paths, back selection, SD ownership and path limits");
}

#include "cheats.h"
esp_err_t Cheats_Menu(CheatAction_t Action,const char *Path,size_t Selected,CheatView_t *View) { (void)Selected; (void)View; if(Action==kCheatOpen) snprintf(CheatPath,sizeof(CheatPath),"%s",Path); return ESP_ERR_NOT_FOUND; }
void Cheats_Close(void) {}
