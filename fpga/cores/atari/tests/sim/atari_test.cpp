// Atari core simulation: boot a game through the real emu_system_top, dump
// panel frames, then save a state through the MCU command path (31 blocks),
// play on, load it back, and check the replay shows the same frames.
// usage: atari_test GAME OUTDIR [frames]   (absolute paths)
// env: ATARI_SYS 1 (7800) / 2 (5200; default from the extension: .a52 is
//      5200, else 7800), ATARI_TYPE (info byte 9: 7800 header flag,
//      5200 cartridge type; default by size), ATARI_FLAGS (byte 13),
//      ATARI_CART (7800 cart type word), ATARI_MAPPER, ATARI_BIOS (5200 BIOS file),
//      ATARI_K (frames compared after save/load), ATARI_KEYS (buttons held
//      while playing on), ATARI_WAIT (extra PSRAM latency, xclk),
//      ATARI_PLAY (frames with ATARI_PLAYKEYS pressed after boot, before the run)
#include "Vatari_sim_top.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <string>
#include <vector>

static Vatari_sim_top *t;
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
static int dump_every = 0;
static void wait_frames(int n) {
    int target = frame_no + n;
    uint64_t limit = cycle + (uint64_t)n * 3000000ull;
    while (frame_no < target && cycle < limit) {
        int before = frame_no;
        step();
        if (dump_every && frame_no != before && frame_no % dump_every == 0) {
            char nm[32]; snprintf(nm, sizeof nm, "f%04d.ppm", frame_no); dump(nm);
        }
    }
}
static uint64_t frame_hash() {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) { h ^= img[y][x]; h *= 1099511628211ull; }
    return h;
}
static const int BLOCKS = 31;
static std::vector<uint8_t> save_state_blocks() {
    std::vector<uint8_t> st(BLOCKS * 1024);
    if (getenv("ATARI_MENU")) {   // as the Chromatic: the menu pauses the game first
        t->quiesce = 1;
        uint64_t lim = cycle + 4000000;
        while (!t->quiesced && cycle < lim) step();
        printf("menu: %s after %llu cycles\n", t->quiesced ? "quiesced" : "NOT quiesced", (unsigned long long)(cycle - lim + 4000000));
        for (int i = 0; i < 200000; i++) step();   // the user reads the menu
    }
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
    setvbuf(stdout, NULL, _IONBF, 0);
    dump_every = getenv("ATARI_DUMP_EVERY") ? atoi(getenv("ATARI_DUMP_EVERY")) : 0;
    Verilated::commandArgs(argc, argv);
    t = new Vatari_sim_top;
    outdir = argv[2];
    int frames = argc > 3 ? atoi(argv[3]) : 12;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("file"); return 2; }
    std::vector<uint8_t> file; int c; while ((c = fgetc(f)) != EOF) file.push_back(c); fclose(f);
    std::string name = argv[1];
    auto ends = [&](const char *e) { size_t l = strlen(e); return name.size() > l && !strcasecmp(name.c_str() + name.size() - l, e); };
    int sys = getenv("ATARI_SYS") ? atoi(getenv("ATARI_SYS")) : ends(".a52") ? 2 : 1;
    int core_sys = sys;
    t->xreset = 1; t->reset_n = 0; t->keys = 0; t->quiesce = 0;
    t->extra_wait = getenv("ATARI_WAIT") ? atoi(getenv("ATARI_WAIT")) : 0;
    run(64);
    const uint32_t base = 0x020000;
    uint8_t info[16] = {'A', 'T', 'R', '1'};
    uint32_t n = file.size();
    for (int i = 0; i < 4; i++) info[4 + i] = n >> (8 * i);
    info[8] = sys;
    int type;
    if (sys == 1) type = n > 128 && !memcmp(file.data() + 1, "ATARI7800", 9) ? 1 : 0;
    else type = n == 0x10000 ? 0x47 : n == 0x20000 ? 0x48 : n == 0x40000 ? 0x49 : n == 0x80000 ? 0x4A :
                n == 40960 ? 0x07 : n == 0x8000 ? 0x04 : n == 0x4000 ? 0x10 : n == 0x2000 ? 0x13 : 0x14;
    info[9] = getenv("ATARI_TYPE") ? strtol(getenv("ATARI_TYPE"), 0, 0) : type;
    int cart = sys == 1 && (info[9] & 1) ? (file[53] << 8 | file[54]) : 0;
    if (getenv("ATARI_CART")) cart = strtol(getenv("ATARI_CART"), 0, 0);
    info[10] = cart; info[11] = cart >> 8;
    info[12] = getenv("ATARI_MAPPER") ? strtol(getenv("ATARI_MAPPER"), 0, 0) : sys == 1 && (info[9] & 1) && n > 64 ? file[64] : 0;
    info[13] = getenv("ATARI_FLAGS") ? strtol(getenv("ATARI_FLAGS"), 0, 0) : sys == 2 && file[0] == 0x2f ? 1 : 0;
    printf("info: system %d type %02x cart %04x mapper %d flags %02x size %u\n", sys, info[9], cart, info[12], info[13], n);
    for (int i = 0; i < 16; i++) psram_write(base + i, info[i]);
    if (sys == 2) {
        const char *bp = getenv("ATARI_BIOS");
        FILE *bf = fopen(bp ? bp : "../../vendor/Atari800_MiSTer/altirra/altirraos-5200.rom", "rb");
        if (!bf) { perror("bios"); return 2; }
        for (int i = 0; i < 2048; i++) { int v = fgetc(bf); psram_write(base + 0x800 + i, v < 0 ? 0xff : v); }
        fclose(bf);
    }
    for (uint32_t i = 0; i < n; i++) psram_write(base + 0x1000 + i, file[i]);
    t->xreset = 0; run(64); t->reset_n = 1;

    uint64_t boot_limit = 60000000;
    while (frame_no < 2 && cycle < boot_limit) {
        step();
        if (cycle % 10000000 == 0) printf("  boot: %llu cycles, %d panel frames, status %x init %d\n", (unsigned long long)cycle, frame_no, t->state_status, t->initialized);
    }
    if (frame_no < 2) { printf("FAIL no frames after %llu cycles (status=%x init=%d)\n", (unsigned long long)cycle, t->state_status, t->initialized); return 1; }
    wait_frames(frames);
    dump("frame_run.ppm");
    if (getenv("ATARI_PLAY")) {
        int total = atoi(getenv("ATARI_PLAY"));
        int k = getenv("ATARI_PLAYKEYS") ? strtol(getenv("ATARI_PLAYKEYS"), 0, 0) : 0x40;
        for (int i = 0; i < total; i++) {
            t->keys = (getenv("ATARI_PLAYONCE") ? i : i % 60) < 10 ? k : 0;   // ATARI_PLAYONCE: press once
            if (const char *s = getenv("ATARI_SCRIPT")) {   // "FROM:KEYS,FROM:KEYS,..." (play frames), last match wins
                t->keys = 0;
                for (const char *p = s; *p; ) {
                    char *e; long from = strtol(p, &e, 0); if (*e != ':') break;
                    long keys = strtol(e + 1, &e, 0);
                    if (i >= from) t->keys = keys;
                    p = *e == ',' ? e + 1 : e;
                }
            }
            wait_frames(1);
            if (i % 30 == 29) { char nm[32]; snprintf(nm, sizeof nm, "play%04d.ppm", i + 1); dump(nm); }
        }
        t->keys = 0;
        if (getenv("ATARI_NOSTATE")) { t->final(); return 0; }
    }
    double xclk_hz = 67108864.0;
    printf("system %d, %d panel frames\n", sys, frame_no);
    for (size_t i = frame_starts.size() > 4 ? frame_starts.size() - 4 : 1; i < frame_starts.size(); i++)
        printf("panel frame %zu: %.3f ms (%.2f Hz)\n", i, (frame_starts[i] - frame_starts[i - 1]) / xclk_hz * 1000,
               xclk_hz / (frame_starts[i] - frame_starts[i - 1]));
    printf("repeat_pixels=%d of %d, audio_changes=%ld\n", repeat_pixels, frame_pixels, audio_changes);

    // ---- save, play on, load, replay
    int K = getenv("ATARI_K") ? atoi(getenv("ATARI_K")) : 30;
    std::vector<uint8_t> st = save_state_blocks();
    { std::string sp = outdir + "/state.bin"; FILE *sf = fopen(sp.c_str(), "wb"); fwrite(st.data(), 1, st.size(), sf); fclose(sf); }
    unsigned words = st[6] | st[7] << 8;
    printf("state header %.4s system %d version %d, %u words\n", (const char *)st.data(), st[4], st[5], words);
    if (memcmp(st.data(), "ASS1", 4) || st[4] != core_sys) { printf("FAIL state header\n"); return 1; }
    t->release_t = !t->release_t;
    t->quiesce = 0;   // (ATARI_MENU) the menu closes
    if (!wait_status(2, 0, 1000000)) { printf("FAIL release\n"); return 1; }
    std::vector<uint64_t> a, b;
    bool post = getenv("ATARI_POSTDUMP") != NULL;   // pictures every 10 frames after the save
    for (int i = 0; i < K; i++) { wait_frames(1); a.push_back(frame_hash()); if (i == K - 1) dump("after_save.ppm");
        if (post && i % 10 == 9) { char nm[32]; snprintf(nm, sizeof nm, "as%03d.ppm", i + 1); dump(nm); } }
    // play on with buttons held: the game should diverge
    t->keys = getenv("ATARI_KEYS") ? strtol(getenv("ATARI_KEYS"), 0, 0) : 0x30;
    for (int i = 0; i < K; i++) { wait_frames(1);
        if (post && i % 10 == 9) { char nm[32]; snprintf(nm, sizeof nm, "pk%03d.ppm", i + 1); dump(nm); } }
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
