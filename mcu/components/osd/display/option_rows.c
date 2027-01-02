#include "option_rows.h"

enum {
    kRowX_px = 77,
    kRowTop_px = 43,
    kRowStep_px = 17,       /* five fit */
    kRowW_px = 64,
    kRowH_px = 15,
};

/* Chosen: none is green when it is Count or more. */
void OptionRows_Draw(lv_obj_t *pParent, lv_obj_t **ppRows, const char *const *ppNames, unsigned Count, unsigned Chosen)
{
    for (unsigned i = 0; i < Count; i++)
    {
        lv_obj_t *pRow = ppRows[i];
        if (pRow == NULL)
        {
            pRow = ppRows[i] = lv_label_create(pParent);
            lv_obj_add_style(pRow, OSD_GetStyleTextBlack(), 0);
            lv_obj_set_size(pRow, kRowW_px, kRowH_px);
            lv_obj_align(pRow, LV_ALIGN_TOP_LEFT, kRowX_px, kRowTop_px + (lv_coord_t)i * kRowStep_px);
            lv_obj_set_style_text_align(pRow, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_pad_top(pRow, 4, 0);
            lv_obj_set_style_bg_opa(pRow, LV_OPA_COVER, 0);
            lv_label_set_text_static(pRow, ppNames[i]);
        }
        lv_obj_set_style_bg_color(pRow, i == Chosen ? lv_color_make(0x80, 0xFF, 0) : lv_color_make(0x70, 0x70, 0x70), 0);
    }
}

void OptionRows_Delete(lv_obj_t **ppRows, unsigned Count)
{
    for (unsigned i = 0; i < Count; i++)
    {
        if (ppRows[i] != NULL) { lv_obj_del(ppRows[i]); ppRows[i] = NULL; }
    }
}
