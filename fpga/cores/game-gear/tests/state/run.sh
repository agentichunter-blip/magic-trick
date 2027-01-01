#!/bin/bash
# Game Gear save-state engine test (Verilator). Saves through the 1 KiB block
# buffer, restores from a payload staged in modelled PSRAM, and requires the
# restored game to replay the saved game's CPU bus, video and audio exactly.
#   run.sh ROM.gg [warm-up cycles] [compared cycles]
# Sonic The Hedgehog (World) (Rev 1): 1100000000 reaches Green Hill Zone.
# Master System mode: GG_SMS=1 (GG_STRETCH=1 for the stretched picture); the
# panel stream from the video bridge is saved as panel-*.ppm.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
core="$(cd "$here/../.." && pwd)"
out="${GG_STATE_SIM_DIR:-${TMPDIR:-/tmp}/gg-state-sim}"
mkdir -p "$out"
verilator --cc --exe --build -CFLAGS "-std=c++17 -O2" -MAKEFLAGS "OPT_FAST=-O2" -j 8 \
 --top-module gg_ss_sim_top -Wno-fatal -Wno-lint -Wno-style --Mdir "$out/obj" \
 "$here/gg_ss_sim_top.sv" "$core/gg_board_core.sv" "$core/board-rtl/gg_state_clock.sv" \
 "$core/board-rtl/gg_video_bridge.sv" "$core/board-rtl/gg_async_fifo.sv" \
 "$core/gg_state_engine.sv" "$core/gg_rom_bridge.sv" "$core/gg_system.v" "$core/generated/video.v" \
 "$core/gg_cheatcodes.sv" "$core"/vendor/SMS_MiSTer/rtl/jt89/*.v "$core/vendor/SMS_MiSTer/rtl/MC8123.v" \
 "$core/vendor/SMS_MiSTer/rtl/SEGASYS1_PRGDEC.v" "$core/vendor/SMS_MiSTer/rtl/parts.v" \
 "$here/ss_test.cpp" > "$out/build.log" 2>&1
cd "$out"   # screenshots (captured/saved-run/restored-run .ppm) land here
"$out/obj/Vgg_ss_sim_top" "$@"
# Stand-in frames of the video bridge while frozen (display path).
verilator --cc --exe --build -CFLAGS "-std=c++17 -O2" -j 8 --top-module gg_video_bridge -Wno-fatal -Wno-lint -Wno-style \
 --Mdir "$out/obj_video" "$core/board-rtl/gg_video_bridge.sv" "$core/board-rtl/gg_async_fifo.sv" \
 "$here/video_bridge_test.cpp" > "$out/build_video.log" 2>&1
"$out/obj_video/Vgg_video_bridge"
# Game Gear 4:3 picture against a separate model, with mode switches and freezes.
verilator --cc --exe --build -CFLAGS "-std=c++17 -O2" -j 8 --top-module gg_video_bridge -Wno-fatal -Wno-lint -Wno-style \
 --Mdir "$out/obj_43" "$core/board-rtl/gg_video_bridge.sv" "$core/board-rtl/gg_async_fifo.sv" \
 "$here/video_43_test.cpp" > "$out/build_43.log" 2>&1
"$out/obj_43/Vgg_video_bridge"
# Battery save: import at start, live cartridge RAM reads, dirty flag.
verilator --cc --exe --build -CFLAGS "-std=c++17 -O2" -MAKEFLAGS "OPT_FAST=-O2" -j 8 \
 --top-module gg_ss_sim_top -Wno-fatal -Wno-lint -Wno-style --Mdir "$out/obj_cart" \
 "$here/gg_ss_sim_top.sv" "$core/gg_board_core.sv" "$core/board-rtl/gg_state_clock.sv" \
 "$core/board-rtl/gg_video_bridge.sv" "$core/board-rtl/gg_async_fifo.sv" \
 "$core/gg_state_engine.sv" "$core/gg_rom_bridge.sv" "$core/gg_system.v" "$core/generated/video.v" \
 "$core/gg_cheatcodes.sv" "$core"/vendor/SMS_MiSTer/rtl/jt89/*.v "$core/vendor/SMS_MiSTer/rtl/MC8123.v" \
 "$core/vendor/SMS_MiSTer/rtl/SEGASYS1_PRGDEC.v" "$core/vendor/SMS_MiSTer/rtl/parts.v" \
 "$here/cart_save_test.cpp" > "$out/build_cart.log" 2>&1
"$out/obj_cart/Vgg_ss_sim_top"
