/* The Palette tab's table with a full set of custom palettes: every page stays inside the menu. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lvgl.h"
#include "custom_palettes.h"
#include "osd_shared.h"
#include "settings.h"
#include "style.h"
#include "tab_shared.h"
#include "tab_list/tab_list.h"
#include "tab_table/tab_table.h"

OSD_Result_t Settings_Update(const SettingKey_t Key, const uint32_t Value) { (void)Key; (void)Value; return kOSD_Result_Ok; }
static lv_color_t Frame[160 * 144], Buffer[160 * 144];
static void Flush(lv_disp_drv_t *pDrv, const lv_area_t *pArea, lv_color_t *pPixels)
{
    for (int y = pArea->y1; y <= pArea->y2; ++y)
        for (int x = pArea->x1; x <= pArea->x2; ++x) Frame[y * 160 + x] = *pPixels++;
    lv_disp_flush_ready(pDrv);
}
static void Snapshot(const char *Name)
{
    lv_obj_invalidate(lv_scr_act());   /* the menu redraws after every button, Style_Update alone does not */
    lv_refr_now(NULL);
    const char *Dir = getenv("CHROMATIC_TEST_RENDER_DIR");
    if (Dir == NULL) return;
    char Path[512]; snprintf(Path, sizeof(Path), "%s/%s.ppm", Dir, Name);
    FILE *pFile = fopen(Path, "wb"); assert(pFile);
    fprintf(pFile, "P6\n160 144\n255\n");
    for (size_t i = 0; i < 160 * 144; ++i)
    {
        const lv_color32_t c = { .full = lv_color_to32(Frame[i]) };
        const unsigned char RGB[] = {c.ch.red, c.ch.green, c.ch.blue};
        fwrite(RGB, 1, 3, pFile);
    }
    fclose(pFile);
}

static const char *const BuiltIn[kNumPalettes] = {"DEFAULT", "BROWN", "BLUE", "PASTEL", "GREEN", "RED", "DARK BLUE", "ORANGE",
    "DARK GREEN", "DARK BROWN", "GRAYSCALE", "YELLOW", "NEGATIVE", "DMG1: GAMEBOY", "DMG2: GAMEBOY"};
static const char *const Files[16] = {"TU Blueberry Crush", "TU DMG Bright", "TU DMG Clean", "TU DMG Weak Alt", "TU DMG Weak",
    "TU GBP Bright", "TU GBP Clean", "TU GBP Weak Alt", "TU GBP Weak", "TU Grape Crush", "TU Light Bright", "TU Light Clean",
    "TU Orange Crush", "TU Paisley Park", "TU Quicksilver", "WWWWWWWWWWWWWWWWWWWWWWWWWWWW WWWW"};

int main(void)
{
    const char *Dir = "palette-tab-fixture"; char Path[160]; mkdir(Dir, 0700);
    for (unsigned I = 0; I < 16; ++I)
    {
        const uint8_t G[16] = {255, 255, 255, (uint8_t)(I * 16), 200, (uint8_t)(255 - I * 16), 60, 60, 90};
        snprintf(Path, sizeof(Path), "%s/%s.gbp", Dir, Files[I]);
        FILE *pFile = fopen(Path, "wb"); assert(pFile && fwrite(G, 1, 16, pFile) == 16 && !fclose(pFile));
    }
    assert(CustomPal_LoadDir(Dir) == 16 && Style_Count() == kNumPalettes + 16);
    for (unsigned I = 0; I < 16; ++I) { snprintf(Path, sizeof(Path), "%s/%s.gbp", Dir, Files[I]); unlink(Path); }
    rmdir(Dir);

    lv_init(); OSD_Common_Init();
    static lv_disp_draw_buf_t DrawBuffer; lv_disp_draw_buf_init(&DrawBuffer, Buffer, NULL, 160 * 144);
    static lv_disp_drv_t Driver; lv_disp_drv_init(&Driver);
    Driver.hor_res = 160; Driver.ver_res = 144; Driver.draw_buf = &DrawBuffer; Driver.flush_cb = Flush;
    lv_disp_drv_register(&Driver);
    lv_obj_t *Screen = lv_scr_act(); lv_obj_set_style_bg_color(Screen, lv_color_hex(0x111111), 0);

    static TabCollection_t List; sys_dlist_init(&List.WidgetList);
    static TabItem_t Items[kStyle_MaxPalettes];
    for (unsigned I = 0; I < Style_Count(); ++I)
    {
        Items[I].Widget.Name = I < kNumPalettes ? BuiltIn[I] : CustomPal_Name(I - kNumPalettes);
        Items[I].Widget.fnDraw = Style_Draw; Items[I].Widget.fnOnButton = Style_OnButton; Items[I].Widget.fnOnTransition = Style_OnTransition;
        assert(Tab_AddItem(&List, &Items[I], Screen) == kOSD_Result_Ok);
    }
    Tab_DrawCtx_t Ctx = {.pTabList = &List, .pScreen = Screen};
    /* All the way down, round to the top, one step up to the last palette, and reopening there. */
    for (unsigned Step = 0; Step < Style_Count() + 2; ++Step)
    {
        assert(TabTable_Draw(&Ctx) == kOSD_Result_Ok);
        lv_obj_t *pTable = List.pSelectedObj; lv_obj_update_layout(pTable);
        if (Step < Style_Count() ? (Step == 0 || Step == 21 || Step == 22 || Step + 1 == Style_Count()) : true)
        {
            char Name[40]; snprintf(Name, sizeof(Name), "palettes-%02u", Step); Snapshot(Name);
        }
        const int Bottom = lv_obj_get_y(pTable) + lv_obj_get_height(pTable), Right = lv_obj_get_x(pTable) + lv_obj_get_width(pTable);
        if (Bottom > 137 || Right > 150) { printf("step %u: table ends at x=%d y=%d\n", Step, Right, Bottom); return 1; }
        if (Step + 1 == Style_Count()) TabList_OnTransition(&List), Style_OnTransition(NULL);   /* menu closed and opened again */
        assert(Style_OnButton(Step == Style_Count() ? kButton_Up : kButton_Down, kButtonState_Pressed, NULL) == kOSD_Result_Ok);
    }
    return 0;
}
