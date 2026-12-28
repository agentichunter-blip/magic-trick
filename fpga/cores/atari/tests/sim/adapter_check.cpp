// mini_ss_adapter.sv against a fake lynx_state_engine bus: save, run on with
// keys held (the game diverges), load, and the run after the load must match
// the run after the save. Also: a load of a damaged image is refused.
#include "Vadapter_tb.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <map>
static Vadapter_tb *d; static std::map<uint32_t, uint64_t> mem; static unsigned vid;
static int pend = -1;
static void clock1() {
    d->clk = 0; d->eval();
    // fake engine: a request is answered 5 clocks later
    if (d->ss_ena) pend = 5;
    d->ss_done = 0;
    if (pend > 0 && --pend == 0) {
        if (d->ss_rnw) d->ss_dout = mem.count(d->ss_adr) ? mem[d->ss_adr] : 0; else mem[d->ss_adr] = d->ss_din;
        d->ss_done = 1; pend = -1;
    }
    d->clk = 1; d->eval();
}
static uint32_t tick() { d->vid_addr = vid++ & 511; clock1(); d->eval(); return d->vid_data | d->beep << 16 | d->hires << 17 | (vid & 511) << 18; }
static bool op(bool load) {
    (load ? d->load_req : d->save_req) = 1; clock1();
    long n = 0; bool busy_seen = false, loaded = false;
    while (n++ < 2000000) { clock1(); if (d->state_loaded) loaded = true; if (d->state_busy) busy_seen = true; else if (busy_seen) break; }
    (load ? d->load_req : d->save_req) = 0; clock1();
    return load ? loaded : busy_seen;
}
int main(int argc, char **argv) {
    std::vector<unsigned> font; { FILE *f = fopen(argv[1], "r"); unsigned v; while (fscanf(f, "%x", &v) == 1) font.push_back(v); fclose(f); }
    std::vector<unsigned char> rom(4096); FILE *f = fopen(argv[2], "rb"); size_t len = fread(rom.data(), 1, 4096, f); fclose(f);
    long before = atol(argv[3]), after = atol(argv[4]);
    d = new Vadapter_tb; d->run_ce = 1; d->reset = 1;
    for (int a = 0; a < 0x1040; a++) { d->load_we = 1; d->load_addr = a; d->load_data = a < 0x200 ? font[a] : (a < 0x1000 && a - 0x200 < (int)len ? rom[a - 0x200] : 0); clock1(); }
    d->load_we = 0; clock1(); d->reset = 0;
    for (long i = 0; i < before; i++) tick();
    unsigned vsave = vid;
    if (!op(false)) { printf("FAIL save did not run\n"); return 1; }
    printf("saved %zu words\n", mem.size());
    std::vector<uint32_t> a, b;
    for (long i = 0; i < after; i++) a.push_back(tick());
    d->keys = 0x0170; for (long i = 0; i < after; i++) tick(); d->keys = 0;
    // damaged header: refused, nothing changes
    uint64_t h = mem[0]; mem[0] ^= 1ull << 32;
    bool refused = !op(true); mem[0] = h;
    printf("%s damaged image refused\n", refused ? "PASS" : "FAIL");
    if (!op(true)) { printf("FAIL load not reported\n"); return 1; }
    vid = vsave;
    for (long i = 0; i < after; i++) b.push_back(tick());
    long bad = 0, first = -1; for (long i = 0; i < after; i++) if (a[i] != b[i]) { if (first < 0) first = i; bad++; }
    long changes = 0; for (long i = 1; i < after; i++) changes += (a[i] & 0x3ffff) != (a[i - 1] & 0x3ffff);
    printf("%s load through the adapter replays the save: %ld ticks, %ld mismatches (first %ld), %ld changes\n",
           bad ? "FAIL" : "PASS", after, bad, first, changes);
    return bad || !refused;
}
