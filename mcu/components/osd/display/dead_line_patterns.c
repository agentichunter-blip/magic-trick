#include "dead_line_patterns.h"

#include <string.h>

/* Patterns 2-5 follow real worn Game Boys: which columns are dead was measured from photos in
 * repair guides (CREDITS.md). Pattern 1 is our own mix of everything that can go wrong. */

typedef enum Kind
{
    kKind_Solid,
    kKind_FadesUp,
    kKind_FadesDown,
    kKind_Faint,
    kKind_Weak,                         /* mostly gone, over the whole height */
    kKind_Loose,
    kKind_LooseUp,
    kKind_Dark,
    kKind_Row,
    kKind_FaintRow,
} Kind_t;

typedef struct Line
{
    uint8_t First, Last;
    uint8_t Kind;                       /* Kind_t */
    uint8_t Amounts;                    /* bit 0 FEW, bit 1 SOME, bit 2 MANY */
} Line_t;

enum { F = 1, S = 2, M = 4, SM = S | M, FSM = F | S | M };

/* 1: every kind of damage */
static const Line_t Mixed[] = {
    {94, 94, kKind_Solid, FSM}, {147, 147, kKind_Solid, FSM}, {150, 150, kKind_LooseUp, FSM},
    {121, 121, kKind_Solid, SM}, {155, 155, kKind_Solid, SM}, {19, 19, kKind_FadesUp, SM},
    {142, 142, kKind_FadesDown, SM}, {61, 61, kKind_Faint, SM}, {125, 125, kKind_Faint, SM},
    {3, 5, kKind_Solid, M}, {47, 47, kKind_Solid, M}, {72, 72, kKind_Loose, M}, {81, 81, kKind_Dark, M},
    {110, 110, kKind_Solid, M}, {133, 136, kKind_Solid, M}, {152, 153, kKind_Solid, M}, {157, 157, kKind_Solid, M},
    {48, 48, kKind_FadesUp, M}, {117, 117, kKind_FadesUp, M}, {144, 144, kKind_FadesUp, M},
    {12, 12, kKind_FadesDown, M}, {103, 103, kKind_FadesDown, M}, {158, 158, kKind_FadesDown, M},
    {8, 8, kKind_Faint, M}, {33, 33, kKind_Faint, M}, {73, 73, kKind_Faint, M}, {111, 111, kKind_Faint, M},
    {132, 132, kKind_Faint, M}, {139, 139, kKind_Faint, M}, {118, 118, kKind_FaintRow, M},
};

/* 2: the left edge. SOME and MANY are two real units. */
static const Line_t LeftEdge[] = {
    {8, 8, kKind_Solid, F}, {10, 10, kKind_Solid, F | S}, {12, 12, kKind_Solid, F | S},
    {2, 8, kKind_Solid, S},
    {1, 2, kKind_Solid, M}, {4, 18, kKind_Solid, M}, {21, 21, kKind_Solid, M},
};

/* 3: both edges. MANY is a real unit, whose right side still works a little. */
static const Line_t BothEdges[] = {
    {2, 2, kKind_Solid, F}, {12, 12, kKind_Solid, F}, {148, 148, kKind_Solid, F}, {155, 155, kKind_Solid, F},
    {3, 7, kKind_Solid, S}, {12, 12, kKind_Solid, S}, {147, 148, kKind_Solid, S}, {151, 155, kKind_Solid, S},
    {1, 7, kKind_Solid, M}, {11, 11, kKind_Weak, M}, {12, 13, kKind_Solid, M},
    {142, 148, kKind_Weak, M}, {149, 149, kKind_Faint, M}, {150, 157, kKind_Weak, M}, {158, 158, kKind_Faint, M}, {159, 159, kKind_Weak, M},
};

/* 5: rows as well. The two rows near the bottom are on a real unit. */
static const Line_t RowsToo[] = {
    {21, 21, kKind_Solid, FSM}, {139, 139, kKind_Row, FSM},
    {16, 16, kKind_Solid, SM}, {18, 18, kKind_Solid, SM}, {142, 142, kKind_Row, SM}, {23, 23, kKind_Row, SM}, {118, 118, kKind_Solid, SM},
    {1, 2, kKind_Solid, M}, {5, 9, kKind_Solid, M}, {57, 57, kKind_Solid, M}, {87, 87, kKind_Solid, M}, {154, 154, kKind_Solid, M},
    {22, 22, kKind_Row, M}, {61, 61, kKind_Row, M}, {97, 97, kKind_FaintRow, M}, {137, 137, kKind_Row, M},
};

/* 4: all over the screen. MANY is a real unit before its repair, column for column
 * ('.' dead); SOME and FEW are the same unit partly repaired. */
static const char AllOver[] =
    "#.2#...#22..#.1..###.2.##.22######21#######..22###2#..##.#########12.#.######22."
    "#.####12#.#.22##.#.##..212..##2#.1.#.#2##...22.21.....#.....22.....1..#.2.2.#.#.";

static void FillColumn(uint8_t Cells[16], Kind_t Kind)
{
    for (unsigned Band = 0; Band < kDeadLines_Bands; Band++)
    {
        unsigned Level = kDeadCell_Solid;
        if (Kind == kKind_FadesUp || Kind == kKind_LooseUp) Level = Band >= 6 ? 8 : Band + 2;
        else if (Kind == kKind_FadesDown) Level = Band <= 2 ? 8 : 10 - Band;
        else if (Kind == kKind_Faint) Level = 4;
        else if (Kind == kKind_Weak) Level = 6;
        else if (Kind == kKind_Loose) Level = kDeadCell_Loose;
        else if (Kind == kKind_Dark) Level = kDeadCell_Dark;
        if (Kind == kKind_LooseUp && Level == kDeadCell_Solid) Level = kDeadCell_Loose;
        Cells[Band] = (uint8_t)Level;
    }
}

void DeadLines_BuildColumn(unsigned Pattern, unsigned Amount, unsigned X, uint8_t Cells[16])
{
    static const struct { const Line_t *pLines; unsigned Count; } Lists[kNumDeadLinePatterns] = {
        {Mixed, sizeof(Mixed) / sizeof(Mixed[0])},
        {LeftEdge, sizeof(LeftEdge) / sizeof(LeftEdge[0])},
        {BothEdges, sizeof(BothEdges) / sizeof(BothEdges[0])},
        {0, 0},
        {RowsToo, sizeof(RowsToo) / sizeof(RowsToo[0])},
    };
    memset(Cells, kDeadCell_None, 16);
    if (Pattern >= kNumDeadLinePatterns || Amount >= kNumDeadLineAmounts || X >= kDeadLines_Columns) return;
    if (Lists[Pattern].pLines == 0)
    {
        /* '1' from FEW on, '2' from SOME on, '.' in MANY only */
        const char C = AllOver[X];
        if (C != '#' && (C == '.' ? 2u : (unsigned)(C - '1')) <= Amount) FillColumn(Cells, kKind_Solid);
        return;
    }
    for (unsigned i = 0; i < Lists[Pattern].Count; i++)
    {
        const Line_t *pLine = &Lists[Pattern].pLines[i];
        if (!(pLine->Amounts >> Amount & 1) || X < pLine->First || X > pLine->Last) continue;
        if (pLine->Kind == kKind_Row || pLine->Kind == kKind_FaintRow)
            Cells[kDeadLines_RowCell] = pLine->Kind == kKind_Row ? kDeadCell_Solid : 4;
        else FillColumn(Cells, (Kind_t)pLine->Kind);
    }
}
