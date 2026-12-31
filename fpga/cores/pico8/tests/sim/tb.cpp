// tb BIOS CART.p8c SECONDS OUT [play=0|1] [CART2.p8c]
// The core's board module (p8_board.sv) on the board's PSRAM arbiter and controller (cycle rules of MultiPortRamCtrl.vhd and
// PSRAMController.vhd: "done" comes with the last word read, no "next" for the last word written, port 0 first) and the
// shell's frame buffer writer (vid_system_top.v, gb_burst_write.v). The memory holds what the MCU writes before a start.
// As at power-on, the controller is in reset for the first 100 clocks and drops what it is asked then; the core must
// report idle in its reset before the first start, or the MCU never gets to load a game (seen on the Chromatic, 2026-12-30).
// FIT=1: the 144x144 picture (SCREEN FIT); FIT=2: the setting changes about every 0.4 s (no border check then).
// SAV=FILE (SAV2: of the second game): the game's save. It goes into the info block before a start, and every 20 ms the "MCU" asks for the block if the core says
// that it was written, and writes the file. PAUSE=S: the shell's pause S seconds after the start (as when the game is left).
// SSAT=S, SLAT=S: save / load a state S seconds after the start (SSIN=FILE: a state from an earlier run, no save); OUT.ss is the
// state, OUT.fh each picture's time and hash (cmp.py compares what follows the load with what followed the save), LINK=clocks per
// block of 1 KiB, QUIT=n: the MCU gives up after n blocks. PICS=1: every new picture as a file.
// With CART2: after SECONDS, stop, wait for idle, write the second game, start it (STOPS=n: n random stops first).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include "Vp8_board.h"
#include "Vp8_board___024root.h"
#include "verilated.h"
static bool switched = false;
static const char* sav() { return getenv(switched ? "SAV2" : "SAV"); }
typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
static u64 rs = 88172645463325252ull; static u32 rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (u32)(rs >> 8); }
static std::vector<u8> rf(const char* p) { FILE* f = fopen(p, "rb"); if (!f) { perror(p); exit(2); } std::vector<u8> d; u8 b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n); fclose(f); return d; }
#define S(x) r->p8_board__DOT__soc__DOT__##x
static std::vector<u8> ps(8 << 20), bios;
static void stage(const char* name) {                    // as the MCU does (mcu/main/virtual_cart.c UploadPico8): whole 1 KiB blocks
	std::vector<u8> c = rf(name); u32 n = c.size(); auto pad = [](std::vector<u8> v) { v.resize((v.size() + 1023) & ~1023u); return v; };
	std::vector<u8> b = pad(bios), p = pad(c); memcpy(&ps[0x20000], b.data(), b.size()); memcpy(&ps[0x1c8000], p.data(), p.size());
	u8 info[1024] = {0}; memcpy(info + 0x3f0, "P8M1", 4); for (int i = 0; i < 4; i++) info[0x3f4 + i] = n >> 8 * i; 
	if (sav()) if (FILE* f = fopen(sav(), "rb")) { size_t k = fread(info, 1, 512, f); fclose(f); printf("save file: %zu bytes\n", k); }
	memcpy(&ps[0xfc00], info, 1024); }
int main(int argc, char** argv) {
	const double hz = 67108864; bios = rf(argv[1]); std::string out = argv[4]; double sec = atof(argv[3]); bool play = argc > 5 && atoi(argv[5]); const char* second = argc > 6 ? argv[6] : nullptr;
	for (auto& b : ps) b = rnd();
	stage(argv[2]); const int fit = getenv("FIT") ? atoi(getenv("FIT")) : 0;
	Vp8_board* t = new Vp8_board; auto* r = t->rootp; t->reset = 1; t->hreset = 1;
	const double ssat = getenv("SSAT") ? atof(getenv("SSAT")) : 1e9, slat = getenv("SLAT") ? atof(getenv("SLAT")) : 1e9; u32 ssm_max = 0; FILE* fh = fopen((out + ".fh").c_str(), "w");
	static std::vector<u8> img(16 << 20); u32 blocks = 0, reads = 0; if (getenv("SSIN")) { auto d = rf(getenv("SSIN")); memcpy(img.data(), d.data(), d.size()); ssm_max = d.size() / 8 - 1; }
	enum { IDLE, SHELL, RWAIT, RDATA, WWAIT, WDATA, WDONE } st = IDLE; bool lat = false; int xn = 0, queue = 0; u32 xa = 0; u64 until = 0;
	u64 shellw = 0, late = 0, over = 0, adrop = 0, idle = 0, lastpoll = 0, t0 = 0, f0 = 0, nf = 0, end = ~0ull, rel = 60000, stopped = 0, etot = 0, elong = 0, erun = 0, cross = 0, moved = 0, afterstop = 0, dry = 0, random_at = 0; bool dropped = false; u32 v0 = 0;
	std::string con; std::vector<u16> fifo; std::vector<u16> fb(160 * 144), shown; int row = 0; bool pm = false, pv = false; u64 odd = 0, frames = 0, vs0 = 0, vsper = 0, badper = 0, offcentre = 0; std::vector<u64> ft; u32 pa = 0; bool preq = false;
	auto result = [&](u64 c, double s) { int pg = 0; for (int i = 0; i < 2048; i++) pg += r->p8_board__DOT__pager__DOT__pt[i] != 0; int l5 = 0; for (u64 x : ft) l5 += x + (u64)(5 * hz) > ft.back();
		printf("RESULT fps %.2f last5s %.1f vps %.2f idle %.3f audio empty %.1f ms (longest %.1f) mem %d KiB full %d panel frames %llu period %llu | bad: shell writes %llu, late file reads %llu, overlapping requests %llu, row crossings %llu, moved requests %llu, audio lost %llu, odd rows %llu, odd periods %llu, border pixels %llu, write bursts run dry %llu\n",
			(nf - f0) / s, l5 / 5.0, (S(vcount) - v0) / s, idle / (s * hz), etot * 1e3 / hz, elong * 1e3 / hz, pg * 16, r->p8_board__DOT__pfull, (unsigned long long)frames, (unsigned long long)vsper, (unsigned long long)shellw, (unsigned long long)late, (unsigned long long)over, (unsigned long long)cross, (unsigned long long)moved, (unsigned long long)adrop, (unsigned long long)odd, (unsigned long long)badper, (unsigned long long)offcentre, (unsigned long long)dry); fflush(stdout);
		FILE* f = fopen((out + ".ppm").c_str(), "wb"); fprintf(f, "P6\n160 144\n255\n"); if (shown.size()) for (u16 v : shown) { u8 p[3] = {(u8)((v & 31) << 3), (u8)((v >> 5 & 31) << 3), (u8)((v >> 10 & 31) << 3)}; fwrite(p, 1, 3, f); } fclose(f); };
	for (u64 c = 0;; c++) {
		if (c == rel) { if (!frames && !t->idle) { printf("NEVER IDLE after power-on\n"); return 1; } t->reset = 0; t->hreset = 0; }
#ifndef NO_MRST
		t->mrst = c < 100;
#endif
		t->stretch = fit == 1 || (fit == 2 && (c / 26843546 + c / 268435456) & 1);
		if ((c & 0xffff) == 0) { u32 b = 0; bool quiet_ = false; if (play && t0) { double g = (c - t0) / hz; quiet_ = g >= ssat - 0.05; u32 h = (u32)(g * 4) * 2654435761u + 12345; h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15; u32 k = h & 7; b = k < 4 ? 8 : k == 4 ? 4 : k == 5 ? 1 : k == 6 ? 2 : 0; if ((int)(g * 8) & 1) { if (h & 0x100) b |= 32; if (h & 0x600) b |= 16; } } if (quiet_) b = 0; t->buttons = b; }
		t->clk = 0; t->hclk = c >> 1 & 1; t->x_valid = t->x_done = t->x_write_next = 0;
		bool req = t->x_request; if (req) { if (st > SHELL || lat) over++; lat = true; pa = t->x_address; preq = true; if (stopped) afterstop++; }
		if (c < 100) lat = preq = false;                      // controller in reset
		if (preq && t->x_address != pa) { moved++; preq = false; }
		switch (st) {
		case IDLE: if (lat) { lat = false; xa = t->x_address; xn = t->x_length; if ((xa & 1023) + xn > 1024) cross++; st = t->x_read ? RWAIT : WWAIT; until = c + (t->x_read ? 14 + (rnd() % 100 < 5 ? 5 : 0) : 9); }
			else if (queue) { queue--; st = SHELL; until = c + 177; } break;
		case SHELL: if (c >= until) st = IDLE; break;
		case RWAIT: if (c < until) break; st = RDATA;        // fall through
		case RDATA: t->x_valid = 1; t->x_rdata = ps[xa] | ps[xa + 1] << 8; xa += 2; xn -= 2; if (xn <= 0) { t->x_done = 1; preq = false; st = IDLE; } break;
		case WWAIT: if (c < until) break; st = WDATA;        // fall through
		case WDATA: if (xa < 0x20000) shellw++; t->x_write_next = xn > 2; ps[xa] = t->x_wdata; ps[xa + 1] = t->x_wdata >> 8; xa += 2; xn -= 2; if (xn <= 0) st = WDONE; break;
		case WDONE: t->x_done = 1; preq = false; st = IDLE; break; }
		t->eval();
		if (r->p8_board__DOT__rd && !r->p8_board__DOT__pb && dropped) { u32 a = r->p8_board__DOT__a & 0x3fffff; if (a >= 0x200000 && a < 0x2c0000) late++; }
		if (t->x_write_next && r->p8_board__DOT__pager__DOT__st == 4 && r->p8_board__DOT__pager__DOT__h == 3 && !r->p8_board__DOT__pager__DOT__have) dry++;   // the core paused inside a write burst
		if (r->p8_board__DOT__drop) dropped = true;
		if (t0) { if (S(snd__DOT__empty)) { etot++; erun++; elong = std::max(elong, erun); } else erun = 0; adrop += S(snd__DOT__wr) && S(snd__DOT__full); }
		if (S(dm_rd) && S(m_mmio) && S(mreg) == 10) { if (c - lastpoll < 400) idle += c - lastpoll; lastpoll = c; }
		if (S(con_wr)) { char ch = S(con_data); if (ch == '\n') { printf("[%.3f s] %s\n", (c - rel) / hz, con.c_str()); fflush(stdout); if (con == "end of test") end = std::min(end, c + 1); con.clear(); } else con += ch; }
		if (S(frame_wr)) { nf++; if (dropped) ft.push_back(c); if (dropped && !t0) { t0 = c; f0 = nf; v0 = S(vcount); idle = adrop = 0; if (end == ~0ull) end = c + (u64)(sec * hz); } }
		if (!t0 && c > rel + (u64)(6 * hz)) { printf("never started\n"); return 1; }
		if (sav()) { static int sm = 0; static u64 w = 0; static u8 blk[1024]; static bool was = false;
			if (t->save_dirty != was) { was = t->save_dirty; if (was) { printf("[%.4f s] save written by the game\n", (c - rel) / hz); fflush(stdout); } }
			if (sm == 0 && t->save_dirty && c % 1342177 == 0) { t->snap_blk = 0; t->snap_t = !t->snap_t; t->snap_seq = t->snap_seq + 1; sm = 1; w = c; }
			else if (sm == 1 && t->snap_ready && t->snap_ready_seq == t->snap_seq && c > w + 40) {
				for (int i = 0; i < 1024; i++) { t->qaddr = i; t->qclk = 0; t->eval(); t->qclk = 1; t->eval(); blk[i] = t->qdata; }
				FILE* f = fopen(sav(), "wb"); fwrite(blk, 1, 512, f); fclose(f); printf("[%.4f s] save copied to the card, still marked %d\n", (c - rel) / hz, t->save_dirty); fflush(stdout); sm = 0; }
			else if (sm == 1 && c > w + 100000) { printf("NO SAVE BLOCK\n"); return 1; } }
		if (getenv("PAUSE")) t->pause = t0 && c > t0 + (u64)(atof(getenv("PAUSE")) * hz);
		// the MCU's part of a save state (virtual_cart.c Pico8State): ask, then move each block and answer, after 0.5-1.5 LINK clocks
		{ static u64 due = 0, b0 = 0, giveup = 0; static u32 last = 0xffff, next = 0; static u64 start = 0; static bool on = false, saving = false; static const int link = getenv("LINK") ? atoi(getenv("LINK")) : 300, quit = getenv("QUIT") ? atoi(getenv("QUIT")) : -1; const double now = (c - rel) / hz;
			auto ask = [&](int b) { t->snap_blk = b; t->snap_t = !t->snap_t; };
			auto q = [&](u32 a) { t->qaddr = a; t->qclk = 0; t->eval(); t->qclk = 1; t->eval(); };
			auto answer = [&](u32 k) { for (int i = 0; i < 24; i++) q(0x600 | (k & 0x1ff)); q(0); q(0); };
			auto wrong = [&](const char* what, u32 v) { printf("[%.4f s] STATE PROTOCOL: %s %04x\n", now, what, v); exit(1); };
			bool sv = t0 && !getenv("SSIN") && c == t0 + (u64)(ssat * hz), ld = t0 && c == t0 + (u64)(slat * hz);
			if (sv || ld) { ask(3); start = c + 100; saving = sv; b0 = c; }                       // first the end of an earlier one
			if (start && c == start) { start = 0; const bool sv = saving; ask(sv ? 1 : 2); on = true; b0 = c; blocks = reads = 0; last = 0xffff; next = 0; due = 0; giveup = c + 3000; printf("[%.4f s] state %s asked\n", now, sv ? "save" : "load"); }
			if (giveup && c == giveup) { giveup = 0; if (quit == 0) { ask(3); on = false; printf("[%.4f s] cancelled before the first block\n", now); } else if (rnd() & 1) ask(saving ? 1 : 2); }   // the link repeats a command whose answer was lost
			const u32 id = t->snap_ready_seq; const bool rdy = t->snap_ready && (id & 0x4000);
			if (!on && rdy && id != last && c > b0 + 100 && c < b0 + 60000000 && quit < 0) wrong("a block after the end", id);
			if (on && rdy && id != last && !due) due = c + link / 2 + rnd() % (link + 1);
			static u64 again = 0; static u32 ak = 0; if (again && c == again) { again = 0; answer(ak); }     // an answer sent twice: the link's next read comes 1 us later at the earliest
			if (due && c >= due) { due = 0; const u32 k = id & 0x3fff; const bool want = id >> 15; if (want == saving) wrong("wrong direction", id);
				if ((int)blocks == quit) { ask(3); on = false; printf("[%.4f s] cancelled after %u blocks\n", now, blocks); }
				else { bool end = saving && blocks && k == 0; if (k != next && !end) wrong("not the next block", id); next = k + 1;
					if (want) { memcpy(&ps[0xfc00], &img[k * 1024], 1024); reads++; }
					else { u8 blk[1025]; for (int n = 0; n < 2; n++) for (int i = 0; i <= 1024; i++) { q(i); blk[i] = t->qdata; } q(0); memcpy(&img[k * 1024], blk, end ? 32 : 1024); ssm_max = std::max(ssm_max, (k + 1) * 128 - 1); }
					blocks++; last = id; answer(k); if (rnd() % 10 == 0) { again = c + 60 + rnd() % 300; ak = k; }
					if (end) { on = false; printf("[%.4f s] state saved: %u blocks in %.1f ms\n", now, blocks, (c - b0) * 1e3 / hz); }
					if (want && k * 128 + 127 >= ssm_max && ssm_max) { on = false; printf("[%.4f s] state loaded: %u blocks in %.1f ms\n", now, blocks, (c - b0) * 1e3 / hz); } } } }
		int ph = t->hclk; t->clk = 1; t->eval();
		static int lh = 0; if (ph && !lh) {                  // the shell, on hclk
			bool m = t->lcd_mode >> 1 & 1, v = t->lcd_vsync;
			if (v && !pv) { row = 0; frames++; shown = fb; if (t0) { u64 h = 1469598103934665603ull; for (u16 x : shown) h = (h ^ x) * 1099511628211ull; static u64 lh_ = 0; if (getenv("PICS") && (c - t0) / hz > 0.95 && h != lh_) { char n[300]; sprintf(n, "%s-%.4f.ppm", out.c_str(), (c - t0) / hz); FILE* f = fopen(n, "wb"); fprintf(f, "P6\n160 144\n255\n"); for (u16 v : shown) { u8 p[3] = {(u8)((v & 31) << 3), (u8)((v >> 5 & 31) << 3), (u8)((v >> 10 & 31) << 3)}; fwrite(p, 1, 3, f); } fclose(f); } lh_ = h; fprintf(fh, "%.4f %016llx\n", (c - t0) / hz, (unsigned long long)h); } fifo.clear(); if (vs0 && !stopped) { u64 p = c - vs0; if (p != vsper && vsper) badper++; vsper = p; } vs0 = c; }
			if (t->lcd_pixel) fifo.push_back(t->lcd_data);
			if (!m && pm) { queue += 3; if (fifo.size() != 160) odd++; if (fifo.size() >= 160 && row < 144) { std::copy(fifo.begin(), fifo.begin() + 160, fb.begin() + row * 160); for (int x = 0; x < 160 && fit < 2; x++) if ((fit ? x < 8 || x >= 152 : row < 8 || row >= 136 || x < 16 || x >= 144) && fifo[x]) offcentre++; } fifo.clear(); row++; }
			pm = m; pv = v; }
		lh = ph;
		// stops: STOPS=n more, 1-100 ms after a start, half of them while the pager is in the middle of something; then SECOND runs in full
		static int stops = getenv("STOPS") ? atoi(getenv("STOPS")) : 0; static bool inside = false; static bool each = getenv("EACH"); static u64 idled = 0; int ps_ = r->p8_board__DOT__pager__DOT__st;
		if (stops && !stopped && !random_at && c > rel) { random_at = rel + 67000 + rnd() % 6700000; inside = rnd() & 1; if (each) random_at = rel + (u64)(0.075 * hz) + rnd() % 1000000; }
		bool now = random_at && !stopped && c > rel && c >= random_at && (!inside || (ps_ != 1 && ps_ != 0 && ps_ != 13));
		// EACH=1: stop number n in pager state n % 14 (given up after 40 ms), at least 75 ms after the start, when the BIOS line is out
		if (each) now = random_at && !stopped && c >= random_at && (ps_ == stops % 14 || c > random_at + (u64)(0.04 * hz));
		if ((now || (c >= end && !random_at)) && !stopped) { if (!now) result(c, (c - t0) / hz); fclose(fh); if (ssm_max) { printf("state file %u bytes, blocks read back %u\n", ssm_max * 8 + 8, reads); FILE* f = fopen((out + ".ss").c_str(), "wb"); for (u32 i = 0; i <= ssm_max; i++) { fwrite(&img[i * 8], 1, 8, f); } fclose(f); } if (!second) return 0; t->reset = 1; t->hreset = 1; stopped = c; idled = 0; printf("stopped at %.4f s in pager state %d", (c - rel) / hz, ps_); }
		else if (stopped && t->reset && !idled) { if (t->idle && c > stopped) { idled = c; afterstop = 0; } else if (c > stopped + 30000000) { printf(" NEVER IDLE\n"); return 1; } }
		else if (stopped && t->reset) {
			if (!t->idle || afterstop || st > SHELL) { printf(" NOT IDLE AFTER ALL\n"); return 1; }
			if (c > idled + 5000) { printf(", idle after %llu clocks\n", (unsigned long long)(idled - stopped)); switched = true; stage(second); rel = c + 1000; stopped = 0; if (random_at) stops--; random_at = 0; if (!stops) second = nullptr;
				t0 = 0; dropped = false; nf = 0; ft.clear(); con.clear(); end = ~0ull; vsper = 0; vs0 = 0; pv = pm = false; fifo.clear(); etot = elong = erun = 0; } }
	}
}
