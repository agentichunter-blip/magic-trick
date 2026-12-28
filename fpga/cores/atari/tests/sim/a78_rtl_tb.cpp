// RTL check of a78_sys on its own (no scan chains, no board): an ideal
// zero-latency cartridge ROM, one tick per clock. Prints per-frame pixel
// statistics and writes the last frame's colour indices (320 x lines).
// usage: a78_rtl ROM OUT.raw [frames]
#include "Va78_sys.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    Va78_sys *d = new Va78_sys;
    FILE *f = fopen(argv[1], "rb"); std::vector<uint8_t> rom; int c; while ((c = fgetc(f)) != EOF) rom.push_back(c); fclose(f);
    int hdr = rom.size() > 128 && rom[1] == 'A' && rom[2] == 'T' ? 128 : 0;
    int frames = argc > 3 ? atoi(argv[3]) : 10;
    d->pal = getenv("A78_PAL") ? 1 : 0; d->cart_flags = hdr ? (rom[53] << 8 | rom[54]) : 0; d->cart_mapper = 0; d->cart_size = rom.size() - hdr;
    d->diff_a = 0; d->up = d->down = d->left = d->right = d->b1 = d->b2 = 0; d->sw_pause = d->sw_select = d->sw_reset = 0;
    std::vector<uint8_t> img(320 * 300, 0);
    int frame = 0, line = 0, x = 0, lit = 0, pix = 0; bool hb = 1, vb = 1; long reads = 0;
    d->reset = 1;
    for (long t = 0; frame < frames; t++) {
        if (t == 2000) d->reset = 0;
        d->clk = 0; d->eval();
        uint32_t a = d->rom_a - 0; d->rom_do = a < rom.size() - hdr ? rom[hdr + a] : 0xff; d->eval();
        if (d->rom_rd) reads++;
        if (d->pix && !d->hblank && !d->vblank) { if (line < 300 && x < 320) img[line * 320 + x] = d->yc; x++; pix++; if (d->yc) lit++; }
        if (!d->hblank && hb) { line++; x = 0; }
        if (d->vblank && !vb) { printf("frame %d: lines %d pix %d lit %d rom reads %ld\n", frame, line, pix, lit, reads);
            frame++; line = -1; pix = lit = 0; reads = 0;
            FILE *o = fopen(argv[2], "wb"); fwrite(img.data(), 1, img.size(), o); fclose(o); }
        hb = d->hblank; vb = d->vblank;
        d->clk = 1; d->eval();
    }
    return 0;
}
