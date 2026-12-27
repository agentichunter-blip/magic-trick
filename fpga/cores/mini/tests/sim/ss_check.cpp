// Scan-chain save-state check for a scanify.py netlist (Atari 2600 by default;
// SYS_SV, SYS_C8, SYS_AB for the others).
//
// 1. Clock-enable equivalence: the system run with ss_ce on every clock and
//    with ss_ce on a random half of the clocks gives the same outputs, tick for
//    tick (so every flop and RAM really follows ss_ce).
// 2. Save is harmless: freezing, shifting the chain round and reading every
//    RAM through the state port, then releasing, changes nothing.
// 3. Load replays: after running on (the game diverges), loading the saved
//    chain and RAMs gives the same outputs as straight after the save.
//
// Usage: ss_check ROM [ticks_before_save] [ticks_after]
#if defined(SYS_SV)
#include "Vsv_sys_ss.h"
typedef Vsv_sys_ss Top;
#elif defined(SYS_C8)
#include "Vc8_sys_ss.h"
typedef Vc8_sys_ss Top;
#elif defined(SYS_AB)
#include "Vab_sys_ss.h"
typedef Vab_sys_ss Top;
#else
#include "Va26_sys_ss.h"
typedef Va26_sys_ss Top;
#endif
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include <string>
#include <random>

static Top *d;
static std::vector<uint8_t> rom(65536, 0xff);   // Arduboy: the program flash image
static size_t rom_len;
static uint64_t clocks;

#if defined(SYS_SV)
static uint8_t rom_latch = 0xff;
// ROM reads take no time here: the board stalls the system until the byte is there
static void settle() { d->eval(); if (d->rom_read) d->rom_dout = rom_latch = rom[d->addr_bus % rom_len]; else d->rom_dout = rom_latch; d->eval(); }
#elif defined(SYS_C8)
static void settle() { d->eval(); }
static uint32_t vid_counter;
#elif defined(SYS_AB)
static void settle() { d->eval(); }
#else
static void settle() { d->rom_do = rom[d->rom_a % (rom_len ? rom_len : 1)]; d->eval(); d->rom_do = rom[d->rom_a % rom_len]; d->eval(); }
#endif
static void clock1() {
    settle();
    d->clk = 1; d->eval();
    d->clk = 0; settle();
    clocks++;
}

struct Out { uint32_t rgb; uint8_t sync, aud; bool operator!=(const Out &o) const { return rgb != o.rgb || sync != o.sync || aud != o.aud; } };
static Out sample() {
    settle();
#if defined(SYS_SV)
    return Out{(uint32_t)d->pixel | (uint32_t)d->pix_ce << 2 | (uint32_t)d->audio_l << 8,
               (uint8_t)(d->vsync | d->hsync << 1 | d->hblank << 2 | d->vblank << 3), (uint8_t)(d->audio_r >> 10)};
#elif defined(SYS_C8)
    // the board's video port walks the framebuffer; compare what it reads
    return Out{(uint32_t)d->vid_data | (uint32_t)d->vid_addr << 16,
               (uint8_t)(d->hires | d->halted << 1 | d->frame_tick << 2), (uint8_t)d->beep};
#elif defined(SYS_AB)
    // a display write is one tick long: the byte, where it goes, and the display flags
    return Out{(uint32_t)d->oled_byte | (uint32_t)d->oled_x << 8 | (uint32_t)d->oled_page << 15 |
               (uint32_t)d->oled_flip_y << 18 | (uint32_t)(d->oled_we && d->oled_frame) << 19,
               (uint8_t)(d->oled_we | d->oled_on << 1 | d->oled_inv << 2 | d->oled_allon << 3),
               (uint8_t)(d->spk_a | d->spk_b << 1)};
#else
    return Out{(uint32_t)d->colu,
               (uint8_t)(d->vsync | d->hsync << 1 | d->hblank << 2 | d->vblank << 3),
               (uint8_t)(d->aud0 | d->aud1 << 4)};
#endif
}

#if defined(SYS_AB)
// AB_PGM=file: the display after the last frame start, as a 128x64 picture
static void a26_capture(const Out &o) {
    static const char *path = getenv("AB_PGM");
    static uint8_t ram[8][128];
    if (!path) return;
    if (o.sync & 1) {
        if (o.rgb >> 19 & 1) {
            FILE *f = fopen(path, "wb"); fprintf(f, "P5 128 64 255\n");
            for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) fputc(ram[y >> 3][x] >> (y & 7) & 1 ? 255 : 0, f);
            fclose(f);
        }
        ram[o.rgb >> 15 & 7][o.rgb >> 8 & 127] = o.rgb & 255;
    }
}
#elif !defined(SYS_SV) && !defined(SYS_C8)
// A26_PPM=file: every complete frame (all lines, 160 visible pixels from the end
// of HBLANK) written as a picture, for comparing with the board's capture
static void a26_capture(const Out &o) {
    static const char *path = getenv("A26_PPM");
    static uint8_t img[312][160]; static int line = -1, x = 0, lines = 0; static uint8_t prev = 0;
    static std::vector<uint16_t> pal;
    if (!path) return;
    if (pal.empty()) { FILE *f = fopen("../../board-rtl/mini_a26_colors.hex", "r"); unsigned v; while (f && fscanf(f, "%x", &v) == 1) pal.push_back(v); if (f) fclose(f); }
    bool vs = o.sync & 1, hs = o.sync & 2, hb = o.sync & 4;
    if (vs && !(prev & 1)) {
        if (lines > 100 && !pal.empty()) {
            FILE *f = fopen(path, "wb"); fprintf(f, "P6 160 %d 255\n", lines);
            for (int y = 0; y < lines; y++) for (int i = 0; i < 160; i++) {
                uint16_t c = pal[img[y][i] & 127]; fputc((c & 31) * 255 / 31, f); fputc((c >> 5 & 31) * 255 / 31, f); fputc((c >> 10 & 31) * 255 / 31, f); }
            fclose(f);
        }
        if (getenv("A26_LINES")) fprintf(stderr, "frame %d lines\n", lines);
        line = 0; lines = 0; x = 0;
    } else if (hs && !(prev & 2) && line >= 0) { line++; x = 0; if (line < 312) lines = line + 1; }
    if (!hb && line >= 0 && line < 312 && x < 160) img[line][x++] = o.rgb;
    prev = o.sync;
}
#else
static void a26_capture(const Out &) {}
#endif
#if defined(SYS_AB)
#define HAVE_CEF 1
#endif
static std::mt19937 rng(1);
// one system tick; with gaps, a random number of idle clocks first
static Out tick(bool gaps) {
    if (gaps) while (rng() & 1) { d->ss_ce = 0; clock1(); }
#if defined(SYS_C8)
    d->vid_addr = vid_counter++ & 511;
#endif
    d->ss_ce = 1; clock1(); d->ss_ce = 0;
#if defined(HAVE_CEF)
    // falling-edge RAMs: their own enable between this tick and the next
    if (gaps) while (rng() & 1) clock1();
    d->ss_cef = 1; clock1(); d->ss_cef = 0;
#endif
    Out o = sample(); a26_capture(o); return o;
}

static void reset_system() {
    d->reset = 1;
    for (int i = 0; i < 64; i++) tick(false);
#if defined(SYS_C8)
    // fonts, program at 0x200, registers cleared: the board's loader does the same
    static std::vector<uint8_t> font;
    if (font.empty()) { FILE *f = fopen(getenv("C8_FONT"), "r"); unsigned v; while (fscanf(f, "%x", &v) == 1) font.push_back(v); fclose(f); }
    for (int a = 0; a < 0x1040; a++) {
        d->load_we = 1; d->load_addr = a;
        d->load_data = a < 0x200 ? font[a] : (a < 0x1000 && a - 0x200 < (int)rom_len ? rom[a - 0x200] : 0);
        tick(false);
    }
    d->load_we = 0; tick(false);
#elif defined(SYS_AB)
    // the program flash, as the board's loader writes it; then the data RAM clears
    for (int a = 0; a < 32768; a++) {
        d->load_we = 1; d->load_addr = a; d->load_data = a < (int)rom_len ? rom[a] : 0xff;
        tick(false);
    }
    d->load_we = 0;
    for (int i = 0; i < 4200; i++) tick(false);
#endif
    d->reset = 0;
}

static void init() {
    d = new Top;
    d->clk = 0; d->ss_ce = 0; d->ss_run = 1; d->ss_scan = 0; d->ss_in = 0; d->ss_hold_set = 0;
    d->ss_ram_own = 0; d->ss_ram_idx = 0; d->ss_ram_ad = 0; d->ss_ram_di = 0; d->ss_ram_we = 0; d->ss_ram_ce = 0;
#if defined(SYS_SV)
    d->joystick = 0; d->large_rom = 0; d->compat60 = 1;
#elif defined(SYS_C8)
    vid_counter = 0;
    d->keys = 0; d->ipf = atoi(getenv("C8_IPF") ? getenv("C8_IPF") : "20"); d->q_shift = 0; d->q_loadstore = 0; d->q_jump = 0;
    d->q_logic = 0; d->q_clip = 0; d->q_vblank = 0; d->load_we = 0; d->load_addr = 0; d->load_data = 0; d->vid_addr = 0;
#elif defined(SYS_AB)
    d->ss_cef = 0; d->btn = 0; d->noise = 0x5a; d->load_we = 0; d->load_addr = 0; d->load_data = 0;
#else
    d->joy_n = 0x1f; d->p_start = 1; d->p_select = 1; d->p_color = 1; d->p_dif = 0; d->pal = 0; d->sc = 0;
    // A26_BS / A26_SC / A26_PAL: what the firmware sends in info byte 9 (mini_rom.h)
    d->force_bs = getenv("A26_BS") ? atoi(getenv("A26_BS")) : 0; d->rom_size = rom_len;
    if (getenv("A26_SC")) d->sc = atoi(getenv("A26_SC"));
    if (getenv("A26_PAL")) d->pal = atoi(getenv("A26_PAL"));
#endif
    reset_system();
}

#if defined(SYS_SV)
static void press(bool on) { d->joystick = on ? 0x14 : 0; }   // down + B
#elif defined(SYS_C8)
static void press(bool on) { d->keys = on ? 0x0170 : 0; }   // 4, 5, 6, 8
#elif defined(SYS_AB)
static void press(bool on) { d->btn = on ? 0x30 : 0; }   // A + B
#else
static void press(bool on) { d->joy_n = on ? 0x0f : 0x1f; }    // fire
#endif
struct State { std::vector<uint8_t> chain; std::vector<std::vector<uint32_t>> rams; uint32_t board = 0; };
static const int CHAIN = CHAIN_LENGTH;
static const int NRAM = RAM_COUNT;
static const int RAM_WORDS[] = {RAM_WORDS_LIST};

static void freeze() {          // ce already 0: let shadows take the last RAM outputs, then stop them
    clock1(); clock1();
    d->ss_run = 0; clock1();
}
static void release() {
    d->ss_hold_set = 1; clock1(); d->ss_hold_set = 0;
    d->ss_run = 1;
}
static void scan_gap() { if (getenv("SCAN_SOLID")) return; d->ss_scan = 0; for (int k = 0; k < 3; k++) clock1(); }
static State save() {
    State s;
#if defined(SYS_C8)
    s.board = vid_counter;   // the board's own read pointer (not system state)
#endif
    freeze();
    d->ss_scan = 1;
    // like the board (mini_ss_adapter): one scan clock in four, ss_scan low between,
    // so an async reset left ungated while frozen would show (SCAN_SOLID=1: every clock)
    for (int i = 0; i < CHAIN; i++) { d->ss_scan = 1; settle(); uint8_t b = d->ss_out; s.chain.push_back(b); d->ss_in = b; clock1(); scan_gap(); }
    d->ss_scan = 0;
    d->ss_ram_own = 1;
    for (int r = 0; r < NRAM; r++) {
        d->ss_ram_idx = r; std::vector<uint32_t> words;
        for (int a = 0; a < RAM_WORDS[r]; a++) {
            d->ss_ram_ad = a; d->ss_ram_ce = 1; d->ss_ram_we = 0; clock1(); d->ss_ram_ce = 0;
            settle(); words.push_back(d->ss_ram_do);
        }
        s.rams.push_back(words);
    }
    d->ss_ram_own = 0;
    release();
    return s;
}
static void load(const State &s) {
#if defined(SYS_C8)
    vid_counter = s.board;
#endif
    freeze();
    d->ss_scan = 1;
    for (int i = 0; i < CHAIN; i++) { d->ss_scan = 1; d->ss_in = s.chain[i]; clock1(); scan_gap(); }
    d->ss_scan = 0;
    d->ss_ram_own = 1;
    for (int r = 0; r < NRAM; r++) {
        d->ss_ram_idx = r;
        for (int a = 0; a < RAM_WORDS[r]; a++) {
            d->ss_ram_ad = a; d->ss_ram_di = s.rams[r][a]; d->ss_ram_ce = 1; d->ss_ram_we = 1; clock1();
        }
        d->ss_ram_ce = 0; d->ss_ram_we = 0;
    }
    d->ss_ram_own = 0;
    release();
}

static int compare(const char *what, const std::vector<Out> &a, const std::vector<Out> &b) {
    size_t n = a.size() < b.size() ? a.size() : b.size(), bad = 0, first = 0;
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) { if (!bad) first = i; bad++; }
    printf("%s %s: %zu ticks, %zu mismatches", bad ? "FAIL" : "PASS", what, n, bad);
    if (bad) printf(" (first at tick %zu)", first);
    printf("\n");
    return bad ? 1 : 0;
}

#if defined(SYS_AB)
// AB_PLAY=dir: play instead of checking. argv[2] = milliseconds to run; AB_SCRIPT =
// "from_ms:to_ms:mask,..." holds buttons (mask bits: up down left right A B).
// Every frame start after AB_FROM ms is written as dir/fNNNNN.pgm, and each
// frame's start time and display-write count go to stdout.
static int play(const char *dir, long ms) {
    struct Hold { long a, b; int m; };
    std::vector<Hold> holds;
    if (const char *sc = getenv("AB_SCRIPT")) {
        long a, b; int m, n;
        while (sscanf(sc, "%ld:%ld:%i%n", &a, &b, &m, &n) == 3) { holds.push_back({a, b, m}); sc += n; if (*sc == ',') sc++; else break; }
    }
    long from = getenv("AB_FROM") ? atol(getenv("AB_FROM")) : 0;
    init();
    static uint8_t ram[8][128];
    long writes = 0, last_start = 0, last_write = 0, mid_write = 0; int frame = 0;
    for (long t = 0; t < ms * 16000; t++) {
        long now = t / 16000; int m = 0;
        for (auto &h : holds) if (now >= h.a && now < h.b) m |= h.m;
        d->btn = m;
        Out o = tick(false);
        if (o.sync & 1) {
            if (o.rgb >> 19 & 1) {
                if (now >= from) {
                    char path[512]; snprintf(path, sizeof path, "%s/f%05d.pgm", dir, frame);
                    FILE *f = fopen(path, "wb"); fprintf(f, "P5 128 64 255\n");
                    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) fputc(ram[y >> 3][x] >> (y & 7) & 1 ? 255 : 0, f);
                    fclose(f);
                    printf("frame %d at %.3f ms (+%.3f), %ld writes, write 512 at +%.3f, last at +%.3f\n", frame, t / 16000.0,
                           (t - last_start) / 16000.0, writes, (mid_write - last_start) / 16000.0, (last_write - last_start) / 16000.0);
                }
                frame++; writes = 0; last_start = t;
            }
            ram[o.rgb >> 15 & 7][o.rgb >> 8 & 127] = o.rgb & 255; writes++; last_write = t; if (writes == 512) mid_write = t;
        }
    }
    d->final();   // +eepout (gowin_prims.v, built with -DEEP_SIM)
    return 0;
}
#endif

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc < 2) { fprintf(stderr, "usage: ss_check ROM [before] [after]\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    rom_len = fread(rom.data(), 1, rom.size(), f); fclose(f);
#if defined(SYS_AB)
    if (getenv("AB_PLAY")) return play(getenv("AB_PLAY"), argc > 2 ? atol(argv[2]) : 1000);
#endif
    // RUN_ONLY=ticks: just run (for game sweeps with A26_PPM / A26_LINES / AB_PGM)
    if (const char *r = getenv("RUN_ONLY")) {
        init();
        for (long i = 0, n = atol(r); i < n; i++) tick(false);
        return 0;
    }
    long before = argc > 2 ? atol(argv[2]) : 300000, after = argc > 3 ? atol(argv[3]) : 200000;
    int fails = 0;

    // 1. reference run, ce on every clock
    init();
    std::vector<Out> ref;
    for (long i = 0; i < before + after; i++) ref.push_back(tick(false));
    delete d;
    // 1b. same with random gaps
    init();
    std::vector<Out> gapped;
    for (long i = 0; i < before + after; i++) gapped.push_back(tick(true));
    fails += compare("clock enable (random gaps)", ref, gapped);
    long changes = 0; for (size_t i = 1; i < ref.size(); i++) changes += ref[i].rgb != ref[i - 1].rgb;
    printf("     picture changes in reference: %ld\n", changes);
    delete d;

    // 2. save in the middle; the run after it must match the reference
    init();
    std::vector<Out> run;
    for (long i = 0; i < before; i++) run.push_back(tick(true));
    State s = save();
    for (long i = 0; i < after; i++) run.push_back(tick(true));
    fails += compare("save leaves the system unchanged", ref, run);
    // 3. run on, load, replay
    press(true);   // a button held: the game takes another path
    for (long i = 0; i < after; i++) tick(true);
    press(false);
    load(s);
    std::vector<Out> replay(ref.begin(), ref.begin() + before);
    for (long i = 0; i < after; i++) replay.push_back(tick(true));
    fails += compare("load replays the saved state", ref, replay);
    printf("chain %d bits, %d RAMs, %llu clocks\n", CHAIN, NRAM, (unsigned long long)clocks);
    delete d;
    return fails ? 1 : 0;
}
