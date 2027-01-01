#include "Vscreen_dut.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

enum { kWidth = 160, kHeight = 144 };
static int Picture[kHeight][kWidth][3], Kept[kHeight][kWidth][3];

/* Dead column, the DEAD LINES setting it starts at, and its kind: 0 solid, 1 fades toward the top,
 * 2 toward the bottom, 3 faint. */
static const int Lines[][3] = {
    {94,1,0}, {147,1,0}, {150,1,1}, {19,2,1}, {61,2,3}, {121,2,0}, {125,2,3}, {142,2,2}, {155,2,0},
    {3,3,0}, {4,3,0}, {5,3,0}, {8,3,3}, {12,3,2}, {33,3,3}, {47,3,0}, {48,3,1}, {72,3,0},
    {73,3,3}, {81,3,0}, {103,3,2}, {110,3,0}, {111,3,3}, {117,3,1}, {132,3,3}, {133,3,0}, {134,3,0},
    {135,3,0}, {136,3,0}, {139,3,3}, {144,3,1}, {152,3,0}, {153,3,0}, {157,3,0}, {158,3,2},
};

/* Quarters of the dead line shown at a place. */
static int Mix(int X, int Y, int Setting, int Frame)
{
    int At = 0, Kind = 0;
    for (const auto &L : Lines) if (L[0] == X) { At = L[1]; Kind = L[2]; }
    if (At == 0 && Y == 118) { At = 3; Kind = 3; }
    if (At == 0 || Setting < At) return 0;
    const int Band = (Y + 1) / 16;
    int Eighths = Kind == 0 ? 8 : Kind == 1 ? std::min(8, Band + 2) : Kind == 2 ? std::min(8, 10 - Band) : 4;
    if ((X == 150 || X == 72) && (Frame & 255) / 32 == 0) Eighths = 2;
    return (Eighths + ((Y + 1) & 1)) / 2;
}

int main()
{
    Vscreen_dut D;
    const auto Clock = [&](int N) { while (N--) { D.hClk = 1; D.eval(); D.hClk = 0; D.eval(); } };
    long Checked = 0, OnLines = 0, Wrong = 0;
    srand(7);
    D.hVsync = D.hHsync = D.gb_lcd_clkena = 0;
    Clock(9);
    /* 2,048 frames: a loose line goes through its four seconds in every combination. */
    for (int Frame = 1; Frame <= 2048; Frame++)
    {
        const int Case = (Frame - 1) / 2, Look = Case & 1, Setting = Case >> 1 & 3, Blend = Case >> 3 & 3, Color = Case >> 5 & 1;
        const int Shade = rand() & 0x7FFF, Ink = rand() & 0x7FFF;
        for (auto &Row : Picture) for (auto &Pixel : Row) for (int &C : Pixel) C = rand() % 4 * 10 + (rand() & 1);
        D.dmgLook = Look; D.deadLines = Setting; D.deadShade = Shade; D.deadInk = Ink; D.colorTempApply = Color;
        D.frameBlendEnable = Blend & 1; D.frameBlendStrong = Blend >> 1;
        const int Mode = Look && !Color ? 2 : Blend;     /* 0 off, 1 light, 2 trails, 3 strong */
        D.hVsync = 1; Clock(3); D.hVsync = 0; Clock(2);
        for (int Y = 0; Y < kHeight; Y++)
        {
            D.hHsync = 1; Clock(3);
            for (int X = 0; X < kWidth; X++)
            {
                const int *New = Picture[Y][X]; int *Old = Kept[Y][X];
                D.gb_lcd_data = New[0] | New[1] << 5 | New[2] << 10;
                D.hWrBurstQ = Old[0] | Old[1] << 5 | Old[2] << 10;
                Clock(3); D.gb_lcd_clkena = 1; D.eval();
                const int Q = Color ? 0 : Mix(X, Y, Setting, Frame);
                for (int K = 0; K < 3; K++)
                {
                    const int A = New[K], B = Old[K];
                    const int Keep = Mode == 2 ? (A + B + (A > B)) / 2 : A;
                    int Want = Mode == 0 ? 2 * A : Mode == 1 ? A + (A + B) / 2 : Mode == 2 ? Keep + B : A + B;
                    if (Q)
                    {
                        const int S = Shade >> 5 * K & 31, Line = X == 81 ? 2 * (Ink >> 5 * K & 31) : 2 * S + (31 - S) / 2;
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
    printf("%ld color values checked, %ld of them on dead lines, %ld wrong\n", Checked, OnLines, Wrong);
    return Wrong != 0;
}
