#include "wifi_files_ui.h"
#include "tab_list/tab_list.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "menu_mgr.h"
#include "rom_browser_ui.h"
#include "cart_backup_ui.h"
#include "pc_backup_mode.h"
#include "fw.h"
#include "box_art_format.h"
#include "preview_format.h"
#include "battery.h"
#include "mutex.h"
#include "settings.h"
#include "gg_screen.h"
#include "gb_look.h"
#include "dead_lines.h"
#include "dead_line_patterns.h"
#include "frameblend.h"
#include "style.h"
#include "gbc_color_temp.h"
#include "custom_palettes.h"
#include "tab_table/tab_table.h"
#include <sys/stat.h>
#include <unistd.h>
#include "lynx_stretch.h"

static OSD_Widget_t BatteryWidget;
static uint16_t HeldBits;
MutexResult_t Mutex_Take(MutexKey_t Key) { (void)Key; return kMutexResult_Ok; }
MutexResult_t Mutex_Give(MutexKey_t Key) { (void)Key; return kMutexResult_Ok; }
static OSD_Result_t DrawScreen(OSD_Widget_t *Menu, lv_obj_t *Screen)
{
    Button_Update(HeldBits);
    const OSD_Result_t Result = Menu->fnDraw(Screen);
    assert(BatteryWidget.fnDraw(Screen) == kOSD_Result_Ok);
    return Result;
}

LV_IMG_DECLARE(menu_system);
LV_IMG_DECLARE(menu_status);
LV_IMG_DECLARE(menu_display);
static uint64_t ClockMs;
static bool MenuVisible = true;
int64_t esp_timer_get_time(void) { return (int64_t)ClockMs * 1000; }
bool OSD_IsVisible(void) { return MenuVisible; }
static bool TestListOnly;   /* GAME LIST setting (game_list_mode.c isn't linked here) */
bool GameList_IsListOnly(void) { return TestListOnly; }
static unsigned PictureUpdates,SavedValue;static SettingKey_t SavedKey;
static void PictureUpdated(void) { ++PictureUpdates; }
OSD_Result_t Settings_Update(const SettingKey_t Key, const uint32_t Value) { SavedKey=Key; SavedValue=Value; return kOSD_Result_Ok; }
static const char *Names[] = {"Bomberman.gb", "Kirby.gb", "Links_Awakening_DX_An_Extra_Long_Backup_Name.gbc", "Mario.gb", "Pokemon_Crystal.gbc", "Pokemon_Gold.gbc", "Zelda_An_Extra_Long_Backup_Filename_For_Scrolling.gbc"};
static size_t Count = 7;
static int Opens, Closes, Starts;
static esp_err_t OpenResult, StartResult;
static bool CompleteImmediately;
static bool FolderFixture, SystemFixture, RecentFixture;
static size_t SystemIndex;
static bool ThreeSystems, FourSystems, FiveSystems, SixSystems, AllSystems, StrayFile;
static unsigned Depth;
static PCBackupModeState_t PCMode;
PCBackupModeState_t PCBackupMode_GetState(void) { return PCMode; }
static unsigned BackupStarts;
static esp_err_t BackupStart(void) { ++BackupStarts; return ESP_OK; }
static char StartedName[80];
static esp_err_t Open(size_t *pCount) { ++Opens; *pCount = SystemFixture ? (Depth ? (RecentFixture ? 5 : 4) : (AllSystems ? 11 : SixSystems ? 6 : FiveSystems ? 5 : FourSystems ? 4 : StrayFile ? 4 : ThreeSystems ? 3 : 2)) : FolderFixture ? (Depth == 2 ? 0 : 2) : Count; return OpenResult; }
static const char *NameAt(size_t Index) {
    if (SystemFixture && StrayFile && !Depth && Index==3) return "MR.TETRIS.gbc";
    if (SystemFixture) {
        static const char *Ranges[]={"0-F","G-L","M-R","S-Z"};
        /* Reverse catalog order verifies that logo positions do not depend on sorting. */
        return Depth ? (RecentFixture ? (Index ? Ranges[Index-1] : "Recent") : Ranges[Index]) : Index==2 ? "GG" : Index ? "GB" : "GBC";
    }
    if (FolderFixture) {
        assert(Depth < 2 && Index < 2);
        return Depth == 0 ? (Index == 0 ? "Bomberman.gb" : "Japan.v1")
                          : (Index == 0 ? "Empty.folder" : "Pokemon.gbc");
    }
    assert(Index < Count); return Names[Index];
}
static bool IsDirectory(size_t Index) { if (SystemFixture && StrayFile && !Depth && Index==3) return false; return SystemFixture || (FolderFixture && Index == (Depth == 0 ? 1 : 0)); }
static RomPlatform_t FixturePlatform;
static RomPlatform_t FolderPlatform(size_t Index) { if (!IsDirectory(Index)) return kRomPlatformUnknown; { static const RomPlatform_t Six[]={kRomPlatformCart,kRomPlatformLynx,kRomPlatformSMS,kRomPlatformGG,kRomPlatformGBC,kRomPlatformGB}, Five[]={kRomPlatformCart,kRomPlatformLynx,kRomPlatformGG,kRomPlatformGBC,kRomPlatformGB}, All[]={kRomPlatformCart,kRomPlatformCH8,kRomPlatformAB,kRomPlatformA26,kRomPlatformLynx,kRomPlatformNES,kRomPlatformSG,kRomPlatformSMS,kRomPlatformGG,kRomPlatformGBC,kRomPlatformGB}; const size_t At=Depth ? SystemIndex : Index; if (SystemFixture && AllSystems) return All[At]; if (SystemFixture && SixSystems) return Six[At]; if (SystemFixture && FiveSystems) return Five[At]; if (SystemFixture && FourSystems) return Five[At+1]; } if (SystemFixture && (Depth ? SystemIndex : Index)==2) return kRomPlatformGG; if (SystemFixture) return (Depth ? SystemIndex : Index) ? kRomPlatformGB : kRomPlatformGBC; return IsDirectory(Index) ? FixturePlatform : kRomPlatformUnknown; }
static bool AtRoot(void) { return Depth == 0; }
static esp_err_t Enter(size_t Index, size_t *pCount) {
    assert(IsDirectory(Index)); if (SystemFixture && !Depth) SystemIndex=Index; ++Depth; return Open(pCount);
}
static esp_err_t Parent(size_t *pCount, size_t *pSelected) {
    assert(Depth > 0); --Depth; *pSelected = SystemFixture && !Depth ? SystemIndex : Depth == 0 ? 1 : 0; return Open(pCount);
}
static void Close(void) { ++Closes; Depth = 0; }
static esp_err_t Start(const char *pName) {
    ++Starts; snprintf(StartedName, sizeof(StartedName), "%s", pName);
    if (CompleteImmediately) assert(RomBrowserUI_SetComplete());
    return StartResult;
}
static bool CheatEnabled[4];
static esp_err_t CheatError;
static esp_err_t CheatMenu(CheatAction_t Action,size_t Index,CheatView_t *View) {
    if(CheatError) return CheatError;
    if(Action==kCheatOpen) Index=0;
    if(Action==kCheatToggle) CheatEnabled[Index]=!CheatEnabled[Index];
    if(Action==kCheatDisableAll) memset(CheatEnabled,0,sizeof(CheatEnabled));
    *View=(CheatView_t){.Count=4,.Selected=Index,.First=Index>1?1:0};
    for(unsigned I=1;I<4;++I) View->Enabled+=CheatEnabled[I];
    const char *Names[]={"Disable all","Infinite lives","Start with 99 lives","Infinite health"};
    for(unsigned I=0;I<CHEAT_ROWS;++I) { unsigned J=View->First+I; strcpy(View->Rows[I].Name,Names[J]); View->Rows[I].Enabled=CheatEnabled[J]; }
    return ESP_OK;
}
static lv_obj_t *Text(lv_obj_t *pObj, const char *Value) {
    if (lv_obj_check_type(pObj, &lv_label_class) && strcmp(lv_label_get_text(pObj), Value) == 0) return pObj;
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(pObj); ++i) {
        lv_obj_t *pFound = Text(lv_obj_get_child(pObj, i), Value);
        if (pFound != NULL) return pFound;
    }
    return NULL;
}
static lv_obj_t *OverlayList(lv_obj_t *Object) {
    lv_obj_update_layout(Object);
    if (lv_obj_check_type(Object, &lv_label_class) && lv_obj_get_width(Object) == 116)
        return lv_obj_get_parent(Object);
    for (uint32_t I = 0; I < lv_obj_get_child_cnt(Object); ++I) {
        lv_obj_t *Found = OverlayList(lv_obj_get_child(Object, I));
        if (Found) return Found;
    }
    return NULL;
}
/* Locate a visible system choice by its native image, not a redundant label. */
static const lv_obj_t *FindText(const lv_obj_t *pObj,const char *pText){
    if(lv_obj_has_flag(pObj,LV_OBJ_FLAG_HIDDEN))return NULL;
    if(lv_obj_check_type(pObj,&lv_label_class) && !strcmp(lv_label_get_text(pObj),pText))return pObj;
    for(uint32_t I=0;I<lv_obj_get_child_cnt(pObj);I++){const lv_obj_t *p=FindText(lv_obj_get_child(pObj,I),pText);if(p)return p;}
    return NULL;
}
static bool VisibleText(lv_obj_t *Object, const char *Wanted) {
    if (lv_obj_check_type(Object,&lv_label_class) && lv_obj_is_visible(Object) && !strcmp(lv_label_get_text(Object),Wanted))
        return true;
    for (unsigned I=0;I<lv_obj_get_child_cnt(Object);++I)
        if (VisibleText(lv_obj_get_child(Object,I),Wanted)) return true;
    return false;
}
static lv_obj_t *SystemTile(lv_obj_t *Object, unsigned Slot) {
    lv_obj_update_layout(Object);
    /* Picker rows show plain-text system names; identify a row by its label. */
    static const char *const Names[3]={"GAME BOY","GAME BOY COLOR","GAME GEAR"};
    if (lv_obj_check_type(Object,&lv_label_class) && lv_obj_is_visible(Object) &&
        lv_obj_get_parent(Object) && lv_obj_get_width(lv_obj_get_parent(Object))==128 && lv_obj_get_height(lv_obj_get_parent(Object))==24 &&
        !strcmp(lv_label_get_text(Object),Names[Slot]))
        return lv_obj_get_parent(Object);
    for (unsigned I=0;I<lv_obj_get_child_cnt(Object);++I) {
        lv_obj_t *Found=SystemTile(lv_obj_get_child(Object,I),Slot);
        if (Found) return Found;
    }
    return NULL;
}
static lv_color_t Frame[160 * 144], Buffer[160 * 144];
static void Flush(lv_disp_drv_t *pDrv, const lv_area_t *pArea, lv_color_t *pPixels) {
    for (int y = pArea->y1; y <= pArea->y2; ++y)
        for (int x = pArea->x1; x <= pArea->x2; ++x)
            Frame[y * 160 + x] = *pPixels++;
    lv_disp_flush_ready(pDrv);
}
static void Snapshot(const char *Name) {
    lv_refr_now(NULL);
    const char *Dir = getenv("CHROMATIC_TEST_RENDER_DIR");
    if (Dir == NULL) return;
    char Path[512]; snprintf(Path, sizeof(Path), "%s/%s.ppm", Dir, Name);
    FILE *pFile = fopen(Path, "wb"); assert(pFile);
    fprintf(pFile, "P6\n160 144\n255\n");
    for (size_t i = 0; i < 160 * 144; ++i) {
        lv_color32_t c = { .full = lv_color_to32(Frame[i]) };
        const unsigned char RGB[] = {c.ch.red, c.ch.green, c.ch.blue};
        fwrite(RGB, 1, 3, pFile);
    }
    fclose(pFile);
}
/* As on the device: Palette in Game Boy games, Color Temp in color games. */
static bool ColorGame;
static bool IsGameGearGame;
static bool GameGearGame(void) { return IsGameGearGame; }
static bool PaletteActive(void) { return !ColorGame; }
static bool ColorTempActive(void) { return ColorGame; }
static bool JobReady, ArtReady, ArtRequested, ArtMissing;
static bool ArtMargin, VideoMargin, VideoEdgePixel;
static unsigned ArtRequests;
static uint32_t ArtToken;
static unsigned AsyncBegins, AsyncCancels;
static size_t AsyncIndex;
static RomBrowserAction_t AsyncAction;
static esp_err_t AsyncError;
static esp_err_t BeginAsync(RomBrowserAction_t Action, size_t Index) {
    ++AsyncBegins; AsyncAction=Action; AsyncIndex=Index; JobReady=false; return ESP_OK;
}
static bool PollAsync(RomBrowserJobResult_t *Job) {
    if (!JobReady) return false;
    JobReady=false; *Job=(RomBrowserJobResult_t){.Action=AsyncAction,.Count=7,.Selected=0,.Error=AsyncError};
    if(AsyncAction>=kRomActionCheatsOpen && AsyncError==ESP_OK) Job->Error=CheatMenu((CheatAction_t)(AsyncAction-kRomActionCheatsOpen),AsyncIndex,&Job->Cheats);
    return true;
}
static void CancelAsync(void) { ++AsyncCancels; JobReady=ArtReady=ArtRequested=false; }
static bool ArtPath(size_t Index,char *Path,size_t Size) {
    snprintf(Path,Size,"/sample/%s.cma",NameAt(Index)); return true;
}
static void RequestArt(const char *Path,uint32_t Token) {
    ArtRequested=Path!=NULL; ArtToken=Token; ArtReady=false;
    if (Path) ++ArtRequests;
}
static bool CopyArt(uint32_t Token,uint8_t *Pixels,bool *Valid) {
    if (!ArtReady || Token!=ArtToken) return false;
    for(unsigned Y=0;Y<PREVIEW_HEIGHT;++Y) for(unsigned X=0;X<PREVIEW_WIDTH;++X) {
        const uint16_t Color=ArtMargin && X>=115 ? 0 : X<24?0xf800:X<48?0x07e0:0x001f;
        const unsigned Offset=(Y*PREVIEW_WIDTH+X)*2;
        Pixels[Offset]=(uint8_t)Color; Pixels[Offset+1]=(uint8_t)(Color>>8);
    }
    *Valid=!ArtMissing; ArtReady=false; return true;
}
static uint32_t BadgeToken;
static bool BadgeRequested, BadgeReady;
static CheatBadge_t BadgeValue;
static void RequestBadge(const char *Path,uint32_t Token) { BadgeToken=Token; BadgeRequested=Path!=NULL; BadgeReady=false; }
static bool CopyBadge(uint32_t Token,CheatBadge_t *Badge) {
    if(!BadgeReady || Token!=BadgeToken) return false;
    BadgeReady=false; *Badge=BadgeValue; return true;
}
static lv_obj_t *BadgeObject(lv_obj_t *Object) {
    if(lv_obj_check_type(Object,&lv_img_class)) {
        const lv_img_dsc_t *D=lv_img_get_src(Object);
        if(D && D->header.cf==LV_IMG_CF_ALPHA_1BIT && D->header.w==16 && D->header.h==14) return lv_obj_get_parent(Object);
    }
    for(unsigned I=0;I<lv_obj_get_child_cnt(Object);++I) { lv_obj_t *B=BadgeObject(lv_obj_get_child(Object,I)); if(B) return B; }
    return NULL;
}
static bool VideoRequested, VideoReady, VideoMissing;
static unsigned VideoRequests;
static uint32_t VideoToken;
static void RequestVideo(const char *Path,uint32_t Token) {
    VideoRequested=Path!=NULL; VideoToken=Token; VideoReady=false;
    if(Path) ++VideoRequests;
}
static bool CopyVideo(uint32_t Token,uint8_t *Pixels,bool *Valid) {
    if(!VideoReady || Token!=VideoToken) return false;
    memset(Pixels,0xff,PREVIEW_BYTES);
    if(VideoMargin) for(unsigned Y=0;Y<92;++Y) memset(Pixels+(Y*128+115)*2,0,13*2);
    if(VideoEdgePixel) Pixels[(91*128+127)*2]=1;
    *Valid=!VideoMissing; VideoReady=false; return true;
}
static OSD_Result_t FirmwarePage(void *pArg) {
    return Firmware_Draw(((Tab_DrawCtx_t *)pArg)->pScreen);
}
static void CheckRowHeights(lv_obj_t *pObj, unsigned *pCount) {
    if (lv_obj_check_type(pObj, &lv_label_class) &&
        !lv_obj_has_flag(pObj, LV_OBJ_FLAG_HIDDEN) && lv_obj_get_width(pObj) == 52 &&
        lv_obj_get_y(pObj) >= 45 && lv_obj_get_y(pObj) <= 110) {
        assert(lv_obj_get_height(pObj) == 10);
        ++*pCount;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(pObj); ++i)
        CheckRowHeights(lv_obj_get_child(pObj, i), pCount);
}
static void CheckRows(lv_obj_t *Screen) {
    lv_obj_update_layout(Screen);
    unsigned Count = 0; CheckRowHeights(Screen, &Count); assert(Count == 0); /* ROM selections use the full panel. */
}

static WifiFilesStatus WifiStatus;
static bool WifiEnabled;
static unsigned SetupCalls;
static WifiScanStatus WifiScan;
static char JoinedSSID[33], JoinedPassword[65];
static bool WifiScanStart(void) { ++SetupCalls; return true; }
static void WifiScanSnapshot(WifiScanStatus *Out) { *Out=WifiScan; }
static bool WifiJoin(const char *Name,const char *Password)
{ snprintf(JoinedSSID,sizeof(JoinedSSID),"%s",Name); snprintf(JoinedPassword,sizeof(JoinedPassword),"%s",Password); return strlen(Password)>=8; }
static void WifiToggle(bool Enabled) { WifiEnabled = Enabled; }
static void WifiSnapshot(WifiFilesStatus *Out) { *Out = WifiStatus; }
#include "native_state_ui.h"
static NativeStateView StateView;
static unsigned StateSaves, StateLoads, StateSlot;
static void StateRead(NativeStateView *V) { *V=StateView; }
static bool StateRequest(bool Load,unsigned Slot) { if(Load)StateLoads++;else StateSaves++;StateSlot=Slot;StateView.Slot=(uint8_t)Slot;return true; }
static void StateShortcuts(bool Enabled) { StateView.Shortcuts=Enabled; }
int main(void) {
    lv_init(); OSD_Common_Init(); Firmware_Initialize();
    assert(Battery_Init(&BatteryWidget) == kOSD_Result_Ok);
    Battery_UpdateVoltage(3.8f, kBatteryKind_AA);
    static lv_disp_draw_buf_t DrawBuffer;
    lv_disp_draw_buf_init(&DrawBuffer, Buffer, NULL, 160 * 144);
    static lv_disp_drv_t Driver; lv_disp_drv_init(&Driver);
    Driver.hor_res = 160; Driver.ver_res = 144; Driver.draw_buf = &DrawBuffer; Driver.flush_cb = Flush;
    lv_disp_drv_register(&Driver);
    lv_obj_t *Screen = lv_scr_act();
    lv_obj_set_style_bg_color(Screen, lv_color_hex(0x111111), 0);
    const RomBrowserDataSource_t Source = {
        .Open = Open, .NameAt = NameAt, .Close = Close, .Start = Start,
        .IsDirectory = IsDirectory, .Enter = Enter, .Parent = Parent, .AtRoot = AtRoot, .FolderPlatform = FolderPlatform, .ArtPath = ArtPath, .VideoPath = ArtPath, .RomPath = ArtPath, .Cheats = CheatMenu,
    };
    RomBrowserUI_RegisterDataSource(&Source);
    OSD_Widget_t Menu = { .Name = "test" };
    assert(MenuMgr_Initialize(&Menu, Screen) == kOSD_Result_Ok);
    MenuTab_t *SystemTab=NULL,*PaletteMenuTab=NULL,*ColorTempMenuTab=NULL,*StatusMenuTab=NULL,*DisplayMenuTab=NULL;
    for (int i = 0; i < kNumTabIDs; ++i) {
        MenuTab_t *pTab = calloc(1, sizeof(*pTab));
        const MenuTab_t Template = { .pImageDesc = &menu_system };
        memcpy(pTab, &Template, sizeof(*pTab));
        pTab->Accent = lv_color_hex(0xff3399);
        if (i == kTabID_System) {
            SystemTab=pTab;
            pTab->Widget.fnDraw = FirmwarePage;
            pTab->Widget.fnOnTransition = Firmware_OnTransition;
            pTab->Widget.fnOnButton = Firmware_OnButton;
        }
        if (i == kTabID_Status) StatusMenuTab = pTab;
        if (i == kTabID_Display) DisplayMenuTab = pTab;
        if (i == kTabID_Palette) { pTab->fnIsActive = PaletteActive; PaletteMenuTab = pTab; }
        if (i == kTabID_ColorTemp) { pTab->fnIsActive = ColorTempActive; ColorTempMenuTab = pTab; }
        if (i == kTabID_Backups) {
            pTab->Accent = lv_color_hex(0x66ff66);
            pTab->Widget.fnDraw = RomBrowserUI_Draw;
            pTab->Widget.fnOnTransition = RomBrowserUI_OnTransition;
            pTab->Widget.fnOnButton = RomBrowserUI_OnButton;
        }
        assert(MenuMgr_AddTab(i, pTab) == kOSD_Result_Ok);
    }
    /* Boot into Backups, but do not touch the SD library until the menu opens. */
    MenuVisible = false;
    assert(DrawScreen(&Menu, Screen) == kOSD_Result_Ok);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL);
    assert(Opens == 0 && Starts == 0);
    MenuVisible = true;
    PCMode = kPCBackupModeState_On;
    assert(DrawScreen(&Menu, Screen) == kOSD_Result_Ok);
    assert(Opens == 0 && Starts == 0);
    assert(Text(Screen, "DISABLE USB TRANSFERS\nIN SYSTEM SETTINGS"));
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL);
    assert(Opens == 0 && Starts == 0);
    PCMode = kPCBackupModeState_Off;
    assert(DrawScreen(&Menu, Screen) == kOSD_Result_Ok);
    assert(Opens == 1 && Starts == 0);
    assert(Text(Screen, "1/7"));
    Snapshot("backups");
    assert(Frame[11 * 160 + 127].full == lv_color_hex(0x80ff00).full);
    Battery_UpdateVoltage(2.7f, kBatteryKind_AA); DrawScreen(&Menu, Screen);
    Snapshot("backups-low-battery");
    assert(Frame[11 * 160 + 127].full == lv_color_hex(0xff0000).full);
    Battery_UpdateVoltage(3.8f, kBatteryKind_AA);
    Battery_SetChargingStatus(true); DrawScreen(&Menu, Screen);
    Snapshot("backups-charging");
    assert(Frame[15 * 160 + 132].full == lv_color_white().full);
    Battery_SetChargingStatus(false); DrawScreen(&Menu, Screen);
    lv_refr_now(NULL);
    for (int Y=42; Y<130; ++Y) assert(Frame[Y*160+11].full == lv_color_hex(0x66ff66).full);
    CheckRows(Screen);
    assert(Text(Screen, "BOMBERMAN") && Text(Screen, "MARIO"));
    assert(lv_obj_get_width(Text(Screen,"BOMBERMAN"))==120);
    assert(lv_obj_has_flag(Text(Screen,"MARIO"),LV_OBJ_FLAG_HIDDEN));
    DrawScreen(&Menu, Screen); assert(Opens == 1);
    Menu.fnOnButton(kButton_Up, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "7/7"));
    ClockMs += 1000; DrawScreen(&Menu, Screen);
    lv_obj_t *Long = Text(Screen, "ZELDA AN EXTRA LONG BACKUP FILENAME FOR SCROLLING");
    assert(Long);
    assert(lv_label_get_long_mode(Long) == LV_LABEL_LONG_SCROLL_CIRCULAR);
    Snapshot("backups-scrolled");
    CheckRows(Screen);
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "1/7"));
    CheckRows(Screen);
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL);
    assert(Starts == 1 && strcmp(StartedName, "Kirby.gb") == 0);
    RomBrowserUI_SetProgress(1, 2); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "LOADING GAME") && Text(Screen, "50%"));
    assert(lv_obj_is_visible(Text(Screen, "KIRBY")));
    lv_obj_t *LoadingPanel = lv_obj_get_parent(Text(Screen, "50%"));
    lv_obj_t *ProgressBar = lv_obj_get_child(LoadingPanel, 2);
    assert(lv_obj_check_type(ProgressBar, &lv_bar_class));
    assert(lv_bar_get_value(ProgressBar) == 50);
    Snapshot("backups-loading");
    RomBrowserUI_SetProgress(3, 2); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "100%") && Text(Screen, "STARTING GAME"));
    assert(lv_bar_get_value(ProgressBar) == 100);
    Snapshot("backups-loading-complete");
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); assert(Starts == 1);
    assert(RomBrowserUI_SetComplete()); DrawScreen(&Menu, Screen);
    assert(!lv_obj_is_visible(LoadingPanel));
    assert(Text(Screen, "2/7") && Opens == 1);
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Long = Text(Screen, "LINKS AWAKENING DX AN EXTRA LONG BACKUP NAME");
    assert(Long && lv_obj_is_visible(Long));
    assert(lv_label_get_long_mode(Long) == LV_LABEL_LONG_SCROLL_CIRCULAR);
    RomBrowserUI_SetProgress(1, 4); DrawScreen(&Menu, Screen);
    assert(lv_obj_is_visible(Long) && Text(Screen, "25%"));
    Snapshot("backups-loading-long-title");
    assert(RomBrowserUI_SetComplete()); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Up, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    CompleteImmediately = true;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "2/7")); CompleteImmediately = false;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL);
    Menu.fnOnButton(kButton_Left, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Closes == 1 && !RomBrowserUI_SetComplete());
    assert(Text(Screen, "1.0.0 (4.2)") && !Text(Screen, "SYSTEM    INFO"));
    Snapshot("firmware");
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "MCU:") && Text(Screen, "FPGA:"));
    Menu.fnOnButton(kButton_Right, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    StartResult = ESP_FAIL;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "COULD NOT LOAD\nESP_FAIL"));
    StartResult = ESP_OK; Count = 0;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "NO GAMES\nON SD CARD"));
    OpenResult = ESP_FAIL;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "COULD NOT READ SD CARD"));
    OpenResult = ESP_ERR_NOT_FOUND;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "NO SD CARD INSTALLED"));
    OpenResult = ESP_ERR_TIMEOUT;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "SD CARD NOT RESPONDING"));
    OpenResult = ESP_OK; Count = 7;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "1/7"));
    PCMode = kPCBackupModeState_On;
    const int PreviousStarts = Starts;
    DrawScreen(&Menu, Screen);
    assert(Text(Screen, "DISABLE USB TRANSFERS\nIN SYSTEM SETTINGS"));
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Starts == PreviousStarts);
    assert(Text(Screen, "DISABLE USB TRANSFERS\nIN SYSTEM SETTINGS"));
    Snapshot("backups-disable-magician");
    PCMode = kPCBackupModeState_Off;
    DrawScreen(&Menu, Screen);
    assert(Text(Screen, "1/7"));
    Menu.fnOnTransition(NULL);
    FolderFixture = true;
    DrawScreen(&Menu, Screen);
    const int FolderStarts = Starts, FolderOpens = Opens;
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL);
    assert(Depth == 0 && Opens == FolderOpens);
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL);
    DrawScreen(&Menu, Screen);
    Snapshot("backups-folders");
    FixturePlatform = kRomPlatformGB;
    /* Force a selection redraw, as a real directory change does. */
    Menu.fnOnButton(kButton_Up, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Snapshot("backups-gb-folder");
    assert(Text(Screen, Depth ? "GAME BOY COLOR" : "GAME BOY"));
    FixturePlatform = kRomPlatformGBC;

    assert(Text(Screen, "JAPAN.V1"));
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    ClockMs += 1000; DrawScreen(&Menu, Screen);
    assert(Depth == 1 && Starts == FolderStarts && Text(Screen, "EMPTY.FOLDER"));
    Snapshot("backups-inside-folder");
    assert(Text(Screen, Depth ? "GAME BOY COLOR" : "GAME BOY"));
    FixturePlatform = kRomPlatformUnknown;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 2 && Text(Screen, "EMPTY FOLDER"));
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 2);
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 1 && Text(Screen, "1/2"));
    Menu.fnOnButton(kButton_Down, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Starts == FolderStarts + 1 && !strcmp(StartedName, "Pokemon.gbc"));
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL);
    assert(Depth == 1);
    assert(RomBrowserUI_SetComplete()); DrawScreen(&Menu, Screen);
    assert(Text(Screen, "2/2"));
    PCMode = kPCBackupModeState_On;
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL);
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL);
    assert(Depth == 1 && Starts == FolderStarts + 1);
    PCMode = kPCBackupModeState_Off;
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 0 && Text(Screen, "2/2"));
    OpenResult = ESP_ERR_NOT_FOUND;
    Menu.fnOnButton(kButton_A, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 1 && Text(Screen, "NO SD CARD INSTALLED"));
    OpenResult = ESP_OK;
    Menu.fnOnButton(kButton_B, kButtonState_Pressed, NULL); DrawScreen(&Menu, Screen);
    assert(Depth == 0 && Text(Screen, "2/2"));
    assert(Starts == FolderStarts + 1 && !Text(Screen, "B: BACK"));
    Menu.fnOnTransition(NULL);
    /* Two system logos: Up/Down choose; Left/Right always switch tabs. */
    FolderFixture=false; SystemFixture=true; HeldBits=0;
    DrawScreen(&Menu, Screen);
    assert(Text(Screen,"GAMES") && SystemTile(Screen,0) && SystemTile(Screen,1));
    const int PickerStarts=Starts;
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);   /* to the first logo */
    Snapshot("systems-game-boy");
    assert(kTabID_Backups == kTabID_First);
    assert(RomBrowserUI_HasPickerFocus());
    assert(Frame[8*160+24].full == lv_color_hex(0x666666).full);
    assert(Frame[22*160+24].full == lv_color_hex(0x66ff66).full);
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Snapshot("games-tab-focus");
    assert(!RomBrowserUI_HasPickerFocus());
    assert(Frame[8*160+24].full == lv_color_hex(0x66ff66).full);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Snapshot("games-picker-focus");
    assert(RomBrowserUI_HasPickerFocus());
    assert(Frame[8*160+24].full == lv_color_hex(0x666666).full);
    assert(lv_obj_get_style_border_color(SystemTile(Screen,0),0).full==lv_color_hex(0x66ff66).full);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Depth==1 && SystemIndex==1 && Text(Screen,"GAME BOY") && Text(Screen,"S-Z"));
    Snapshot("folders-game-boy");
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Depth==0 && Text(Screen,"GAMES"));
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Snapshot("systems-game-boy-color");
    assert(lv_obj_get_style_border_color(SystemTile(Screen,1),0).full==lv_color_hex(0x66ff66).full);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Depth==1 && SystemIndex==0 && Text(Screen,"GAME BOY COLOR"));
    for(unsigned I=0;I<3;++I) { Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen); }
    assert(Text(Screen,"4/4")); Snapshot("folders-game-boy-color");
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"<>:TABS A:CHOOSE"));
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Depth==0 && Text(Screen,"<>:TABS A:OPEN"));
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Depth==0 && Text(Screen,"<>:TABS A:OPEN"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(!Text(Screen,"GAMES")); /* back to the global tabs */
    Menu.fnOnButton(kButton_Right,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"GAMES") && Text(Screen,"<>:TABS A:OPEN") && Starts==PickerStarts);
    /* Left/Right switch tabs straight from the system list, without going up first. */
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Right,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(!Text(Screen,"GAMES"));
    Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"GAMES"));
    ThreeSystems=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    assert(SystemTile(Screen,2));
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Snapshot("systems-game-gear");
    assert(lv_obj_get_style_border_color(SystemTile(Screen,2),0).full==lv_color_hex(0x66ff66).full);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Depth==1 && SystemIndex==2 && Text(Screen,"GAME GEAR"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    ThreeSystems=false;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    /* The four systems without a cart: Atari Lynx is the fourth tile. */
    FourSystems=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    assert(VisibleText(Screen,"ATARI LYNX") && !VisibleText(Screen,"CARTRIDGE"));
    for(unsigned I=0;I<3;++I) { Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    Snapshot("systems-lynx");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Depth==1 && Text(Screen,"ATARI LYNX"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    FourSystems=false;
    /* All four systems plus the cart folder: five tiles with full names,
     * sorted by system although the catalog lists the cart folder first. */
    FiveSystems=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    assert(Text(Screen,"GAMES") && Text(Screen,"GAME BOY") && Text(Screen,"GAME BOY COLOR") &&
           Text(Screen,"GAME GEAR") && Text(Screen,"ATARI LYNX") && Text(Screen,"CARTRIDGE"));
    for(unsigned I=0;I<5;++I) { Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    Snapshot("systems-cartridge");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Depth==1 && SystemIndex==0 && Text(Screen,"CARTRIDGE"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    FiveSystems=false;
    /* Five systems plus the cart folder: six tiles, five shown at a time,
     * scrolling with the selection (Master System after Game Gear). */
    SixSystems=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    /* The catalog lists the cart folder first, so it starts selected. */
    assert(VisibleText(Screen,"CARTRIDGE") && VisibleText(Screen,"MASTER SYSTEM") && !VisibleText(Screen,"GAME BOY"));
    Snapshot("systems-six-cartridge");
    for(unsigned I=0;I<2;++I) { Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    Snapshot("systems-master-system");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Depth==1 && SystemIndex==2 && Text(Screen,"MASTER SYSTEM"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    for(unsigned I=0;I<3;++I) { Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    Snapshot("systems-six-game-boy");
    assert(VisibleText(Screen,"GAME BOY") && !VisibleText(Screen,"CARTRIDGE"));
    SixSystems=false;
    /* Every system folder: the mini core's three systems sit between Atari Lynx
     * and the cart folder, as plain-text names. */
    AllSystems=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    assert(VisibleText(Screen,"CARTRIDGE") && VisibleText(Screen,"CHIP-8") && VisibleText(Screen,"ARDUBOY") &&
           VisibleText(Screen,"ATARI 2600") && VisibleText(Screen,"ATARI LYNX") && !VisibleText(Screen,"NES"));
    for(unsigned I=0;I<3;++I) { Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    Snapshot("systems-atari-2600");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Depth==1 && SystemIndex==3 && Text(Screen,"ATARI 2600"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    AllSystems=false;
    /* A loose file at the root (e.g. a cart backup) turns the tiles into a
     * list; system folders still read as full names, never GB/GBC/GG. */
    StrayFile=true;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    Snapshot("systems-stray-file-list");
    assert(!Text(Screen,"GB") && !Text(Screen,"GBC") && !Text(Screen,"GG"));
    StrayFile=false;
    Menu.fnOnTransition(NULL); DrawScreen(&Menu,Screen);
    RecentFixture=true;
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Snapshot("folders-recent-first");
    assert(Depth==1 && Text(Screen,"RECENT") && Text(Screen,"0-F") && Text(Screen,"1/5"));
    for(unsigned I=0;I<4;++I) { Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); }
    assert(Text(Screen,"5/5") && Text(Screen,"S-Z")); Snapshot("folders-recent-last-range");
    Menu.fnOnTransition(NULL); SystemFixture=false; RecentFixture=false;
    /* Drive the production UI against delayed background jobs and art results. */
    FolderFixture=false; Count=7; HeldBits=0; ClockMs=0;
    const RomBrowserAsync_t Async={.Begin=BeginAsync,.Poll=PollAsync,.Cancel=CancelAsync,
        .RequestArt=RequestArt,.CopyArt=CopyArt,.RequestVideo=RequestVideo,.CopyVideo=CopyVideo,.RequestBadge=RequestBadge,.CopyBadge=CopyBadge};
    RomBrowserUI_RegisterAsync(&Async);
    DrawScreen(&Menu, Screen); assert(Text(Screen,"READING LIBRARY...") && AsyncBegins==1);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); assert(AsyncBegins==1);
    JobReady=true; DrawScreen(&Menu, Screen); assert(Text(Screen,"1/7"));
    assert(lv_obj_has_flag(Text(Screen,"NO COVER"), LV_OBJ_FLAG_HIDDEN));
    assert(ClockMs==0 && ArtRequested && ArtRequests==1); /* initial selection: no timer wait */
    ArtReady=true; DrawScreen(&Menu, Screen); Snapshot("backups-color-cover");
    lv_obj_t *Lamp=BadgeObject(Screen); assert(Lamp && BadgeRequested && !lv_obj_is_visible(Lamp));
    lv_color_t Unbadged[128*92];
    for(unsigned Y=0;Y<92;++Y) memcpy(Unbadged+Y*128,Frame+(44+Y)*160+16,128*sizeof(lv_color_t));
    BadgeValue=(CheatBadge_t){true,false}; BadgeReady=true; DrawScreen(&Menu,Screen);
    assert(lv_obj_is_visible(Lamp)); Snapshot("genie-available");
    lv_area_t LampBounds; lv_obj_get_coords(Lamp,&LampBounds);
    assert(LampBounds.x1==128 && LampBounds.x2==143 && LampBounds.y1==25 && LampBounds.y2==40);
    assert(lv_obj_get_width(Text(Screen,"BOMBERMAN"))==104);
    for(unsigned Y=0;Y<92;++Y) assert(!memcmp(Unbadged+Y*128,Frame+(44+Y)*160+16,128*sizeof(lv_color_t)));
    assert(Frame[34*160+131].full!=lv_color_hex(0xffcd48).full);
    BadgeValue.Enabled=true; BadgeReady=true; DrawScreen(&Menu,Screen);
    assert(lv_obj_is_visible(Lamp)); Snapshot("genie-selected");
    assert(Frame[34*160+131].full==lv_color_hex(0xffcd48).full);
    for(unsigned Y=0;Y<92;++Y) assert(!memcmp(Unbadged+Y*128,Frame+(44+Y)*160+16,128*sizeof(lv_color_t)));
    assert(Frame[44*160+16].full==0xf800 && Frame[44*160+40].full==0x07e0 && Frame[44*160+64].full==0x001f);
    /* A padded cover docks inside the lower-right border without changing
     * any image content, and returns to the title for a full-width cover. */
    ArtMargin=true; ArtReady=true; DrawScreen(&Menu,Screen); Snapshot("genie-cover-inside");
    lv_obj_get_coords(Lamp,&LampBounds);
    assert(LampBounds.x1==132 && LampBounds.x2==147 && LampBounds.y1==119 && LampBounds.y2==134);
    assert(lv_obj_get_width(Text(Screen,"BOMBERMAN"))==120);
    for(unsigned Y=0;Y<92;++Y) for(unsigned X=0;X<115;++X)
        assert(Frame[(44+Y)*160+16+X].full==Unbadged[Y*128+X].full);
    assert(Frame[128*160+135].full==lv_color_hex(0xffcd48).full);
    ArtMargin=false; ArtReady=true; DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"2/7") && ArtRequested && ArtRequests==2 && ClockMs==0);
    assert(!lv_obj_is_visible(Lamp));
    Snapshot("backups-pending-cover");
    assert(lv_obj_has_flag(Text(Screen,"NO COVER"), LV_OBJ_FLAG_HIDDEN));
    assert(Frame[44*160+16].full==0xf800); /* taps retain unobscured media */
    lv_obj_t *List = OverlayList(Screen); assert(List && !lv_obj_is_visible(List));
    DrawScreen(&Menu, Screen); assert(ArtRequests==2); /* don't repeat a pending request */
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"1/7") && ArtRequests==3);
    ClockMs=160;
    HeldBits=kButtonBits_Down;
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"2/7") && ArtRequested && ArtRequests==4);
    assert(!lv_obj_is_visible(List));
    ClockMs=509; DrawScreen(&Menu,Screen); assert(!lv_obj_is_visible(List) && Text(Screen,"2/7"));
    ClockMs=510; DrawScreen(&Menu,Screen); assert(lv_obj_is_visible(List) && Text(Screen,"3/7"));
    assert(lv_obj_get_style_opa(List,0)==LV_OPA_COVER);
    unsigned Visible=0;
    for(unsigned I=1;I<lv_obj_get_child_cnt(List);++I) Visible+=lv_obj_is_visible(lv_obj_get_child(List,I));
    assert(Visible==5 && lv_obj_get_height(lv_obj_get_child(List,3))==10);
    assert(lv_obj_get_style_text_color(lv_obj_get_child(List,3),0).full==lv_color_black().full);
    for(ClockMs=530;ClockMs<=1380;ClockMs+=20) DrawScreen(&Menu, Screen);
    assert(!ArtRequested); /* fast tier cancels queued slow art, including at the endpoint */
    const unsigned BeforeFast = ArtRequests;
    for(;ClockMs<=1500;ClockMs+=20) DrawScreen(&Menu, Screen);
    assert(ArtRequests==BeforeFast && !ArtRequested);
    assert(Text(Screen,"7/7"));
    assert(lv_obj_is_visible(List));
    Snapshot("backups-fast-list");
    assert(Frame[44*160+16].full>0 && Frame[44*160+16].full<0xf800);
    HeldBits=0; DrawScreen(&Menu, Screen);
    assert(ArtRequested && ArtRequests==BeforeFast+1 && lv_obj_is_visible(List));
    ArtReady=true; DrawScreen(&Menu, Screen); /* artwork must not dismiss the list early */
    assert(Text(Screen,"7/7") && lv_obj_is_visible(List));
    ClockMs+=10000; DrawScreen(&Menu,Screen);
    assert(lv_obj_is_visible(List) && lv_obj_get_style_opa(List,0)==LV_OPA_COVER);
    assert(Text(Screen,"A:PREVIEW B:BACK") && !VideoRequested);
    const unsigned BeforePreview=AsyncBegins;
    Menu.fnOnButton(kButton_Select,kButtonState_Pressed,NULL); /* accept preview first */
    assert(AsyncBegins==BeforePreview);
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    DrawScreen(&Menu,Screen);
    assert(AsyncBegins==BeforePreview && !lv_obj_is_visible(List) && Text(Screen,"7/7"));
    Snapshot("backups-confirmed-preview");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    assert(AsyncAction==kRomActionStart && AsyncIndex==6); /* second A launches the displayed game */
    AsyncError=ESP_FAIL; JobReady=true; DrawScreen(&Menu, Screen);
    assert(Text(Screen,"COULD NOT LOAD\nESP_FAIL"));
    RomBrowserUI_SetErrorText("GAME IS 8 MB\nSD LIMIT IS 4 MB"); DrawScreen(&Menu, Screen);
    assert(Text(Screen,"COULD NOT LOAD\nGAME IS 8 MB\nSD LIMIT IS 4 MB"));
    Snapshot("load-too-big");
    AsyncError=ESP_OK; Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    JobReady=true; DrawScreen(&Menu, Screen);
    MenuVisible=false; HeldBits=kButtonBits_Down; DrawScreen(&Menu, Screen); assert(AsyncCancels>0);
    MenuVisible=true; DrawScreen(&Menu, Screen); JobReady=true; DrawScreen(&Menu, Screen);
    ClockMs+=1000; DrawScreen(&Menu, Screen); assert(Text(Screen,"1/7")); /* held across reopen */
    HeldBits=0; DrawScreen(&Menu, Screen);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen); assert(Text(Screen,"2/7"));
    /* Release one millisecond after a fast selection change: no 150 ms delay.
     * A stalled frame keeps this small fixture away from its endpoint. */
    Menu.fnOnTransition(NULL); HeldBits=0; ClockMs=3000;
    DrawScreen(&Menu, Screen); JobReady=true; DrawScreen(&Menu, Screen);
    HeldBits=kButtonBits_Down; Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    ClockMs=4200; DrawScreen(&Menu, Screen); assert(Text(Screen,"2/7") && !ArtRequested);
    ClockMs=4280; DrawScreen(&Menu, Screen); assert(Text(Screen,"3/7") && !ArtRequested);
    const unsigned BeforeRelease=ArtRequests;
    ClockMs=4281; HeldBits=0; DrawScreen(&Menu, Screen);
    assert(ArtRequested && ArtRequests==BeforeRelease+1);
    List=OverlayList(Screen); assert(List && lv_obj_is_visible(List));
    ArtMissing=true; ArtReady=true; DrawScreen(&Menu, Screen);
    assert(lv_obj_has_flag(Text(Screen,"NO COVER"),LV_OBJ_FLAG_HIDDEN));
    ArtMissing=false;
    /* Slow/missing responses cannot dismiss the selector. A is required. */
    HeldBits=kButtonBits_Down; Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    ClockMs=5481; DrawScreen(&Menu, Screen);
    ClockMs=5482; HeldBits=0; DrawScreen(&Menu, Screen);
    assert(lv_obj_is_visible(List));
    ClockMs=5831; DrawScreen(&Menu, Screen); assert(lv_obj_get_style_opa(List,0)==LV_OPA_COVER);
    ClockMs=5906; DrawScreen(&Menu, Screen);
    assert(lv_obj_get_style_opa(List,0)==LV_OPA_COVER);
    ClockMs=5981; DrawScreen(&Menu, Screen); assert(lv_obj_is_visible(List));
    ArtReady=true; DrawScreen(&Menu, Screen); assert(ArtRequests==BeforeRelease+3);
    ClockMs=9000; DrawScreen(&Menu,Screen); assert(lv_obj_is_visible(List) && !VideoRequested);
    Snapshot("backups-selector-pinned");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(!lv_obj_is_visible(List) && !VideoRequested);
    /* Cover dwell, video frame updates, stream failure fallback and cancellation. */
    Menu.fnOnTransition(NULL); HeldBits=0; ClockMs=10000;
    DrawScreen(&Menu, Screen); JobReady=true; DrawScreen(&Menu, Screen);
    ArtReady=true; DrawScreen(&Menu, Screen);
    const unsigned BeforeVideo=VideoRequests;
    ClockMs=10999; DrawScreen(&Menu, Screen); assert(VideoRequests==BeforeVideo);
    ClockMs=11000; DrawScreen(&Menu, Screen); assert(VideoRequests==BeforeVideo);
    ClockMs=11499; DrawScreen(&Menu, Screen); assert(VideoRequests==BeforeVideo);
    ClockMs=11500; DrawScreen(&Menu, Screen); assert(VideoRequests==BeforeVideo+1);
    VideoReady=true; DrawScreen(&Menu, Screen); Snapshot("backups-video");
    BadgeValue=(CheatBadge_t){true,true}; BadgeReady=true; DrawScreen(&Menu,Screen);
    Lamp=BadgeObject(Screen); assert(Lamp && lv_obj_is_visible(Lamp)); Snapshot("genie-video");
    for(unsigned Y=44;Y<136;++Y) for(unsigned X=16;X<144;++X) assert(Frame[Y*160+X].full==0xffff);
    assert(Frame[44*160+16].full==0xffff);
    /* New playback may use padding; a later edge pixel forces a safe title
     * dock immediately, and black margins returning cannot cause jitter. */
    VideoMissing=true; VideoReady=true; DrawScreen(&Menu,Screen);
    VideoMissing=false; VideoMargin=true; VideoReady=true; DrawScreen(&Menu,Screen);
    Snapshot("genie-video-inside"); lv_obj_get_coords(Lamp,&LampBounds);
    assert(LampBounds.x1==132 && LampBounds.y1==119);
    for(unsigned Y=44;Y<136;++Y) for(unsigned X=16;X<131;++X) assert(Frame[Y*160+X].full==0xffff);
    VideoEdgePixel=true; VideoReady=true; DrawScreen(&Menu,Screen); Snapshot("genie-video-edge");
    lv_obj_get_coords(Lamp,&LampBounds); assert(LampBounds.x1==128 && LampBounds.y1==25);
    assert(Frame[135*160+143].full==1);
    VideoEdgePixel=false; VideoReady=true; DrawScreen(&Menu,Screen);
    lv_obj_get_coords(Lamp,&LampBounds); assert(LampBounds.y1==25);
    VideoMargin=false;
    VideoMissing=true; VideoReady=true; DrawScreen(&Menu, Screen); assert(ArtRequested);
    ArtReady=true; DrawScreen(&Menu, Screen); ClockMs+=2000; DrawScreen(&Menu, Screen);
    assert(VideoRequests==BeforeVideo+1); /* failed clips do not repeatedly retry */
    VideoMissing=false;
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(!VideoRequested); /* selection cancels before another frame is consumed */
    List=OverlayList(Screen); assert(!lv_obj_is_visible(List));
    ArtReady=true; DrawScreen(&Menu, Screen);
    const uint64_t TapAt=ClockMs;
    ClockMs=TapAt+1499; DrawScreen(&Menu, Screen); assert(!VideoRequested);
    ClockMs=TapAt+1500; DrawScreen(&Menu, Screen); assert(VideoRequested);
    VideoReady=true; DrawScreen(&Menu, Screen);
    /* Short held presses and rapid taps never summon the list. */
    HeldBits=kButtonBits_Up; Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(!lv_obj_is_visible(List));
    ClockMs+=349; DrawScreen(&Menu, Screen); assert(!lv_obj_is_visible(List));
    HeldBits=0; DrawScreen(&Menu, Screen); assert(!lv_obj_is_visible(List));
    for(unsigned I=0;I<4;++I) {
        Menu.fnOnButton(I%2?kButton_Up:kButton_Down,kButtonState_Pressed,NULL);
        DrawScreen(&Menu, Screen); assert(!lv_obj_is_visible(List)); ClockMs+=50;
    }
    /* A sustained hold displays five rows over the frozen video frame. */
    HeldBits=kButtonBits_Down; Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    ClockMs+=350; DrawScreen(&Menu, Screen); assert(lv_obj_is_visible(List));
    Snapshot("backups-list-frozen-video");
    assert(Frame[44*160+16].full>0 && Frame[44*160+16].full<0xffff);
    HeldBits=0; DrawScreen(&Menu, Screen);
    ClockMs+=425; DrawScreen(&Menu, Screen); assert(lv_obj_get_style_opa(List,0)==LV_OPA_COVER);
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
    assert(lv_obj_is_visible(List)); /* taps fine-tune the pinned selector */
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(!lv_obj_is_visible(List));
    Menu.fnOnTransition(NULL);
    lv_refr_now(NULL);
    /* Select routes to cheats without launching; toggles are per option and B
     * returns to the same game. Long descriptions use the existing marquee. */
    RomBrowserUI_RegisterAsync(NULL);
    DrawScreen(&Menu,Screen);
    unsigned BeforeCheatStarts=Starts;
    Button_ResetAll(); Button_Update(1u<<kButton_Select);
    const ButtonState_t PhysicalSelect=Button_GetState(kButton_Select);
    assert(PhysicalSelect==kButtonState_Pressed);
    Menu.fnOnButton(kButton_Select,PhysicalSelect,NULL); DrawScreen(&Menu,Screen);
    assert(Text(Screen,"CHEATS") && Text(Screen,"DISABLE ALL") && Starts==BeforeCheatStarts);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(CheatEnabled[1] && Text(Screen,"1 ON - NEXT LAUNCH")); Snapshot("cheats-enabled");
    Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen); assert(Text(Screen,"CHEATS"));
    CheatError=ESP_ERR_INVALID_STATE;
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Text(Screen,"CONFLICTING CHEATS\nTURN OTHER OPTIONS OFF")); Snapshot("cheats-conflict");
    CheatError=ESP_OK; Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Text(Screen,"1 ON - NEXT LAUNCH"));
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(!CheatEnabled[1] && Text(Screen,"0 ON - NEXT LAUNCH"));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    CheatError=ESP_ERR_NOT_FOUND;
    Menu.fnOnButton(kButton_Select,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(Text(Screen,"NO CHEATS\nFOR THIS GAME")); Snapshot("cheats-unavailable");
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    CheatError=ESP_OK; assert(Starts==BeforeCheatStarts);
    Menu.fnOnTransition(NULL);
    RomBrowserUI_RegisterAsync(&Async);
    DrawScreen(&Menu,Screen); JobReady=true; DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_Select,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(AsyncAction==kRomActionCheatsOpen && Text(Screen,"READING CHEATS..."));
    JobReady=true; DrawScreen(&Menu,Screen); assert(Text(Screen,"DISABLE ALL"));
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    assert(AsyncAction==kRomActionCheatsView && AsyncIndex==1);
    JobReady=true; DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
    Menu.fnOnTransition(NULL);
    /* GAME LIST: LIST ONLY. The list is up without scrolling, no cover or clip is read,
     * Select opens cheats from the list and A starts the game straight away. */
    TestListOnly=true;
    { const unsigned BeforeListOnlyArt=ArtRequests;
      DrawScreen(&Menu,Screen); JobReady=true; DrawScreen(&Menu,Screen);
      ClockMs+=3000; DrawScreen(&Menu,Screen);
      lv_obj_t *OnlyList=OverlayList(Screen); assert(OnlyList && lv_obj_is_visible(OnlyList));
      assert(Text(Screen,"A:PLAY B:BACK") && ArtRequests==BeforeListOnlyArt && !VideoRequested);
      Snapshot("backups-list-only");
      Menu.fnOnButton(kButton_Select,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
      assert(AsyncAction==kRomActionCheatsOpen);
      JobReady=true; DrawScreen(&Menu,Screen);
      Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
      Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu,Screen);
      assert(lv_obj_is_visible(OverlayList(Screen)) && ArtRequests==BeforeListOnlyArt);
      Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
      assert(AsyncAction==kRomActionStart); /* no preview step */
      JobReady=true; DrawScreen(&Menu,Screen); }
    Menu.fnOnTransition(NULL); TestListOnly=false;
    lv_mem_monitor_t BeforeCycles, AfterCycles;
    lv_mem_monitor(&BeforeCycles);
    for (unsigned Cycle=0; Cycle<100; ++Cycle) {
        DrawScreen(&Menu, Screen); JobReady=true; DrawScreen(&Menu, Screen);
        ArtReady=true; DrawScreen(&Menu, Screen);
        HeldBits=kButtonBits_Down; Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL); DrawScreen(&Menu, Screen);
        ClockMs+=350; DrawScreen(&Menu, Screen);
        HeldBits=0; DrawScreen(&Menu, Screen);
        ClockMs+=425; DrawScreen(&Menu, Screen); /* close with the selector pinned */
        lv_refr_now(NULL);
        Menu.fnOnTransition(NULL);
        lv_refr_now(NULL);
    }
    lv_mem_monitor(&AfterCycles);
    assert(AfterCycles.free_size==BeforeCycles.free_size);
    RomBrowserUI_RegisterAsync(NULL);
    lv_obj_t *Background = lv_img_create(Screen);
    lv_img_set_src(Background, &menu_system);
    lv_obj_set_pos(Background, 16, 7);
    CartBackupUI_RegisterStartCallback(BackupStart);
    CartBackupUI_Draw(Screen);
    assert(Text(Screen, "BACK UP\nTO SD CARD"));
    lv_obj_t *Button = lv_obj_get_child(Screen, lv_obj_get_child_cnt(Screen) - 2);
    assert(lv_obj_get_style_radius(Button, 0) == LV_RADIUS_CIRCLE);
    assert(lv_obj_get_child_cnt(Button) == 2);
    Snapshot("cart-backup-button");
    PCMode = kPCBackupModeState_On;
    CartBackupUI_Draw(Screen);
    assert(Text(Screen, "DISABLE\nUSB TRANSFERS\nIN SYSTEM\nSETTINGS"));
    CartBackupUI_OnButton(kButton_A, kButtonState_Pressed, NULL);
    CartBackupUI_Draw(Screen);
    assert(BackupStarts == 0);
    assert(Text(Screen, "DISABLE\nUSB TRANSFERS\nIN SYSTEM\nSETTINGS"));
    Snapshot("cart-backup-disable-magician");
    PCMode = kPCBackupModeState_Off;
    CartBackupUI_Draw(Screen);
    assert(Text(Screen, "BACK UP\nTO SD CARD"));
    CartBackupUI_OnButton(kButton_A, kButtonState_Pressed, NULL);
    assert(BackupStarts == 1);
    CartBackupUI_OnTransition(NULL);
    lv_obj_del(Background);
    WifiFilesUI_Register(WifiToggle, WifiSnapshot);
    WifiFilesUI_RegisterNetwork(WifiScanStart,WifiScanSnapshot,WifiJoin);
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-inline-off");
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
    WifiFilesUI_Draw(Screen);
    lv_obj_t *WifiPanel = lv_obj_get_child(Screen, -1);
    /* Reproduce the enclosing SYSTEM list raising its text on later frames. */
    lv_obj_t *SystemText = lv_label_create(Screen);
    lv_label_set_text_static(SystemText, "SYSTEM MENU UNDERLAY");
    lv_obj_set_pos(SystemText, 18, 48);
    lv_obj_move_foreground(SystemText);
    WifiFilesUI_Draw(Screen);
    assert(lv_obj_get_child(Screen, -1) == WifiPanel);
    Snapshot("wifi-files-off");
    lv_obj_del(SystemText);
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);assert(WifiEnabled);
    WifiStatus.Busy=WifiStatus.Ready=true;
    Menu.fnOnButton(kButton_Select,kButtonState_Pressed,NULL);
    WifiFilesUI_Draw(Screen);assert(SetupCalls==1);
    WifiScan.Count=2;
    strcpy(WifiScan.Entries[0].SSID,"Home network with long name");
    WifiScan.Entries[0].Secure=WifiScan.Entries[0].Supported=true;
    strcpy(WifiScan.Entries[1].SSID,"Guest");WifiScan.Entries[1].Supported=true;
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-networks");
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-keyboard");
    WifiFilesUI_OnButton(kButton_Start,kButtonState_Pressed,NULL);
    WifiFilesUI_Draw(Screen);assert(Text(Screen,"8+ characters"));
    for(int I=0;I<8;I++)WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_Select,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_Select,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_Right,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-symbols");
    WifiFilesUI_OnButton(kButton_Start,kButtonState_Pressed,NULL);
    assert(!strcmp(JoinedPassword,"aaaaaaaaA!") && !strcmp(JoinedSSID,"Home network with long name"));
    /* Reach every printable ASCII character using only device controls. */
    bool Characters[127]={0};
    for(unsigned Page=0;Page<3;Page++) {
        WifiFilesUI_OnButton(kButton_Select,kButtonState_Pressed,NULL);WifiFilesUI_Draw(Screen);
        WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
        for(unsigned I=0;I<Page;I++)WifiFilesUI_OnButton(kButton_Select,kButtonState_Pressed,NULL);
        for(unsigned I=0;I<36;I++) {
            WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);
            WifiFilesUI_OnButton(kButton_Right,kButtonState_Pressed,NULL);
        }
        WifiFilesUI_OnButton(kButton_Start,kButtonState_Pressed,NULL);
        if(Page<2)assert(strstr(JoinedPassword,"0123456789"));
        for(unsigned I=0;JoinedPassword[I];I++)Characters[(unsigned char)JoinedPassword[I]]=true;
    }
    for(unsigned C=32;C<=126;C++)assert(Characters[C]);
    WifiStatus.Network.Connected=true;strcpy(WifiStatus.Network.Address,"192.168.123.123");strcpy(WifiStatus.AccessCode,"012345");
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-router");
    assert(Text(Screen,"192.168.123.123") && Text(Screen,"Code 012345") && WifiFilesUI_IsConnected());
    assert(WifiFilesUI_IsBusy());
    assert(WifiFilesUI_HandlesButton(kButton_A));
    assert(!WifiFilesUI_HandlesButton(kButton_Left));
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL);
    assert(WifiEnabled && !WifiFilesUI_IsOpen());
    WifiFilesUI_Draw(Screen);Snapshot("wifi-files-inline-connected");
    assert(!WifiFilesUI_HandlesButton(kButton_Up) && !WifiFilesUI_HandlesButton(kButton_Right));
    /* Leaving Wi-Fi must not touch SD/art/preview/launch while its lease is held. */
    WifiFilesUI_OnTransition(NULL);
    unsigned BeforeWifiOpens=Opens,BeforeWifiStarts=Starts,BeforeWifiArts=ArtRequests;
    DrawScreen(&Menu,Screen);
    assert(Text(Screen,"WI-FI ACTIVE\nTURN WI-FI OFF TO PLAY"));
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);
    DrawScreen(&Menu,Screen);
    assert(Opens==BeforeWifiOpens && Starts==BeforeWifiStarts && ArtRequests==BeforeWifiArts);
    Snapshot("wifi-files-background-backups");
    Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    assert(WifiEnabled && WifiFilesUI_IsConnected());
    Snapshot("wifi-files-background-system");
    Menu.fnOnTransition(NULL);
    CartBackupUI_Draw(Screen);assert(Text(Screen,"TURN OFF\nWI-FI\nTO BACK UP"));
    unsigned BeforeWifiBackups=BackupStarts;CartBackupUI_OnButton(kButton_A,kButtonState_Pressed,NULL);assert(BackupStarts==BeforeWifiBackups);
    CartBackupUI_OnTransition(NULL);
    WifiFilesUI_Draw(Screen);WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);WifiFilesUI_Draw(Screen);
    WifiFilesUI_OnButton(kButton_Down,kButtonState_Pressed,NULL);
    WifiFilesUI_OnButton(kButton_A,kButtonState_Pressed,NULL);assert(!WifiEnabled);
    WifiFilesUI_OnTransition(NULL);
    /* Use the actual SYSTEM list, including Serial, for full-layout coverage. */
    Menu.fnOnTransition(NULL);
    TabCollection_t SystemList={0};sys_dlist_init(&SystemList.WidgetList);
    TabItem_t Items[6]={0};
    const char *Names[]={"FIRMWARE","PLAYER #","CART BACKUP","USB TRANSFERS","WI-FI","SERIAL #"};
    for(unsigned I=0;I<6;I++){Items[I].Widget.Name=Names[I];assert(Tab_AddItem(&SystemList,&Items[I],Screen)==kOSD_Result_Ok);}
    Items[4].Widget.fnDraw=WifiFilesUI_Draw;Items[4].Widget.fnOnButton=WifiFilesUI_OnButton;Items[4].Widget.fnOnTransition=WifiFilesUI_OnTransition;
    SystemList.pCurrent=&Items[4];SystemTab->Menu=&SystemList;
    SystemTab->Widget.fnDraw=TabList_Draw;SystemTab->Widget.fnOnButton=Tab_OnButton;SystemTab->Widget.fnOnTransition=TabList_OnTransition;
    DrawScreen(&Menu,Screen);Snapshot("wifi-system-full-list");
    assert(lv_obj_get_y(Items[5].DataObj)+lv_obj_get_height(Items[5].DataObj)<130);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    assert(SystemList.pCurrent==&Items[5]);Snapshot("wifi-system-serial-selected");
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    assert(WifiFilesUI_IsOpen());Snapshot("wifi-system-connected-open");
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    assert(!WifiFilesUI_IsOpen() && WifiFilesUI_IsBusy());
    Menu.fnOnTransition(NULL);
    /* The Display tab's eight rows: every name fits left of the divider, and the
     * divider stays inside the menu frame. */
    {
        static TabCollection_t DisplayList={0};sys_dlist_init(&DisplayList.WidgetList);
        static TabItem_t DisplayItems[8]={0};
        const char *DisplayNames[]={"FRAME BLEND","TRANSITIONS","SCREEN FIT","GG SCREEN","LOW BATTERY","GB SCREEN","COLOR TEMP","GAME LIST"};
        for(unsigned I=0;I<8;I++){DisplayItems[I].Widget.Name=DisplayNames[I];assert(Tab_AddItem(&DisplayList,&DisplayItems[I],Screen)==kOSD_Result_Ok);}
        DisplayList.pCurrent=&DisplayItems[1];
        /* The real tabs, not System standing in for them: each has its own frame. */
        const MenuTab_t DisplayTab={.Widget={.Name="MenuDisplay",.fnDraw=TabList_Draw,.fnOnButton=Tab_OnButton,.fnOnTransition=TabList_OnTransition},
            .pImageDesc=&menu_display,.Menu=&DisplayList,.Accent=lv_color_make(0xFF,0x80,0)};
        memcpy(DisplayMenuTab,&DisplayTab,sizeof(DisplayTab));
        for(unsigned I=0;I<3;I++){Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);}   /* Palette, Controls, Display */
        assert(VisibleText(Screen,"GAME LIST"));
        DisplayItems[3].Widget.fnDraw=GgScreen_Draw;DisplayItems[3].Widget.fnOnButton=GgScreen_OnButton;DisplayItems[3].Widget.fnOnTransition=GgScreen_OnTransition;
        DrawScreen(&Menu,Screen);Snapshot("display-list");
        for(unsigned I=0;I<8;I++){lv_obj_update_layout(DisplayItems[I].DataObj);   /* left of the divider at x=72 */
            assert(lv_obj_get_x(DisplayItems[I].DataObj)+lv_obj_get_width(DisplayItems[I].DataObj)<=71);}
        /* The last row stays inside the menu frame, like System's eight rows. */
        assert(!FindText(Screen,"STREAMING"));
        assert(lv_obj_get_y(DisplayItems[7].DataObj)+lv_obj_get_height(DisplayItems[7].DataObj)<=7+35+8*11);
        Menu.fnOnTransition(NULL);
        /* GB SCREEN and COLOR TEMP are in the list only in original Game Boy games and GG SCREEN only in
         * Game Gear games: never both, no gap, and Up and Down pass over the missing one. */
        assert(!GgScreen_IsShown());
        DisplayItems[3].fnIsShown=GgScreen_IsShown;DisplayItems[5].fnIsShown=DisplayItems[6].fnIsShown=PaletteActive;GgScreen_RegisterIsGameGearCb(GameGearGame);
        static const struct{bool Color,GameGear;const char *Name;unsigned Rows,Step;}Kinds[]={
            {false,false,"display-gb",7,11},{true,true,"display-gg",6,11},{true,false,"display-other",5,13}};
        for(unsigned K=0;K<3;K++){
            ColorGame=Kinds[K].Color;IsGameGearGame=Kinds[K].GameGear;DisplayList.pCurrent=&DisplayItems[0];
            DrawScreen(&Menu,Screen);Snapshot(Kinds[K].Name);
            lv_obj_update_layout(Screen);assert(lv_obj_get_y(DisplayList.pSelectedObj)==lv_obj_get_y(DisplayList.pCurrent->DataObj)-2);
            assert((FindText(Screen,"GB SCREEN")!=NULL)==!Kinds[K].Color && (FindText(Screen,"GG SCREEN")!=NULL)==Kinds[K].GameGear);
            assert((FindText(Screen,"COLOR TEMP")!=NULL)==!Kinds[K].Color);
            for(unsigned I=0,Row=0;I<8;I++){
                if(!Tab_IsShown(&DisplayItems[I]))continue;
                assert(DisplayList.pCurrent==&DisplayItems[I]);lv_obj_update_layout(DisplayItems[I].DataObj);
                assert(lv_obj_get_y(DisplayItems[I].DataObj)-lv_obj_get_y(DisplayItems[0].DataObj)==(int)(Row++*Kinds[K].Step));
                Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
                if(I==7)assert(Row==Kinds[K].Rows);
            }
            assert(DisplayList.pCurrent==&DisplayItems[0]);
            Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);
            assert(DisplayList.pCurrent==&DisplayItems[Kinds[K].Color?4:6]);DrawScreen(&Menu,Screen);
        }
        /* The game changes while a row that only the old one has is selected. */
        ColorGame=false;DisplayList.pCurrent=&DisplayItems[5];DrawScreen(&Menu,Screen);
        ColorGame=true;DrawScreen(&Menu,Screen);assert(DisplayList.pCurrent==&DisplayItems[7] && !FindText(Screen,"GB SCREEN"));
        ColorGame=false;DrawScreen(&Menu,Screen);lv_obj_update_layout(Screen);assert(lv_obj_get_y(DisplayList.pSelectedObj)==lv_obj_get_y(DisplayList.pCurrent->DataObj)-2);   /* GAME LIST moved down */
        ColorGame=true;DrawScreen(&Menu,Screen);lv_obj_update_layout(Screen);assert(lv_obj_get_y(DisplayList.pSelectedObj)==lv_obj_get_y(DisplayList.pCurrent->DataObj)-2);
        ColorGame=false;DisplayItems[3].fnIsShown=DisplayItems[5].fnIsShown=DisplayItems[6].fnIsShown=NULL;Menu.fnOnTransition(NULL);
        /* GG SCREEN: FULL by default, saved and sent when changed; SCREEN FIT has
         * no say in a Game Gear game, and GG SCREEN none in any other. */
        unsigned Sent=PictureUpdates;GgScreen_RegisterOnUpdateCb(PictureUpdated);
        DisplayList.pCurrent=&DisplayItems[3];DrawScreen(&Menu,Screen);Snapshot("gg-screen-full");
        assert(VisibleText(Screen,"FULL") && VisibleText(Screen,"4:3"));
        SettingValue_t Stretch={.eType=kSettingDataType_U8,.U8=1};
        assert(!GgScreen_PictureBit(true) && !GgScreen_PictureBit(false));
        assert(LynxStretch_ApplySetting(&Stretch)==kOSD_Result_Ok);
        assert(!GgScreen_PictureBit(true) && GgScreen_PictureBit(false));
        assert(GgScreen_OnButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent);
        assert(GgScreen_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+1);
        assert(SavedKey==kSettingKey_GgScreen && SavedValue==1 && GgScreen_PictureBit(true));
        DrawScreen(&Menu,Screen);Snapshot("gg-screen-4x3");
        Stretch.U8=0;assert(LynxStretch_ApplySetting(&Stretch)==kOSD_Result_Ok);
        assert(GgScreen_PictureBit(true) && !GgScreen_PictureBit(false));
        assert(GgScreen_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==0 && !GgScreen_PictureBit(true));
        SettingValue_t Stored={.eType=kSettingDataType_U8,.U8=1};
        assert(GgScreen_ApplySetting(&Stored)==kOSD_Result_Ok && GgScreen_PictureBit(true));
        Stored.U8=7;assert(GgScreen_ApplySetting(&Stored)==kOSD_Result_Ok && !GgScreen_PictureBit(true));
        Stored.eType=kSettingDataType_U32;assert(GgScreen_ApplySetting(&Stored)!=kOSD_Result_Ok);
        Menu.fnOnTransition(NULL);
        /* FRAME BLEND: OFF, LIGHT (the old ON, same saved value), STRONG, TRAILS. */
        DisplayItems[0].Widget.fnDraw=FrameBlend_Draw;DisplayItems[0].Widget.fnOnButton=FrameBlend_OnButton;DisplayItems[0].Widget.fnOnTransition=FrameBlend_OnTransition;
        Sent=PictureUpdates;FrameBlend_RegisterOnUpdateCb(PictureUpdated);DisplayList.pCurrent=&DisplayItems[0];
        SettingValue_t Blend={.eType=kSettingDataType_U8,.U8=1};
        assert(FrameBlend_ApplySetting(&Blend)==kOSD_Result_Ok && FrameBlend_GetState()==kFrameBlendState_Light);
        DrawScreen(&Menu,Screen);Snapshot("frame-blend-light");
        assert(VisibleText(Screen,"OFF") && VisibleText(Screen,"LIGHT") && VisibleText(Screen,"STRONG") && VisibleText(Screen,"TRAILS"));
        assert(FrameBlend_EnableBit(true) && FrameBlend_EnableBit(false) && !FrameBlend_StrongBit());
        assert(FrameBlend_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+1);
        assert(SavedKey==kSettingKey_FrameBlend && SavedValue==2 && FrameBlend_GetState()==kFrameBlendState_Strong);
        assert(FrameBlend_EnableBit(true) && FrameBlend_EnableBit(false) && FrameBlend_StrongBit());
        DrawScreen(&Menu,Screen);Snapshot("frame-blend-strong");
        assert(FrameBlend_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==3);
        assert(!FrameBlend_EnableBit(true) && FrameBlend_EnableBit(false) && FrameBlend_StrongBit());   /* LIGHT on the other cores */
        DrawScreen(&Menu,Screen);Snapshot("frame-blend-trails");
        assert(FrameBlend_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==0 && FrameBlend_GetState()==kFrameBlendState_Off);
        assert(!FrameBlend_EnableBit(true) && !FrameBlend_EnableBit(false) && !FrameBlend_StrongBit());
        DrawScreen(&Menu,Screen);Snapshot("frame-blend-off");
        assert(FrameBlend_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==3);
        assert(FrameBlend_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==2);
        assert(FrameBlend_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==1 && PictureUpdates==Sent+6);
        Blend.U8=9;assert(FrameBlend_ApplySetting(&Blend)==kOSD_Result_Ok && FrameBlend_GetState()==kFrameBlendState_Light);
        Blend.U8=0;assert(FrameBlend_ApplySetting(&Blend)==kOSD_Result_Ok && FrameBlend_GetState()==kFrameBlendState_Off);
        /* GB SCREEN: OFF, 1989 and POCKET; the core's part (trails) is a spare bit of the palette. */
        DisplayItems[5].Widget.fnDraw=GbLook_Draw;DisplayItems[5].Widget.fnOnButton=GbLook_OnButton;DisplayItems[5].Widget.fnOnTransition=GbLook_OnTransition;
        Menu.fnOnTransition(NULL);DisplayList.pCurrent=&DisplayItems[5];Sent=PictureUpdates;GbLook_RegisterOnUpdateCb(PictureUpdated);
        const uint64_t Spare=0x0000800080008000ull,User=0x0123456701234567ull,Own=User&~Spare;
        assert(!GbLook_IsOn() && GbLook_Background(User|Spare)==Own && GbLook_Background(1ull<<63)==1ull<<63 && GbLook_Object(User)==User);
        DrawScreen(&Menu,Screen);Snapshot("gb-look-off");
        static const uint64_t Shades[]={0,0x218621E9226D2313ull,0x2D8B31EE3E924AF5ull};
        static const struct{Button_t Button;uint8_t Look,Saved;}Steps[]={       /* A: next, B: previous */
            {kButton_A,1,1},{kButton_A,2,2},{kButton_A,0,3},{kButton_B,2,2},{kButton_B,1,1},{kButton_B,0,0}};
        for(unsigned I=0;I<sizeof(Steps)/sizeof(*Steps);I++){
            const unsigned Look=Steps[I].Look;
            assert(GbLook_OnButton(Steps[I].Button,kButtonState_Pressed,NULL)==kOSD_Result_Ok && GbLook_IsOn()==(Look!=0) && PictureUpdates==Sent+I+1);
            assert(SavedKey==kSettingKey_GbLook && SavedValue==Steps[I].Saved);
            assert(GbLook_Background(User)==(Look?Shades[Look]|0x8000ull:Own) && GbLook_Object(User)==(Look?Shades[Look]:User));
            DrawScreen(&Menu,Screen);if(I==0)Snapshot("gb-look-on");if(I==1)Snapshot("gb-look-pocket");
            assert(VisibleText(Screen,"OFF") && VisibleText(Screen,"1989") && VisibleText(Screen,"POCKET") && !VisibleText(Screen,"ON"));
        }
        assert(!GbLook_IsOn());
        /* Menu+A+B (GbLook_Set) brings back the last look, also after a restart. */
        for(unsigned Look=1;Look<=2;Look++){
            SettingValue_t Stored={.eType=kSettingDataType_U8,.U8=(uint8_t)Look};
            assert(GbLook_ApplySetting(&Stored)==kOSD_Result_Ok && GbLook_Object(User)==Shades[Look]);
            GbLook_Set(false);assert(!GbLook_IsOn() && SavedValue==(Look==2?3:0));
            const uint8_t Off=(uint8_t)SavedValue;
            Stored.U8=(uint8_t)(3-Look);assert(GbLook_ApplySetting(&Stored)==kOSD_Result_Ok);   /* forget it */
            Stored.U8=Off;assert(GbLook_ApplySetting(&Stored)==kOSD_Result_Ok && !GbLook_IsOn());
            GbLook_Set(true);assert(GbLook_Object(User)==Shades[Look] && SavedValue==(int)Look);
        }
        /* Choosing a blend or a palette shows that one. */
        GbLook_Set(true);
        assert(FrameBlend_OnButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && GbLook_IsOn());
        assert(FrameBlend_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && !GbLook_IsOn() && GbLook_Background(User)==Own);
        SettingValue_t Look={.eType=kSettingDataType_U8,.U8=1};assert(GbLook_ApplySetting(&Look)==kOSD_Result_Ok && GbLook_IsOn());
        static const uint8_t NotOn[]={0,3,4,0x81,77};
        for(unsigned I=0;I<sizeof(NotOn);I++){Look.U8=NotOn[I];assert(GbLook_ApplySetting(&Look)==kOSD_Result_Ok && !GbLook_IsOn());}
        GbLook_Set(false);Menu.fnOnTransition(NULL);
        /* CROSSTALK: on unless switched off, in the second sprite palette's message and only with a look. */
        {
            static TabItem_t Crosstalk={.Widget={.Name="CROSSTALK",.fnDraw=GbLook_DrawCrosstalk,.fnOnButton=GbLook_OnCrosstalkButton,.fnOnTransition=GbLook_OnCrosstalkTransition},.fnIsShown=GbLook_IsOn};
            assert(Tab_AddItem(&DisplayList,&Crosstalk,Screen)==kOSD_Result_Ok);
            /* eight rows, as in an original Game Boy game: GG SCREEN is not there */
            DisplayItems[3].fnIsShown=GgScreen_IsShown;IsGameGearGame=false;DisplayList.pCurrent=&DisplayItems[5];
            DrawScreen(&Menu,Screen);assert(!FindText(Screen,"CROSSTALK") && GbLook_Object1(User)==User);
            GbLook_Set(true);const uint64_t On=GbLook_Object(User);
            DrawScreen(&Menu,Screen);assert(FindText(Screen,"CROSSTALK") && GbLook_Object1(User)==On && (On&Spare)==0);
            DisplayList.pCurrent->Widget.fnOnTransition(NULL);DisplayList.pCurrent=&Crosstalk;DrawScreen(&Menu,Screen);Snapshot("crosstalk-on");
            assert(VisibleText(Screen,"OFF") && VisibleText(Screen,"ON") && !VisibleText(Screen,"1989"));
            lv_obj_update_layout(Screen);assert(lv_obj_get_x(Crosstalk.DataObj)+lv_obj_get_width(Crosstalk.DataObj)<=71);
            assert(lv_obj_get_y(Crosstalk.DataObj)+lv_obj_get_height(Crosstalk.DataObj)<=7+35+8*11);
            Sent=PictureUpdates;
            assert(GbLook_OnCrosstalkButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent);
            assert(GbLook_OnCrosstalkButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+1);
            assert(SavedKey==kSettingKey_Crosstalk && SavedValue==0 && GbLook_Object1(User)==(On|0x8000ull) && GbLook_Object(User)==On && GbLook_IsOn());
            DrawScreen(&Menu,Screen);Snapshot("crosstalk-off");
            GbLook_Set(false);assert(GbLook_Object1(User)==User);DrawScreen(&Menu,Screen);assert(!FindText(Screen,"CROSSTALK"));
            GbLook_Set(true);assert(GbLook_Object1(User)==(On|0x8000ull));      /* remembered */
            assert(GbLook_OnCrosstalkButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==1 && GbLook_Object1(User)==On);
            SettingValue_t X={.eType=kSettingDataType_U8,.U8=0};
            assert(GbLook_ApplyCrosstalk(NULL)!=kOSD_Result_Ok && GbLook_ApplyCrosstalk(&X)==kOSD_Result_Ok && GbLook_Object1(User)==(On|0x8000ull));
            X.U8=1;assert(GbLook_ApplyCrosstalk(&X)==kOSD_Result_Ok && GbLook_Object1(User)==On);
            GbLook_Set(false);DisplayItems[3].fnIsShown=NULL;Menu.fnOnTransition(NULL);
        }
        /* GRAIN: on unless switched off, in the second sprite palette's message and only with a look. */
        {
            static TabItem_t Grain={.Widget={.Name="GRAIN",.fnDraw=GbLook_DrawGrain,.fnOnButton=GbLook_OnGrainButton,.fnOnTransition=GbLook_OnGrainTransition},.fnIsShown=GbLook_IsOn};
            assert(Tab_AddItem(&DisplayList,&Grain,Screen)==kOSD_Result_Ok);
            /* nine rows, as in an original Game Boy game: GG SCREEN is not there */
            DisplayItems[3].fnIsShown=GgScreen_IsShown;IsGameGearGame=false;DisplayList.pCurrent=&DisplayItems[5];
            DrawScreen(&Menu,Screen);assert(!FindText(Screen,"GRAIN") && GbLook_Object1(User)==User);
            GbLook_Set(true);const uint64_t On=GbLook_Object(User);
            DrawScreen(&Menu,Screen);assert(FindText(Screen,"GRAIN") && GbLook_Object1(User)==On && (On&Spare)==0);
            DisplayList.pCurrent->Widget.fnOnTransition(NULL);DisplayList.pCurrent=&Grain;DrawScreen(&Menu,Screen);Snapshot("grain-on");
            assert(VisibleText(Screen,"OFF") && VisibleText(Screen,"ON") && !VisibleText(Screen,"1989"));
            lv_obj_update_layout(Screen);assert(lv_obj_get_x(Grain.DataObj)+lv_obj_get_width(Grain.DataObj)<=71);
            assert(lv_obj_get_y(Grain.DataObj)+lv_obj_get_height(Grain.DataObj)<=134);    /* the frame is at 137 */
            Sent=PictureUpdates;
            assert(GbLook_OnGrainButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent);
            assert(GbLook_OnGrainButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+1);
            assert(SavedKey==kSettingKey_Grain && SavedValue==0 && GbLook_Object1(User)==(On|0x80000000ull) && GbLook_Object(User)==On && GbLook_IsOn());
            DrawScreen(&Menu,Screen);Snapshot("grain-off");
            GbLook_Set(false);assert(GbLook_Object1(User)==User);DrawScreen(&Menu,Screen);assert(!FindText(Screen,"GRAIN"));
            GbLook_Set(true);assert(GbLook_Object1(User)==(On|0x80000000ull));      /* remembered */
            assert(GbLook_OnGrainButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==1 && GbLook_Object1(User)==On);
            SettingValue_t X={.eType=kSettingDataType_U8,.U8=0};
            assert(GbLook_ApplyGrain(NULL)!=kOSD_Result_Ok && GbLook_ApplyGrain(&X)==kOSD_Result_Ok && GbLook_Object1(User)==(On|0x80000000ull));
            X.U8=1;assert(GbLook_ApplyGrain(&X)==kOSD_Result_Ok && GbLook_Object1(User)==On);
            GbLook_Set(false);DisplayItems[3].fnIsShown=NULL;Menu.fnOnTransition(NULL);
        }
        /* COLOR TEMP for original games: NEUTRAL to WARM 5, saved apart from the color games' level,
         * sent in spare bits of the first sprite palette and never with GB SCREEN's colors. */
        DisplayItems[6].Widget.fnDraw=GBColorTemp_Draw;DisplayItems[6].Widget.fnOnButton=GBColorTemp_OnButton;DisplayItems[6].Widget.fnOnTransition=GBColorTemp_OnTransition;
        DisplayList.pCurrent=&DisplayItems[6];Sent=PictureUpdates;GBColorTemp_RegisterOnUpdateCb(PictureUpdated);
        {
            static const uint64_t Warmth[]={0,0x8000ull,0x80000000ull,0x80008000ull,0x800000000000ull,0x800000008000ull};
            const uint64_t Default=1ull<<63,Other=GBCColorTemp_GetLevel();
            #define OBJ0(P) GBColorTemp_Object0(GbLook_Object(P))
            /* DEFAULT's own top bit would send the message to the other sprite palette. */
            assert(OBJ0(Default)==0 && OBJ0(User|Spare|Default)==Own);
            DrawScreen(&Menu,Screen);Snapshot("gb-color-temp-neutral");assert(VisibleText(Screen,"NEUTRAL"));
            for(unsigned L=1;L<=6;L++){
                const unsigned Want=L<5?L:5;char Name[8];snprintf(Name,sizeof(Name),"WARM %u",Want);
                assert(GBColorTemp_OnButton(kButton_A,kButtonState_Pressed,NULL)==kOSD_Result_Ok);
                assert(SavedKey==kSettingKey_GBColorTemp && SavedValue==(int)Want && PictureUpdates==Sent+Want);
                assert(OBJ0(User)==(Own|Warmth[Want]) && OBJ0(Default)==Warmth[Want]);
                DrawScreen(&Menu,Screen);assert(VisibleText(Screen,Name));if(L==3)Snapshot("gb-color-temp-warm3");
            }
            assert(GBCColorTemp_GetLevel()==Other);
            /* GB SCREEN on: no warmth, and it comes back afterwards. A or B here leaves GB SCREEN. */
            GbLook_Set(true);assert((OBJ0(User)&Spare)==0);
            GbLook_Set(false);assert(OBJ0(User)==(Own|Warmth[5]));
            GbLook_Set(true);assert(GBColorTemp_OnButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && GbLook_IsOn());
            assert(GBColorTemp_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && !GbLook_IsOn() && OBJ0(User)==(Own|Warmth[4]));
            for(unsigned L=4;L-->0;)assert(GBColorTemp_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==(int)L && OBJ0(User)==(Own|Warmth[L]));
            SettingValue_t Level={.eType=kSettingDataType_U8,.U8=200};
            assert(GBColorTemp_ApplySetting(NULL)!=kOSD_Result_Ok && GBColorTemp_ApplySetting(&Level)==kOSD_Result_Ok && OBJ0(User)==(Own|Warmth[5]));
            Level.U8=0;assert(GBColorTemp_ApplySetting(&Level)==kOSD_Result_Ok && OBJ0(User)==Own);
            #undef OBJ0
        }
        Menu.fnOnTransition(NULL);
        /* DEAD LINES, in the Home tab: the amount, and LINE PATTERN under it. */
        {
            static TabCollection_t StatusList={0};sys_dlist_init(&StatusList.WidgetList);
            static TabItem_t StatusItems[4]={0};
            const char *StatusNames[]={"BRIGHTNESS","SILENT MODE","DEAD LINES","LINE PATTERN"};
            for(unsigned I=0;I<4;I++){StatusItems[I].Widget.Name=StatusNames[I];assert(Tab_AddItem(&StatusList,&StatusItems[I],Screen)==kOSD_Result_Ok);}
            StatusItems[2].Widget.fnDraw=DeadLines_Draw;StatusItems[2].Widget.fnOnButton=DeadLines_OnButton;StatusItems[2].Widget.fnOnTransition=DeadLines_OnTransition;
            StatusItems[3].fnIsShown=DeadLines_PatternIsShown;StatusItems[3].Widget.fnDraw=DeadLines_DrawPattern;StatusItems[3].Widget.fnOnButton=DeadLines_OnPatternButton;StatusItems[3].Widget.fnOnTransition=DeadLines_OnPatternTransition;
            StatusList.pCurrent=&StatusItems[2];
            const MenuTab_t StatusTab={.Widget={.Name="MenuStatus",.fnDraw=TabList_Draw,.fnOnButton=Tab_OnButton,.fnOnTransition=TabList_OnTransition},
                .pImageDesc=&menu_status,.Menu=&StatusList,.Accent=lv_color_make(0xFF,0,0)};
            memcpy(StatusMenuTab,&StatusTab,sizeof(StatusTab));
            Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);assert(VisibleText(Screen,"DEAD LINES"));
            Sent=PictureUpdates;DeadLines_RegisterOnUpdateCb(PictureUpdated);
            static const uint64_t Bits[]={0,1ull<<31,1ull<<47,1ull<<31|1ull<<47};
            assert(DeadLines_PaletteBits()==0);DrawScreen(&Menu,Screen);Snapshot("dead-lines-off");
            /* Off: no LINE PATTERN, and Down and Up pass over its place. */
            assert(!StatusItems[3].DataObj && !FindText(Screen,"LINE PATTERN"));
            Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);assert(StatusList.pCurrent==&StatusItems[0]);
            Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);assert(StatusList.pCurrent==&StatusItems[2]);
            uint16_t At=0;uint32_t Word=0;
            assert(!DeadLines_NextWord(true,&At,&Word));
            static const char *const Amounts[]={"OFF","FEW","SOME","MANY"};
            static const char *const Patterns[]={"MIXED","LEFT EDGE","BOTH EDGES","ALL OVER","ROWS TOO"};
            #define GREEN(Text) (lv_obj_get_style_bg_color(FindText(Screen,Text),0).full==lv_color_make(0x80,0xFF,0).full)
            for(unsigned I=1;I<=16;I++){        /* A: next, then B: previous */
                const unsigned Amount=I<=8?I%4:(16-I)%4;
                assert(DeadLines_OnButton(I<=8?kButton_A:kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+I);
                assert(SavedKey==kSettingKey_DeadLines && SavedValue==(int)Amount && DeadLines_PaletteBits()==Bits[Amount]);
                DrawScreen(&Menu,Screen);if(I<4){char Name[32];snprintf(Name,sizeof(Name),"dead-lines-%u",I);Snapshot(Name);}
                for(unsigned K=0;K<4;K++)assert(GREEN(Amounts[K])==(K==Amount));
                assert(!VisibleText(Screen,"MIXED"));
                assert((FindText(Screen,"LINE PATTERN")!=NULL)==(Amount!=0));
                if(Amount)for(unsigned K=2;K<4;K++){lv_obj_update_layout(StatusItems[K].DataObj);assert(lv_obj_get_x(StatusItems[K].DataObj)+lv_obj_get_width(StatusItems[K].DataObj)<=71);}
            }
            /* Picked an amount: Down goes to LINE PATTERN, the pattern in use green. */
            assert(DeadLines_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && DeadLines_OnButton(kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==2);DrawScreen(&Menu,Screen);
            Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);assert(StatusList.pCurrent==&StatusItems[3]);DrawScreen(&Menu,Screen);Snapshot("line-pattern-0");
            for(unsigned K=0;K<5;K++)assert(GREEN(Patterns[K])==(K==0));
            /* Inside the frame: its left edge runs on past the last choice, and the small battery is in the corner. */
            for(unsigned Y=60;Y<=128;Y++)assert(Frame[Y*160+9].full==Frame[60*160+9].full && Frame[Y*160+9].full!=lv_color_hex(0x111111).full);
            assert(Frame[11*160+127].full==lv_color_hex(0x80ff00).full);
            assert(!VisibleText(Screen,"FEW"));
            lv_obj_update_layout(Screen);
            {const lv_obj_t *Last=FindText(Screen,Patterns[4]);assert(lv_obj_get_y(Last)+lv_obj_get_height(Last)<=136);}
            for(unsigned I=1;I<=10;I++){
                const unsigned Pattern=I<=5?I%5:(10-I)%5;
                assert(DeadLines_OnPatternButton(I<=5?kButton_A:kButton_B,kButtonState_Pressed,NULL)==kOSD_Result_Ok && SavedValue==(int)(Pattern*4+2));
                assert(DeadLines_PaletteBits()==Bits[2] && PictureUpdates==Sent+18+I);
                DrawScreen(&Menu,Screen);if(I<5){char Name[32];snprintf(Name,sizeof(Name),"line-pattern-%u",I);Snapshot(Name);}
                for(unsigned K=0;K<5;K++)assert(GREEN(Patterns[K])==(K==Pattern));
            }
            assert(DeadLines_OnButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && DeadLines_OnPatternButton(kButton_Start,kButtonState_Pressed,NULL)==kOSD_Result_Ok && PictureUpdates==Sent+28);
            /* Every setting: what goes to the core is the pattern, once. */
            SettingValue_t Dead={.eType=kSettingDataType_U8};
            for(unsigned I=0;I<20;I++){
                Dead.U8=I;assert(DeadLines_ApplySetting(&Dead)==kOSD_Result_Ok && DeadLines_PaletteBits()==Bits[I%4]);
                /* never touches a color, the palette switch or the GB SCREEN bit */
                assert((DeadLines_PaletteBits()&~0x0000800080000000ull)==0);
                assert(!DeadLines_NextWord(false,&At,&Word));
                unsigned Words=0;
                while(DeadLines_NextWord(true,&At,&Word)){
                    uint8_t Column[16];DeadLines_BuildColumn(I/4,I%4-1,Words/2,Column);assert(At==Words && Words<320);
                    for(unsigned K=0;K<8;K++)assert((Word>>4*K&15)==Column[Words%2*8+K]);
                    Words++;
                }
                assert(Words==(I%4?320u:0u) && !DeadLines_NextWord(true,&At,&Word));
                DeadLines_Resend();assert(DeadLines_NextWord(true,&At,&Word)==(I%4!=0) && (I%4==0 || At==0));
            }
            /* A change while it is being sent starts over with the new one. */
            Dead.U8=5;assert(DeadLines_ApplySetting(&Dead)==kOSD_Result_Ok && DeadLines_NextWord(true,&At,&Word) && At==0 && DeadLines_NextWord(true,&At,&Word) && At==1);
            Dead.U8=6;assert(DeadLines_ApplySetting(&Dead)==kOSD_Result_Ok && DeadLines_NextWord(true,&At,&Word) && At==0);
            Dead.U8=20;assert(DeadLines_ApplySetting(&Dead)==kOSD_Result_Ok && DeadLines_PaletteBits()==0);
            Dead.eType=kSettingDataType_U32;assert(DeadLines_ApplySetting(&Dead)!=kOSD_Result_Ok);
            Menu.fnOnTransition(NULL);Menu.fnOnButton(kButton_Right,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
        }
        /* Menu+A+B (0x10C), menu closed (0x200): once, when everything is released. */
        {
            GbLookKeys_t K={0};uint32_t T=1000;
            #define KEY(Raw) GbLook_Keys(&K,(uint16_t)(Raw),T+=16)
            assert(!KEY(0x200)&&!KEY(0x300)&&!KEY(0x308)&&!KEY(0x30C)&&!KEY(0x30C)&&!KEY(0x304)&&!KEY(0x204)&&KEY(0x200)&&!KEY(0x200));
            assert(!KEY(0x30C)&&!KEY(0x30E)&&!KEY(0x30F)&&!KEY(0x30C)&&!KEY(0x200));          /* the reset combination */
            assert(!KEY(0x300)&&!KEY(0x308)&&!KEY(0x200));                                       /* Menu+A only */
            assert(!KEY(0x20C)&&!KEY(0x200));                                                    /* A+B in a game */
            assert(!KEY(0x10C)&&!KEY(0x000));                                                    /* menu open */
            assert(!KEY(0x30C));T+=500;assert(!KEY(0x200));                                      /* the release was never seen */
            assert(!KEY(0x30C)&&KEY(0x200));
            #undef KEY
        }
        {
            char *Bad[]={"gblook","3"},*Pocket[]={"gblook","2"},*Code[]={"gblook","1"},*Pal[]={"gblook","pal","FFFFFF","AA0000","005500","000000"},*Zero[]={"gblook","0"};
            assert(GbLook_Console(2,Bad)==1 && GbLook_Console(2,Code)==0 && (GbLook_Background(User)&Spare)==0x8000ull);
            assert(GbLook_Console(6,Pal)==0 && GbLook_Object(0)==0x0000014000157FFFull);
            assert(GbLook_Console(2,Pocket)==0 && GbLook_Object(0)==0x2D8B31EE3E924AF5ull);
            assert(GbLook_Console(2,Zero)==0 && GbLook_Background(User)==Own);
        }
        for(unsigned I=0;I<3;I++){Menu.fnOnButton(kButton_Right,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);}   /* back to System */
        Menu.fnOnTransition(NULL);
    }
    /* The Palette tab on the real menu frame: battery in the corner, 11 rows, every page inside. */
    {
        static const char *const Files[16]={"TU Blueberry Crush","TU DMG Bright","TU DMG Clean","TU DMG Weak Alt","TU DMG Weak","TU GBP Bright","TU GBP Clean","TU GBP Weak Alt",
            "TU GBP Weak","TU Grape Crush","TU Light Bright","TU Light Clean","TU Orange Crush","TU Paisley Park","TU Quicksilver","TU Strawberry Crush"};
        static const char *const BuiltIn[kNumPalettes]={"DEFAULT","BROWN","BLUE","PASTEL","GREEN","RED","DARK BLUE","ORANGE","DARK GREEN","DARK BROWN","GRAYSCALE","YELLOW","NEGATIVE","DMG1: GAMEBOY","DMG2: GAMEBOY"};
        char Path[128];mkdir("palette-menu-fixture",0700);
        for(unsigned I=0;I<16;I++){const uint8_t G[16]={255,255,255,(uint8_t)(I*16),200,(uint8_t)(255-I*16),60,60,90};
            snprintf(Path,sizeof(Path),"palette-menu-fixture/%s.gbp",Files[I]);FILE *F=fopen(Path,"wb");assert(F && fwrite(G,1,16,F)==16 && !fclose(F));}
        assert(CustomPal_LoadDir("palette-menu-fixture")==16);
        for(unsigned I=0;I<16;I++){snprintf(Path,sizeof(Path),"palette-menu-fixture/%s.gbp",Files[I]);unlink(Path);}
        rmdir("palette-menu-fixture");
        static TabCollection_t PaletteList;sys_dlist_init(&PaletteList.WidgetList);static TabItem_t PaletteItems[kStyle_MaxPalettes];
        for(unsigned I=0;I<Style_Count();I++){PaletteItems[I].Widget.Name=I<kNumPalettes?BuiltIn[I]:CustomPal_Name(I-kNumPalettes);
            PaletteItems[I].Widget.fnDraw=Style_Draw;PaletteItems[I].Widget.fnOnButton=Style_OnButton;PaletteItems[I].Widget.fnOnTransition=Style_OnTransition;
            assert(Tab_AddItem(&PaletteList,&PaletteItems[I],Screen)==kOSD_Result_Ok);}
        LV_IMG_DECLARE(menu_palette);
        const MenuTab_t PaletteTab={.Widget={.Name="MenuPalette",.fnDraw=TabTable_Draw,.fnOnButton=Tab_OnButton,.fnOnTransition=TabList_OnTransition},
            .pImageDesc=&menu_palette,.fnIsActive=PaletteActive,.Menu=&PaletteList,.Accent=lv_color_make(0x92,0x4E,0xD7)};
        memcpy(PaletteMenuTab,&PaletteTab,sizeof(PaletteTab));
        Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL);   /* from System */
        for(unsigned I=0;I<Style_Count();I++){
            DrawScreen(&Menu,Screen);lv_obj_t *Table=PaletteList.pSelectedObj;assert(Table);lv_obj_update_layout(Table);
            assert(lv_obj_get_y(Table)+lv_obj_get_height(Table)<=132 && lv_obj_get_x(Table)+lv_obj_get_width(Table)<=147);
            if(I==0 || I==21 || I==22 || I+1==Style_Count()){char Name[32];snprintf(Name,sizeof(Name),"palette-menu-%02u",I);Snapshot(Name);
                /* Arrows: more below on page 1, more above on page 2. Table at x=19, last row ends at y=129. */
                const uint16_t White=lv_color_white().full;const unsigned Down=Frame[131*160+19+65].full==White && Frame[134*160+19+65].full==White && Frame[134*160+19+62].full!=White;
                const unsigned Up=Frame[131*160+19+53].full==White && Frame[134*160+19+56].full==White && Frame[131*160+19+50].full!=White;
                assert(Down==(I<22) && Up==(I>=22));}
            Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);}
        assert(Style_GetCurrID()==kPalette_Default);
        /* A color game swaps in Color Temp, on the same frame with the corner battery. */
        LV_IMG_DECLARE(menu_palette_gbc);static TabCollection_t TempList;sys_dlist_init(&TempList.WidgetList);static TabItem_t TempItem;
        TempItem=(TabItem_t){.Widget={.Name="COLOR TEMP",.fnDraw=GBCColorTemp_Draw,.fnOnButton=GBCColorTemp_OnButton,.fnOnTransition=GBCColorTemp_OnTransition}};
        assert(Tab_AddItem(&TempList,&TempItem,Screen)==kOSD_Result_Ok);
        const MenuTab_t TempTab={.Widget={.Name="MenuColorTemp",.fnDraw=TabList_Draw,.fnOnButton=Tab_OnButton,.fnOnTransition=TabList_OnTransition},
            .pImageDesc=&menu_palette_gbc,.fnIsActive=ColorTempActive,.Menu=&TempList,.Accent=lv_color_make(0x92,0x4E,0xD7)};
        memcpy(ColorTempMenuTab,&TempTab,sizeof(TempTab));
        ColorGame=true;DrawScreen(&Menu,Screen);Snapshot("color-temp-menu");
        assert(VisibleText(Screen,"COLOR TEMP") && VisibleText(Screen,"NEUTRAL") && !PaletteList.pSelectedObj);
        assert(Frame[11*160+127].full!=lv_color_hex(0x111111).full);
        /* The whole frame, down to its bottom edge, looks like the Palette tab's. */
        static lv_color_t ColorFrame[160*144];memcpy(ColorFrame,Frame,sizeof(Frame));
        ColorGame=false;DrawScreen(&Menu,Screen);assert(PaletteList.pSelectedObj);Snapshot("palette-after-color");
        for(unsigned Y=86;Y<144;Y++)for(unsigned X=0;X<19;X++)assert(ColorFrame[Y*160+X].full==Frame[Y*160+X].full);
        for(unsigned Y=135;Y<144;Y++)for(unsigned X=0;X<160;X++)assert(ColorFrame[Y*160+X].full==Frame[Y*160+X].full);
        Menu.fnOnButton(kButton_Right,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);Menu.fnOnTransition(NULL);
    }
    /* Exercise the shipped seven-row System layout and actual native panel. */
    TabCollection_t StateList={0};sys_dlist_init(&StateList.WidgetList);
    TabItem_t StateItems[7]={0};
    const char *StateNames[]={"SAVE STATES","FIRMWARE","PLAYER #","CART BACKUP","USB TRANSFERS","WI-FI","SERIAL #"};
    for(unsigned I=0;I<7;I++){StateItems[I].Widget.Name=StateNames[I];assert(Tab_AddItem(&StateList,&StateItems[I],Screen)==kOSD_Result_Ok);}
    StateItems[0].Widget.fnDraw=NativeStateUI_Draw;StateItems[0].Widget.fnOnButton=NativeStateUI_OnButton;StateItems[0].Widget.fnOnTransition=NativeStateUI_OnTransition;
    StateList.pCurrent=&StateItems[0];SystemTab->Menu=&StateList;
    StateView=(NativeStateView){.Available=true,.Supported=true,.Slot=1};
    NativeStateUI_Register(StateRead,StateRequest,StateShortcuts);
    DrawScreen(&Menu,Screen);Snapshot("state-system-list");
    assert(lv_obj_get_y(StateItems[6].DataObj)+lv_obj_get_height(StateItems[6].DataObj)<=137);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    assert(NativeStateUI_IsOpen());Snapshot("state-empty");
    /* An empty slot opens on Save; Load is skipped; Cancel and B change nothing. */
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);Snapshot("state-slot-empty");
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateSaves==0 && StateLoads==0);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL);
    assert(NativeStateUI_IsOpen() && StateSaves==0);
    /* Save into slot 1, then slot 2 (Up from Cancel skips the empty Load). */
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    assert(StateSaves==1 && StateSlot==1);
    StateView.ValidMask=1;StateView.Valid=true;DrawScreen(&Menu,Screen);Snapshot("state-ready");
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateSaves==2 && StateSlot==2);
    StateView.ValidMask=3;StateView.Valid=true;DrawScreen(&Menu,Screen);Snapshot("state-two-slots");
    /* A saved slot opens on Load, so A, A never overwrites it. */
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    DrawScreen(&Menu,Screen);Snapshot("state-slot-saved");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateLoads==1 && StateSlot==1 && StateSaves==2);
    /* Slot 3 is empty: it opens on Save, and Load cannot be chosen. */
    Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_Down,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateLoads==1 && StateSaves==2);
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);
    StateView.Phase=kStateUIWaiting;DrawScreen(&Menu,Screen);Snapshot("state-waiting");
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL);
    assert(StateSaves==2 && NativeStateUI_IsOpen());
    StateView.Phase=kStateUISaved;DrawScreen(&Menu,Screen);Snapshot("state-saved");
    StateView.Phase=kStateUILoaded;DrawScreen(&Menu,Screen);Snapshot("state-restored");
    StateView.Available=false;StateView.Phase=kStateUIError;strcpy(StateView.Message,"Power off to recover");DrawScreen(&Menu,Screen);Snapshot("state-error");
    StateView.Available=true;StateView.Phase=kStateUIIdle;
    Menu.fnOnButton(kButton_Up,kButtonState_Pressed,NULL);
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateView.Shortcuts && StateSaves==2 && StateLoads==1);
    DrawScreen(&Menu,Screen);Snapshot("state-shortcuts");
    {   /* Color games swap Palette for Color Temp in the same tab cell and
         * icon, so the tab bar (rows 7-22) looks the same in both kinds. */
        static lv_color_t GameBoyTabs[160*16];
        memcpy(GameBoyTabs,&Frame[7*160],sizeof(GameBoyTabs));
        ColorGame=true;DrawScreen(&Menu,Screen);Snapshot("state-shortcuts-color-game");
        assert(memcmp(GameBoyTabs,&Frame[7*160],sizeof(GameBoyTabs))==0);
        ColorGame=false;DrawScreen(&Menu,Screen);
    }
    Menu.fnOnButton(kButton_Left,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);assert(NativeStateUI_IsOpen());
    Menu.fnOnButton(kButton_B,kButtonState_Pressed,NULL);DrawScreen(&Menu,Screen);assert(!NativeStateUI_IsOpen());
    NativeStateUI_RequestOpen();Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);assert(StateSaves==2 && !NativeStateUI_IsOpen());DrawScreen(&Menu,Screen);assert(NativeStateUI_IsOpen());
    /* The panel stays expanded after shortcut feedback closes the menu.
     * Gameplay presses must neither operate it nor queue actions for reopening. */
    MenuVisible=false;
    for(unsigned Flag=0x100;Flag<=0x200;Flag<<=1) {
        for(unsigned Key=0;Key<8;++Key) {
            Button_ResetAll();Button_Update(1u<<Key); /* Old queued UI event. */
            uint16_t Raw=Flag|(1u<<Key),SnapshotBits=0;
            /* The shortcut controller suppresses game bits, but physical
             * levels must survive to distinguish a release tail from a press. */
            Button_UpdateRouted(Raw,Flag);assert(Button_GetSnapshot(&SnapshotBits)>0 && SnapshotBits==Raw);
            assert(Button_GetState((Button_t)Key)==kButtonState_None);
            Menu.fnOnButton((Button_t)Key,kButtonState_Pressed,NULL);
            Button_Update(1u<<Key); /* Menu opens with the key still held. */
            assert(Button_GetState((Button_t)Key)==kButtonState_None);
            Button_Update(0);Button_Update(1u<<Key);
            assert(Button_GetState((Button_t)Key)==kButtonState_Pressed);
        }
    }
    assert(StateSaves==2 && StateLoads==1 && StateView.Shortcuts && NativeStateUI_IsOpen());
    assert(StateList.pCurrent==&StateItems[0]);
    Button_ResetAll();MenuVisible=true;
    Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);Menu.fnOnButton(kButton_A,kButtonState_Pressed,NULL);
    assert(StateLoads==2 && StateSlot==1);
    StateView.Supported=false;StateView.Valid=false;StateView.ValidMask=0;DrawScreen(&Menu,Screen);Snapshot("state-unsupported");
    Menu.fnOnTransition(NULL);
    puts("PASS: menu routing, list scrolling, exact file selection, progress, immediate completion, errors, cleanup, firmware layout");
    return 0;
}
