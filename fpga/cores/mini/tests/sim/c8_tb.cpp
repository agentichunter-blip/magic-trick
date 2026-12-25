// Runs c8-rtl/c8_sys.v (before scan insertion) and writes the same per-frame
// dump as tools/c8_ref.py, to check the machine against the reference.
// c8_tb FONT ROM KEYS FRAMES ipf,shift,loadstore,jump,logic,clip,vblank OUT
#include "Vc8_sys.h"
#include "Vc8_sys___024root.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <fstream>
#include <string>
static Vc8_sys *d;
static FILE *trace; static int cur_frame;
static void tick() {
    d->clk = 0; d->eval();
    if (trace && d->rootp->c8_sys__DOT__s == 6) {   // S_EXEC: pc already advanced
        auto *r = d->rootp; fprintf(trace, "%d %03x %04x %03x", cur_frame, (r->c8_sys__DOT__pc - 2) & 0xfff, r->c8_sys__DOT__ir, r->c8_sys__DOT__ri);
        for (int i = 0; i < 16; i++) fprintf(trace, " %02x", r->c8_sys__DOT__mem__DOT__mem[0x1000 + i]);
        fprintf(trace, "\n");
    }
    d->clk = 1; d->eval();
}
int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc < 7) { fprintf(stderr, "usage\n"); return 2; }
    std::vector<uint8_t> font, rom; std::vector<uint32_t> keys;
    { std::ifstream f(argv[1]); std::string l; while (f >> l) font.push_back(strtoul(l.c_str(), 0, 16)); }
    { FILE *f = fopen(argv[2], "rb"); int c; while ((c = fgetc(f)) != EOF) rom.push_back(c); fclose(f); }
    { std::ifstream f(argv[3]); std::string l; while (f >> l) keys.push_back(strtoul(l.c_str(), 0, 16)); }
    int frames = atoi(argv[4]); int o[7]; sscanf(argv[5], "%d,%d,%d,%d,%d,%d,%d", &o[0], &o[1], &o[2], &o[3], &o[4], &o[5], &o[6]);
    FILE *out = fopen(argv[6], "w");
    if (getenv("C8_TRACE")) trace = fopen(getenv("C8_TRACE"), "w");
    d = new Vc8_sys;
    d->ipf = o[0]; d->q_shift = o[1]; d->q_loadstore = o[2]; d->q_jump = o[3]; d->q_logic = o[4]; d->q_clip = o[5]; d->q_vblank = o[6];
    d->keys = 0; d->reset = 1; d->load_we = 0;
    tick();
    for (int a = 0; a < 0x1040; a++) {
        uint8_t v = a < 0x200 ? font[a] : (a - 0x200 < (int)rom.size() && a < 0x1000 ? rom[a - 0x200] : 0);
        d->load_we = 1; d->load_addr = a; d->load_data = v; tick();
    }
    d->load_we = 0; tick(); d->reset = 0;
    const int FT = FRAME_TICKS_TB;
    // reset sets the frame counter to 1: the first tick comes FT-1 clocks later
    long t = 1;
    for (int fr = 0; fr < frames; fr++) {
        cur_frame = fr;
        // run up to this frame's tick (counter wraps to 0), set the keys, then run the frame
        while (t % FT != 0) { tick(); t++; }
        d->keys = keys[fr % keys.size()];               // keys change just before the tick
        tick(); t++;                                   // clock with frame_cnt == 0
        while (t % FT != 0) { tick(); t++; }            // up to the next tick
        int busy = d->rootp->c8_sys__DOT__s != 0 && d->rootp->c8_sys__DOT__s != 29 && d->rootp->c8_sys__DOT__s != 30;
        int left = d->rootp->c8_sys__DOT__budget != 0 && !d->rootp->c8_sys__DOT__frame_wait && !d->rootp->c8_sys__DOT__halt
                   && d->rootp->c8_sys__DOT__s == 0;
        if (busy || left) { fprintf(stderr, "frame %d did not finish (state %d, budget %d)\n", fr, d->rootp->c8_sys__DOT__s, d->rootp->c8_sys__DOT__budget); }
        for (int a = 0; a < 512; a++) fprintf(out, "%04x ", d->rootp->c8_sys__DOT__fb__DOT__mem[a]);
        fprintf(out, "%d %d\n", (int)d->beep, (int)d->hires);
    }
    fclose(out);
    return 0;
}
