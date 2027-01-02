#pragma once

/* A setting's choices, one under the other on the right of the menu, the chosen one green. */

#include "osd_shared.h"
#include "lvgl.h"

void OptionRows_Draw(lv_obj_t *pParent, lv_obj_t **ppRows, const char *const *ppNames, unsigned Count, unsigned Chosen);
void OptionRows_Delete(lv_obj_t **ppRows, unsigned Count);
