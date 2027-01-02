#!/bin/bash
# Game Boy screen effects (Verilator): COLOR TEMP, FRAME BLEND, 1989 MODE and DEAD LINES against a separate
# model. The dead lines arrive as the firmware's messages. Runs the lines of vid_system_top.v from the blending to the overlay, at every screen
# position, with random pictures in every combination of the settings.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
core="$here/../../src/rtl/BSP"
source="$here/../../../../esp32t/src/rtl/BSP/vid_system_top.v"
out="${GB_SCREEN_SIM_DIR:-${TMPDIR:-/tmp}/gb-screen-sim}"
mkdir -p "$out"
{ sed -n '1,/^\/\/ BODY/p' "$here/screen_dut.v"
  sed -n '/^    \/\/ Color temperature, ModRetro/,/^    wire \[14:0\] gb_lcd_data = /p' "$source"
  sed -n '/^    \/\/ Frame blending, 5-bit channels in/,/^    \/\/ OSD and overlay/p' "$source"
  grep 'assign dead_line_' "$core/system_monitor.sv"
  echo '    assign shown = psel;'; echo endmodule
  sed -n '/^module dead_line_ram/,/^endmodule/p; /^module crosstalk_ram/,/^endmodule/p' "$source"; cat "$core/uart_packet_wrapper_rx.sv" "${SDPB_MODEL:-$here/sdpb.v}"; } > "$out/screen_dut.v"
patterns="$here/../../../../../mcu/components/osd/display"
cc -O2 -c -I"$patterns" "$patterns/dead_line_patterns.c" -o "$out/patterns.o"
verilator --cc --exe --build -O3 -CFLAGS "-std=c++17 -O2 -I$patterns" --top-module screen_dut -Wno-fatal -Wno-lint -Wno-style \
 --Mdir "$out/obj" "$out/screen_dut.v" "$here/screen_test.cpp" "$out/patterns.o" > "$out/build.log" 2>&1
"$out/obj/Vscreen_dut" "$@"
