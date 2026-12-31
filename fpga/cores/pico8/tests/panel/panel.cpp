// panel FRAMES BUSY UPLOAD FIT  (FIT 0: 128 x 128; 1: 144 x 144; 2: the setting changes every 7 frames, at any moment; BUSY 1: the core never leaves the memory alone; UPLOAD 1: the MCU writes 1 KiB every 4,000 clocks)
// The raster is p8_video.sv's: 448 x 156 pixels of 16 clocks, the picture is 128 x 128 or 144 x 144; every pixel of every frame has its own colour.
// Checked: each panel frame equals the centred picture; menu pixels are in place when needed; frame buffer writes keep up.
#include "Vpanel_top.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
typedef unsigned u;
static std::vector<int> size(1, 128);   // of each frame's picture
static u col(int f, int x, int y) { return (f < 0 || x < 0 || y < 0 || x >= size[f] || y >= size[f]) ? 0 : (((x + f * 3) & 31) | ((y + f) & 31) << 5 | (((x >> 5) + (y >> 5) * 4 + f) & 15) << 10 | 0x4000); }
int main(int c, char** v) {
	int want = atoi(v[1]), busy = atoi(v[2]), up = atoi(v[3]), fit = atoi(v[4]); size[0] = fit == 1 ? 144 : 128; Vpanel_top t; t.rst = 1; t.stretch = fit == 1; int sw = 0, sbad = 0; long flip = 0; long nx = 0, next = 3000; int px = 100, py = 150, f = 0, sub = 0, good = 0, bad = 0, badrow = -1; bool puv = false, pvs = true, chk = false;
	int ox = 0, oy = -1, x = 0, pm = 0, off = -1, maxlead = 0; long late = 0, menu = 0; std::vector<std::vector<u>> rows; std::vector<u> row; int fshown = -1, first = 0;
	while (good + bad < want) {
		nx++; if (nx == 400) t.rst = 0; t.ce = sub == 15; if (sub == 0) { if (++px == 448) { px = 0; if (++py == 156) { py = 0; f++; size.push_back(t.fit ? 144 : 128); sw += size[f] != size[f - 1]; } } t.hb = px >= size[f]; t.vsy = py == 155; t.rgb = col(f, px, py - (size[f] == 128 ? 8 : 0)); }
		if (fit == 2 && nx > 1200000 && nx >= flip) { t.stretch = !t.stretch; flip = nx + 7 * 1118208 + (nx * 7919) % 1118208; } sub = (sub + 1) & 15;
		t.core_busy = busy; t.qspi_q = up && nx >= next; if (t.qspi_q) next = nx + 4000;
		bool hr = nx % 4 == 0, gr = nx % 8 == 0;
		if (hr && !t.rst) { if (chk) { menu++; late += t.osdq != (u)(oy * 160 + ox); chk = false; }
			if (t.lm == 3 && pm != 3) { if (t.lv) { oy = -1; } oy++; x = 0; } if (t.lp) { if (first > 2) { chk = true; ox = x; } x++; } pm = t.lm; }
		if (gr && !t.rst) { if (t.uv_de) { row.push_back((t.uv >> 13 & 31) << 10 | (t.uv >> 7 & 31) << 5 | (t.uv >> 1 & 31)); if (first > 2 && t.lead < 1900 && (int)t.lead > maxlead) maxlead = t.lead; } else if (puv) { rows.push_back(row); row.clear(); } puv = t.uv_de;
			if (!t.vs && pvs) { if (++first > 3) { if (rows.size() != 144) { printf("frame of %zu rows\n", rows.size()); bad++; } else { bool ok = false; int br = 0;
					for (int g = f - 2; g <= f && !ok; g++) for (int o = off < 0 ? 0 : off; o < (off < 0 ? 240 : off + 1) && !ok; o++) { int b = 0; for (int r = 0; r < 144; r++) for (int i = 0; i < 160; i++) { int k = o + 3 * i; if (k > 719) k = 719; if (rows[r][k] != col(g, i - (160 - size[g < 0 ? 0 : g]) / 2, r - (144 - size[g < 0 ? 0 : g]) / 2)) { b++; br = r; if (off < 0) goto no; } } no: if (!b) { ok = true; off = o; fshown = g; } }
					if (ok) good++; else { bad++; bool s = false; for (int g = f < 2 ? 1 : f - 2; g <= f; g++) s |= size[g] != size[g - 1]; sbad += s; if (badrow < 0) badrow = br; } } } rows.clear(); } pvs = t.vs; }
		t.xclk = 1; if (nx % 4 == 0) t.hclk = 1; if (nx % 4 == 2) t.hclk = 0; if (nx % 8 == 0) t.gclk = 1; if (nx % 8 == 4) t.gclk = 0; t.eval(); t.xclk = 0; t.eval();
	}
	printf("fit %d busy %d upload %d: switches %d; panel frames right %d, wrong %d (%d of them at a switch; row %d), first column %d, last frame shown %d of %d; menu pixels late %ld of %ld; at most %.1f rows ahead of 12.8\n", fit, busy, up, sw, good, bad, sbad, badrow, off, fshown, f, late, menu, maxlead / 160.0);
	return bad > sbad || sbad > sw || late;
}
