#!/bin/bash
# Game Boy screen effects (Verilator): FRAME BLEND, 1989 MODE and DEAD LINES against a separate
# model. Runs the lines of vid_system_top.v from the blending to the overlay, at every screen
# position, with random pictures in every combination of the settings.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source="$here/../../../../esp32t/src/rtl/BSP/vid_system_top.v"
out="${GB_SCREEN_SIM_DIR:-${TMPDIR:-/tmp}/gb-screen-sim}"
mkdir -p "$out"
{ sed -n '1,/^\/\/ BODY/p' "$here/screen_dut.v"
  sed -n '/^    \/\/ Frame blending, 5-bit channels in/,/^    \/\/ OSD and overlay/p' "$source"
  echo '    assign shown = psel;'; echo endmodule; } > "$out/screen_dut.v"
verilator --cc --exe --build -O3 -CFLAGS "-std=c++17 -O2" --top-module screen_dut -Wno-fatal -Wno-lint -Wno-style \
 --Mdir "$out/obj" "$out/screen_dut.v" "$here/screen_test.cpp" > "$out/build.log" 2>&1
"$out/obj/Vscreen_dut"
