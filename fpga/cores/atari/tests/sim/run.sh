#!/bin/bash
# Build and run the Atari core simulation: the real emu_system_top (board core,
# ROM cache, state engine, video bridge, scanned systems) with a behavioural
# PSRAM. usage: run.sh GAME OUTDIR [frames]   (env: see atari_test.cpp)
set -euo pipefail
cd "$(dirname "$0")"
M=../..
export PATH=${OSS_CAD:-$M/../../../../toolchains/oss-cad-suite}/bin:$PATH
OBJ=${ATARI_OBJ:-build/obj}
mkdir -p build "$2"
verilator ${ATARI_VFLAGS:-} --cc --exe --build -j 8 -O3 --x-assign fast --x-initial fast -Wno-fatal -Wno-lint -Wno-style \
  --top-module atari_sim_top -Mdir $OBJ -I$M/generated -I$M/board-rtl \
  atari_sim_top.sv gowin_prims.v $M/emu_system_top.v $M/atari_board_core.sv $M/lynx_state_engine.sv \
  $M/board-rtl/atari_video_bridge.sv $M/board-rtl/atari_ss_adapter.sv $M/board-rtl/gg_async_fifo.sv $M/board-rtl/gg_audio_bridge.sv \
  $M/gg_rom_bridge.sv $M/lynx_audio_lpf.sv $M/generated/a78_sys_ss.v $M/generated/a52_sys_ss.v \
  atari_test.cpp > build/verilator.log 2>&1 || { tail -30 build/verilator.log; exit 1; }
case $OBJ in /*) BIN=$OBJ/Vatari_sim_top;; *) BIN=$PWD/$OBJ/Vatari_sim_top;; esac
G="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; O="$(mkdir -p "$2" && cd "$2" && pwd)"
export ATARI_BIOS="${ATARI_BIOS:-$(cd $M && pwd)/vendor/Atari800_MiSTer/altirra/altirraos-5200.rom}"
cd $M/board-rtl   # $readmemh files
"$BIN" "$G" "$O" "${3:-12}"
