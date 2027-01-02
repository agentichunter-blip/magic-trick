#include "Vscreen_dut.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

enum { kWidth = 160, kHeight = 144 };
static int Picture[kHeight][kWidth][3], Kept[kHeight][kWidth][3];

extern "C" {
#include "dead_line_patterns.h"
}

static unsigned char Cells[kDeadLines_Columns][16];

static void BuildPattern(int Pattern, int Amount)
{
    for (int X = 0; X < kDeadLines_Columns; X++) DeadLines_BuildColumn(Pattern, Amount, X, Cells[X]);
}

/* Quarters of the dead line shown at a place, and whether it is a dark one. */
static int Mix(int X, int Y, int Frame, bool *pDark)
{
    int Cell = Cells[X][(Y + 1) / 16];
    if (Cell == 0) Cell = Cells[Y][15];
    *pDark = Cell >= 12;
    int Eighths = Cell >= 12 ? (Cell - 11) * 2 : Cell;
    if (Cell >= 9 && Cell <= 11) Eighths = (Frame & 255) / 32 == (Cell == 9 ? 0 : 2) ? 2 : 8;
    return (Eighths + ((Y + 1) & 1)) / 2;
}

/* Paper grain: -1 darker, 1 lighter. The dots come from a 23-bit shift register, nine new bits
 * per dot; the patches are levels 0-3, 4 dots apart. */
static const char *const Paper[8] = {
    "2221001000011323",
    "3221100001132233",
    "3121110012222333",
    "1333122002112223",
    "3211121232221112",
    "3200121233121021",
    "3321011123220010",
    "3211112333322100"};
static int Grain[kHeight][kWidth];
static void BuildGrain()
{
    unsigned S = 0x2A5F31;
    int Lighter = 0, Darker = 0;
    for (int Y = 0; Y < kHeight; Y++) for (int X = 0; X < kWidth; X++)
    {
        const int Level = Paper[(Y + 1 + (S >> 2 & 3)) / 4 % 8][(X + (S & 3)) / 4 % 16] - '0', Random = S >> 4 & 31;
        static const int Chance[4] = {0, 1, 4, 12};
        Grain[Y][X] = Random < Chance[3 - Level] ? -1 : Random >= 32 - Chance[Level] ? 1 : 0;
        Lighter += Grain[Y][X] > 0; Darker += Grain[Y][X] < 0;
        for (int i = 0; i < 9; i++) S = (S << 1 | ((S >> 22 ^ S >> 17) & 1)) & 0x7FFFFF;
    }
    printf("grain: %.1f%% of the dots lighter, %.1f%% darker\n", Lighter / 230.4, Darker / 230.4);
}

/* COLOR TEMP on one color: all three channels bright get the whole level, two get half. */
static void Warm(int *pColor, int Level)
{
    const int Bright = (pColor[0] > 15) + (pColor[1] > 15) + (pColor[2] > 15);
    if (Level > 5) Level = 5;
    const int Step = Bright == 3 ? Level : Bright == 2 ? Level / 2 : 0;
    pColor[0] = std::min(31, pColor[0] + Step);
    pColor[1] = std::min(31, pColor[1] + Step / 2);
    pColor[2] = std::max(0, pColor[2] - Step);
}

/* PPM of one frame of a plain or checkered picture with a pattern, straight from the circuit. */
static void Save(const char *pName, const unsigned char *pShown)
{
    FILE *f = fopen(pName, "wb");
    if (f == nullptr) return;
    fprintf(f, "P6 %d %d 255\n", kWidth, kHeight);
    fwrite(pShown, 3, kWidth * kHeight, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    Vscreen_dut D;
    const auto Clock = [&](int N) { while (N--) { D.hClk = 1; D.eval(); D.hClk = 0; D.eval(); } };
    BuildGrain();
    long Checked = 0, Grained = 0, Pulled = 0, OnLines = 0, Wrong = 0;
    srand(7);
    D.hVsync = D.hHsync = D.gb_lcd_clkena = 0;
    Clock(9);
    /* As the firmware sends a pattern: eight cells in every word. */
    const auto Slow = [&](int N) { while (N--) { D.gClk = 1; D.eval(); D.gClk = 0; D.eval(); } };
    Slow(3);
    const auto Send = [&] {
        for (int W = 0; W < 2 * kDeadLines_Columns; W++)
        {
            unsigned Word = 0;
            for (int i = 0; i < 8; i++) Word |= (unsigned)Cells[W / 2][W % 2 * 8 + i] << 4 * i;
            unsigned char Message[10] = {0x8F, 0x13, 6, (unsigned char)(W >> 8), (unsigned char)W, (unsigned char)(Word >> 24), (unsigned char)(Word >> 16), (unsigned char)(Word >> 8), (unsigned char)Word};
            unsigned char Crc = 0xFF;
            for (int i = 0; i < 9; i++)
            {
                Crc ^= Message[i];
                for (int k = 0; k < 8; k++) Crc = (unsigned char)(Crc & 0x80 ? Crc << 1 ^ 0x1D : Crc << 1);
            }
            Message[9] = Crc;
            for (const unsigned char Byte : Message)
            {
                D.uart_rx_data = Byte; D.uart_rx_val = 1; Slow(1);
                D.uart_rx_val = 0; Slow(11);
            }
        }
    };
    if (argc == 3)      /* run.sh PICTURE FOLDER: draw every pattern over a 160x144 file of shades 0-3 */
    {
        static unsigned char Shades[kHeight][kWidth], Shown[kHeight][kWidth][3];
        FILE *f = fopen(argv[1], "rb");
        if (f == nullptr || fread(Shades, 1, sizeof(Shades), f) != sizeof(Shades)) return 1;
        fclose(f);
        const int Palette[4] = {0x2313, 0x226D, 0x21E9, 0x2186};
        D.crosstalkOff = D.grainOff = 1; D.deadShade = Palette[0]; D.deadInk = Palette[3]; D.dmgLook = 0; D.colorTempApply = 0; D.colorTempLevel = 0; D.frameBlendEnable = D.frameBlendStrong = 0;
        for (int P = 0; P < 5; P++) for (int A = 0; A < 4; A++)
        {
            if (A) { BuildPattern(P, A - 1); Send(); }
            D.deadLines = A;
            for (int Frame = 0; Frame < 40; Frame++)
            {
                D.hVsync = 1; Clock(3); D.hVsync = 0; Clock(2);
                for (int Y = 0; Y < kHeight; Y++)
                {
                    D.hHsync = 1; Clock(3);
                    for (int X = 0; X < kWidth; X++)
                    {
                        D.gb_lcd_data_in = Palette[Shades[Y][X] & 3]; Clock(3); D.gb_lcd_clkena = 1; D.eval();
                        for (int K = 0; K < 3; K++) { const int V = D.shown >> 6 * K & 63; Shown[Y][X][K] = V << 2 | V >> 4; }
                        Clock(1); D.gb_lcd_clkena = 0;
                    }
                    Clock(2); D.hHsync = 0; Clock(4);
                }
            }
            char Name[512]; snprintf(Name, sizeof(Name), "%s/p%d-%d.ppm", argv[2], P + 1, A); Save(Name, &Shown[0][0][0]);
        }
        return 0;
    }
    /* 2,048 frames: a loose line goes through its four seconds in every combination. */
    for (int Frame = 1; Frame <= 2048; Frame++)
    {
        const int Case = (Frame - 1) / 2, Look = Case & 1, Setting = Case >> 1 & 3, Blend = Case >> 3 & 3, Color = Case >> 5 & 1;
        const int Shade = rand() & 0x7FFF, Ink = rand() & 0x7FFF;
        /* half the frames without warmth; every level, also the two that don't exist */
        const int Level = rand() & 1 ? rand() & 7 : 0;
        for (auto &Row : Picture) for (auto &Pixel : Row) for (int &C : Pixel) C = Frame & 4 ? rand() & 31 : rand() % 4 * 10 + (rand() & 1);
        int Lines[2][3];
        for (int K = 0; K < 3; K++) { Lines[0][K] = Shade >> 5 * K & 31; Lines[1][K] = Ink >> 5 * K & 31; }
        Warm(Lines[0], Level); Warm(Lines[1], Level);
        /* the 15 patterns first, then random cells */
        if (Frame % 64 == 1)
        {
            const int N = Frame / 64;
            if (N < 15) BuildPattern(N / 3, N % 3);
            else for (auto &Column : Cells) for (auto &Cell : Column) Cell = rand() % (N & 1 ? 16 : 40) * (rand() % 3 != 0) & 31;
            for (auto &Column : Cells) for (auto &Cell : Column) if (Cell > 15) Cell = 0;
            Send();
        }
        D.dmgLook = Look; D.deadLines = Setting; D.deadShade = Shade; D.deadInk = Ink; D.colorTempApply = Color; D.colorTempLevel = Level;
        D.frameBlendEnable = Blend & 1; D.frameBlendStrong = Blend >> 1;
        const int Mode = Look && !Color ? 2 : Blend;     /* 0 off, 1 light, 2 trails, 3 strong */
        int Above[kWidth] = {};
        const bool Pull = Look && !Color && Frame / 64 % 4 != 3;    /* a quarter of the time switched off */
        D.crosstalkOff = !(Frame / 64 % 4 != 3);
        const bool Paper = Look && !Color && Frame / 64 % 8 < 5;
        D.grainOff = !(Frame / 64 % 8 < 5);
        D.hVsync = 1; Clock(3); D.hVsync = 0; Clock(2);
        for (int Y = 0; Y < kHeight; Y++)
        {
            D.hHsync = 1; Clock(3);
            for (int X = 0; X < kWidth; X++)
            {
                /* crosstalk in half steps; odd rows (counted from 1) round up */
                const int Step = Pull ? (Above[X] / 128 + ((Y + 1) & 1)) / 2 : 0;
                int *New = Picture[Y][X]; int *Old = Kept[Y][X];
                D.gb_lcd_data_in = New[0] | New[1] << 5 | New[2] << 10;
                Warm(New, Level);
                D.hWrBurstQ = Old[0] | Old[1] << 5 | Old[2] << 10;
                Clock(3); D.gb_lcd_clkena = 1; D.eval();
                bool Dark = false;
                const int Green = Mode == 2 ? (3 * New[1] + Old[1] + (New[1] > Old[1] ? 2 : 0)) / 4 : New[1];
                const int Darker = Step - (Paper && Green > 15 ? Grain[Y][X] : 0);      /* steps, -1 to 5 */
                const int Q = Color || !Setting ? 0 : Mix(X, Y, Frame, &Dark);
                for (int K = 0; K < 3; K++)
                {
                    const int A = New[K], B = Old[K];
                    const int Keep = Mode == 2 ? (3 * A + B + (A > B ? 2 : 0)) / 4 : A;
                    int Want = Mode == 0 ? 2 * A : Mode == 1 ? A + (A + B) / 2 : Mode == 2 ? Keep + B : A + B;
                    if (K == 1 && Pull)
                    {
                        const int Dark = std::max(0, std::min(24 - Keep, 12));
                        Above[X] += 4 * ((Dark * Dark * 16 + 72) / 144) - Above[X] / 16;
                    }
                    Want = (Want - (K == 2 ? Darker >> 1 : Darker)) & 63;
                    Pulled += Step != 0; Grained += Darker != Step;
                    if (Q)
                    {
                        const int S = Lines[0][K], Line = Dark ? 2 * Lines[1][K] : 2 * S + (31 - S) / 2;
                        const int Half = (Want + Line) / 2;
                        Want = Q == 4 ? Line : Q == 3 ? (Half + Line) / 2 : Q == 2 ? Half : (Half + Want) / 2;
                        OnLines++;
                    }
                    Checked++;
                    if ((int)(D.shown >> 6 * K & 63) != Want || (D.hGBData >> 5 * K & 31) != Keep)
                        if (Wrong++ < 8) printf("frame %d x %d y %d channel %d: wrong\n", Frame, X, Y, K);
                    Old[K] = Keep;
                }
                Clock(1); D.gb_lcd_clkena = 0;
            }
            Clock(2); D.hHsync = 0; Clock(4);
        }
    }
    printf("%ld color values checked, %ld of them on dead lines, %ld with crosstalk, %ld with grain, %ld wrong\n", Checked, OnLines, Pulled, Grained, Wrong);
    return Wrong != 0;
}
