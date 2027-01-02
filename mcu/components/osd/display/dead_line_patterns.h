#pragma once

/* The DEAD LINES patterns as the Game Boy core stores them (vid_system_top.v): 16 cells of
 * 4 bits for every column. Cells 0-9 are 16 rows of the column each (the first has 15, the last
 * one); cell 15 of column y is the whole row y. A column's cell hides the row's. */

#include <stdint.h>

enum {
    kDeadLines_Columns = 160,
    kDeadLines_Rows = 144,
    kDeadLines_Bands = 10,
    kDeadLines_RowCell = 15,
    kNumDeadLinePatterns = 5,
    kNumDeadLineAmounts = 3,            /* FEW, SOME, MANY */
};

enum {                                  /* what a cell can be */
    kDeadCell_None = 0,
    kDeadCell_Solid = 8,                /* 1-8: eighths of the dead line shown */
    kDeadCell_Loose = 9,                /* half a second in every four it nearly works */
    kDeadCell_Loose2 = 10,              /* the same, a second later */
    kDeadCell_Dark = 15,                /* 12-15: stuck dark, 2, 4, 6, 8 eighths */
};

/* The cells of one column. Pattern 0-4, Amount 0-2; anything else gives no lines. */
void DeadLines_BuildColumn(unsigned Pattern, unsigned Amount, unsigned X, uint8_t Cells[16]);
