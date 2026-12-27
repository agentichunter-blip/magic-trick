// Mini core simulation: boot a game through the real emu_system_top, dump
// panel frames, then save a state through the MCU command path (17 blocks),
// play on, load it back, and check the replay shows the same frames.
// usage: mini_test GAME OUTDIR [frames]   (absolute paths)
// env: MINI_SYS 1 (2600) / 4 (Arduboy, a flash binary) / 3 (CHIP-8, default
//      from the file extension: .a26, .bin, else CHIP-8), MINI_FLAGS (info byte 9), MINI_IPF, MINI_QUIRKS, MINI_K
//      (frames compared after save/load), MINI_KEYS (buttons held while playing on)
#include "Vmini_sim_top.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static Vmini_sim_top *t;
static uint64_t cycle = 0;
static int frame_no = 0, row = -1, col = 0;
static uint16_t img[144][160];
static std::vector<uint64_t> frame_starts;
static int repeat_pixels = 0, frame_pixels = 0;
static std::string outdir;
static int last_mode = 0;
static long audio_changes = 0; static int last_left = 0;

static void dump(const char *name) {
    std::string p = outdir + "/" + name;
    FILE *f = fopen(p.c_str(), "wb");
    fprintf(f, "P6 160 144 255\n");
    for (int y = 0; y < 144; y++)
        for (int x = 0; x < 160; x++) {
            uint16_t c = img[y][x];
            unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
            fputc(r * 255 / 31, f); fputc(g * 255 / 31, f); fputc(b * 255 / 31, f);
        }
    fclose(f);
}

static void step() {
    t->xclk = 1;
    if ((cycle & 3) == 0) t->hclk = 1;
    t->eval();
    if ((cycle & 3) == 0) {
        if (t->lcd_vsync && t->lcd_mode == 3 && last_mode != 3) {
            if (row >= 0) frame_no++;
            frame_starts.push_back(cycle);
            row = 0; col = 0;
        } else if (t->lcd_mode == 3 && last_mode != 3 && row >= 0) { row++; col = 0; }
        last_mode = t->lcd_mode;
        if (t->lcd_pixel && row >= 0 && row < 144 && col < 160) {
            frame_pixels++;
            if (t->lcd_repeat) repeat_pixels++;
            else img[row][col] = t->lcd_data;
            col++;
        }
        if ((int)(int16_t)t->left != last_left) { audio_changes++; last_left = (int16_t)t->left; }
    }
    t->xclk = 0;
    if ((cycle & 3) == 2) t->hclk = 0;
    t->eval();
    cycle++;
}
static void run(uint64_t n) { for (uint64_t i = 0; i < n; i++) step(); }
static void psram_write(uint32_t a, uint8_t v) { t->host_we = 1; t->host_addr = a; t->host_data = v; step(); t->host_we = 0; }
static bool wait_status(unsigned mask, unsigned want, uint64_t limit) {
    for (uint64_t i = 0; i < limit; i++) { if ((t->state_status & mask) == want) return true; step(); }
    return false;
}
static void wait_frames(int n) {
    int target = frame_no + n;
    uint64_t limit = cycle + (uint64_t)n * 3000000ull;
    while (frame_no < target && cycle < limit) step();
}
static uint64_t frame_hash() {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) { h ^= img[y][x]; h *= 1099511628211ull; }
    return h;
}
static const int BLOCKS = 17;
static std::vector<uint8_t> save_state_blocks() {
    std::vector<uint8_t> st(BLOCKS * 1024);
    t->freeze_t = !t->freeze_t;
    if (!wait_status(2, 2, 20000000)) { printf("FAIL freeze status=%x\n", t->state_status); exit(1); }
    static int seq = 100;
    for (int b = 0; b < BLOCKS; b++) {
        seq++; t->block_n = b; t->block_seq = seq; t->block_t = !t->block_t;
        uint64_t lim = cycle + 2000000;
        while (!(t->block_ready && t->block_ready_seq == seq) && cycle < lim) step();
        if (cycle >= lim) { printf("FAIL block %d\n", b); exit(1); }
        for (int i = 0; i < 1024; i++) { t->qaddress = i; step(); step(); st[b * 1024 + i] = t->qdata; }
    }
    return st;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage\n"); return 2; }
    Verilated::commandArgs(argc, argv);
    t = new Vmini_sim_top;
    outdir = argv[2];
    int frames = argc > 3 ? atoi(argv[3]) : 12;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("file"); return 2; }
    std::vector<uint8_t> file; int c; while ((c = fgetc(f)) != EOF) file.push_back(c); fclose(f);
    std::string name = argv[1];
    int sys = getenv("MINI_SYS") ? atoi(getenv("MINI_SYS")) :
              name.size() > 4 && name.substr(name.size() - 4) == ".a26" ? 1 : name.size() > 4 && name.substr(name.size() - 4) == ".bin" ? 4 : 3;
    int core_sys = sys == 4 ? 2 : sys;   // the board's own number (the state header's)

    t->xreset = 1; t->reset_n = 0; t->keys = 0; t->quiesce = 0;
    run(64);
    const uint32_t base = 0x020000;
    uint8_t info[32] = {'M', 'N', 'C', '1'};
    uint32_t n = file.size();
    for (int i = 0; i < 4; i++) info[4 + i] = n >> (8 * i);
    info[8] = sys;
    info[9] = getenv("MINI_FLAGS") ? strtol(getenv("MINI_FLAGS"), 0, 0) : 0;
    int ipf = getenv("MINI_IPF") ? atoi(getenv("MINI_IPF")) : 15;
    info[11] = ipf & 255; info[12] = ipf >> 8;
    info[13] = getenv("MINI_QUIRKS") ? strtol(getenv("MINI_QUIRKS"), 0, 0) : 0;
    const uint8_t keymap[8] = {5, 8, 7, 9, 6, 4, 0x80, 0x80};   // up down left right A B select start
    memcpy(info + 14, keymap, 8);
    const uint16_t colors[4] = {0x0000, 0x7fff, 0x2108, 0x5294};  // CHIP-8 and Arduboy: black, white
    for (int i = 0; i < 4; i++) { uint16_t v = colors[i]; info[22 + 2 * i] = v; info[23 + 2 * i] = v >> 8; }
    for (int i = 0; i < 32; i++) psram_write(base + i, info[i]);
    for (uint32_t i = 0; i < n; i++) psram_write(base + 0x1000 + i, file[i]);
    t->xreset = 0; run(64); t->reset_n = 1;

    uint64_t boot_limit = 60000000;
    while (frame_no < 2 && cycle < boot_limit) step();
    if (frame_no < 2) { printf("FAIL no frames after %llu cycles (status=%x init=%d)\n", (unsigned long long)cycle, t->state_status, t->initialized); return 1; }
    wait_frames(frames);
    dump("frame_run.ppm");
    if (getenv("MINI_EEP_PLAY")) {
        // EEPROM test: press A and B now and then (start a round, play, die),
        // dumping a picture every 60 frames, then run final blocks (+eepout).
        int total = atoi(getenv("MINI_EEP_PLAY"));
        for (int i = 0; i < total; i++) {
            t->keys = (i % 90) < 6 ? 0x10 : (i % 90) >= 45 && (i % 90) < 51 ? 0x20 : 0;
            wait_frames(1);
            if (i % 60 == 59) { char nm[32]; snprintf(nm, sizeof nm, "play%04d.ppm", i + 1); dump(nm); }
        }
        t->final();
        return 0;
    }
    double xclk_hz = 67108864.0;
    printf("system %d, %d panel frames\n", sys, frame_no);
    for (size_t i = frame_starts.size() > 4 ? frame_starts.size() - 4 : 1; i < frame_starts.size(); i++)
        printf("panel frame %zu: %.3f ms (%.2f Hz)\n", i, (frame_starts[i] - frame_starts[i - 1]) / xclk_hz * 1000,
               xclk_hz / (frame_starts[i] - frame_starts[i - 1]));
    printf("repeat_pixels=%d of %d, audio_changes=%ld\n", repeat_pixels, frame_pixels, audio_changes);

    // ---- save, play on, load, replay
    int K = getenv("MINI_K") ? atoi(getenv("MINI_K")) : 30;
    std::vector<uint8_t> st = save_state_blocks();
    { std::string sp = outdir + "/state.bin"; FILE *sf = fopen(sp.c_str(), "wb"); fwrite(st.data(), 1, st.size(), sf); fclose(sf); }
    unsigned words = st[6] | st[7] << 8;
    printf("state header %.4s system %d version %d, %u words\n", (const char *)st.data(), st[4], st[5], words);
    if (memcmp(st.data(), "MSS1", 4) || st[4] != core_sys) { printf("FAIL state header\n"); return 1; }
    t->release_t = !t->release_t;
    if (!wait_status(2, 0, 1000000)) { printf("FAIL release\n"); return 1; }
    std::vector<uint64_t> a, b;
    for (int i = 0; i < K; i++) { wait_frames(1); a.push_back(frame_hash()); if (i == K - 1) dump("after_save.ppm"); }
    // play on with buttons held: the game should diverge
    t->keys = getenv("MINI_KEYS") ? strtol(getenv("MINI_KEYS"), 0, 0) : 0x30;
    wait_frames(K);
    t->keys = 0;
    dump("diverged.ppm");
    uint64_t diverged = frame_hash();
    t->freeze_t = !t->freeze_t;
    if (!wait_status(2, 2, 20000000)) { printf("FAIL freeze2\n"); return 1; }
    for (int i = 0; i < BLOCKS * 1024; i++) psram_write(0x220000 + i, st[i]);
    t->load_t = !t->load_t;
    if (!wait_status(0x0c, 0x08, 30000000)) { printf("FAIL load status=%x\n", t->state_status); return 1; }
    t->release_t = !t->release_t;
    if (!wait_status(2, 0, 1000000)) { printf("FAIL release2\n"); return 1; }
    for (int i = 0; i < K; i++) { wait_frames(1); b.push_back(frame_hash()); if (i == K - 1) dump("after_load.ppm"); }
    int distinct_a = 0, common = 0, same_pos = 0;
    for (int i = 1; i < K; i++) distinct_a += a[i] != a[i - 1];
    for (int i = 0; i < K; i++) { same_pos += a[i] == b[i]; for (auto y : a) if (b[i] == y) { common++; break; } }
    printf("after save %d picture changes; after load %d/%d frames match a frame after save (%d at the same position); diverged frame %s\n",
           distinct_a, common, K, same_pos, diverged == a[K - 1] ? "same as before (no divergence)" : "different");
    // a damaged image must be refused (fault), the game left as it is
    t->freeze_t = !t->freeze_t;
    if (!wait_status(2, 2, 20000000)) { printf("FAIL freeze3\n"); return 1; }
    psram_write(0x220000 + 4, core_sys == 1 ? 2 : 1);
    t->load_t = !t->load_t;
    bool refused = wait_status(0x05, 0x04, 30000000);
    printf("%s wrong-system image refused (status %x)\n", refused ? "PASS" : "FAIL", t->state_status);
    bool ok = common >= K - 2 && refused;
    printf("%s\n", ok ? "PASS" : "FAIL state round trip");
    return ok ? 0 : 1;
}
