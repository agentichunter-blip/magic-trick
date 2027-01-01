// gg_video_bridge, Game Gear 4:3: random pictures through the real VDP raster
// (342x262, line numbers 0-218 then 469-511) against a separate model of the
// 6-to-5 row filter, in full-screen and 4:3 mode, with the mode switched at
// random moments and a save-state freeze in vertical blank.
#include "Vgg_video_bridge.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static void check(bool x, const char *s, int a = 0, int b = 0) { if (!x) { std::printf("FAIL %s (%d, %d)\n", s, a, b); std::exit(1); } }
int main() {
    Vgg_video_bridge d;
    d.xclk = d.hclk = 0; d.xreset = d.hreset = 1; d.enable = 1; d.hold = 0; d.pixel = 0; d.x = d.y = 0; d.color = 0; d.sms = 0; d.stretch = 0;
    std::vector<uint16_t> out; std::vector<bool> rep; int rows = 0, row_pixels = 0, done_rows = 0; bool in_row = false, seen = false;
    std::vector<uint16_t> frame; std::vector<bool> frame_rep; int frames = 0, xphase = 0;
    auto tick = [&] {
        d.xclk = 0; d.hclk = (xphase >> 1) & 1; d.eval(); d.xclk = 1; d.eval();
        // hclk is a quarter of xclk, as on the board (16.8 against 67.1 MHz)
        xphase++; const bool edge = (xphase & 3) == 2; d.hclk = (xphase >> 1) & 1; d.eval();
        if (!edge) return;
        check(!d.overflow, "FIFO overflow");
        const bool row = d.lcd_mode == 3;
        if (row && !in_row) {
            if (d.lcd_vsync) { if (seen) { frame = out; frame_rep = rep; done_rows = rows; frames++; } seen = true; out.clear(); rep.clear(); rows = 0; }
            row_pixels = 0; rows++;
        }
        if (d.lcd_pixel) { out.push_back(d.lcd_data); rep.push_back(d.lcd_repeat); row_pixels++; }
        if (!row && in_row) check(row_pixels == 160, "row length", row_pixels, rows);
        in_row = row;
    };
    for (int i = 0; i < 16; i++) tick();
    d.xreset = d.hreset = 0; for (int i = 0; i < 16; i++) tick();
    static uint16_t pic[2][144][160]; int cur = 0; bool mode = false, prev_mode = false; int checked[2] = {}, repeats = 0, switches = 0; bool froze_prev = false;
    std::srand(43);
    for (int f = 0; f < 60; f++) {
        for (auto &r : pic[cur]) for (auto &p : r) p = f % 7 == 1 ? 0xFFF : f % 7 == 2 ? 0 : std::rand() & 0xFFF;
        const int change = f % 3 == 0 ? std::rand() % 262 : -1;  // any line, also mid-picture
        const bool freeze = f % 10 == 9;
        bool odd = false; const bool mode_now = mode;
        for (int l = 0; l < 262; l++) {
            const int y = l < 219 ? l : l + 250;
            if (l == change) { d.stretch = !d.stretch; switches++; }
            if (l == 200) mode = d.stretch;
            for (int x = 0; x < 342; x++) {
                // color belongs to the x of the previous strobe (one-pixel delay)
                d.x = x; d.y = y; d.pixel = 1;
                const int cx = x - 1; d.color = (y >= 24 && y < 168 && cx >= 48 && cx < 208) ? pic[cur][y - 24][cx - 48] : 0xABC;
                tick(); d.pixel = 0; for (int i = 0; i < (odd ? 12 : 11); i++) tick(); odd = !odd;
            }
            if (freeze && l == 210) { // frozen for three stand-in frames
                const int start = frames; d.hold = 1;
                while (frames < start + 3) tick();
                while (!d.resume_ok) tick();
                check(done_rows == 144, "stand-in rows", done_rows);
                for (bool r : frame_rep) check(r, "stand-in pixel not a repeat"); repeats++;
                d.hold = 0;
            }
            // The picture of this frame is complete after line 180: check the live buffer.
            if (l == 185) {
                check(rows == 144 && out.size() == 144 * 160, "rows", rows, (int)out.size());
                for (int r = 0; r < 144; r++) for (int c = 0; c < 160; c++) for (int ch = 0; ch < 3; ch++) {
                    int want;
                    auto in = [&](int line) { const int v = (pic[cur][line][c] >> (4 * ch)) & 15; return v * 2 + (v >> 3); };
                    if (!mode_now) want = in(r);
                    else if (r < 12 || r >= 132) want = 0;
                    else {
                        static const int w[5] = {7, 5, 4, 3, 1}; const int o = r - 12, g = o / 5 * 6, k = o % 5;
                        want = (w[k] * in(g + k) + (8 - w[k]) * in(g + k + 1) + 4) / 8;
                    }
                    const int got = (out[r * 160 + c] >> (5 * ch)) & 31;
                    // the first 4:3 picture after a switch reuses no old sums either
                    check(got == want, "pixel", r * 1000 + c, got * 100 + want);
                }
                checked[mode_now]++;
            }
        }
    }
    check(checked[0] > 10 && checked[1] > 10 && repeats == 6, "coverage", checked[0], checked[1]);
    std::printf("PASS Game Gear 4:3: %d full-screen and %d 4:3 pictures exact, %d mode switches, %d freezes\n", checked[0], checked[1], switches, repeats);
    return 0;
}
