#!/bin/bash
# Build and run the mini core simulation: the real emu_system_top (board core,
# ROM cache, state engine, video bridge, scanned systems) with a behavioural
# PSRAM. usage: run.sh GAME OUTDIR [frames]   (env: MINI_SYS 1/2/3, see mini_test.cpp)
set -euo pipefail
cd "$(dirname "$0")"
M=../..
export PATH=${OSS_CAD:-$M/../../../../toolchains/oss-cad-suite}/bin:$PATH
OBJ=${MINI_OBJ:-build/obj}
mkdir -p build "$2"
verilator ${MINI_VFLAGS:-} --cc --exe --build -j 8 -O3 --x-assign fast --x-initial fast -Wno-fatal -Wno-lint -Wno-style \
  --top-module mini_sim_top -Mdir $OBJ -I$M/generated -I$M/board-rtl \
  mini_sim_top.sv gowin_prims.v $M/emu_system_top.v $M/mini_board_core.sv $M/lynx_state_engine.sv \
  $M/board-rtl/mini_video_bridge.sv $M/board-rtl/mini_ss_adapter.sv $M/board-rtl/gg_async_fifo.sv $M/board-rtl/gg_audio_bridge.sv \
  $M/gg_rom_bridge.sv $M/lynx_audio_lpf.sv $M/generated/a26_sys_ss.v $M/generated/ab_sys_ss.v $M/generated/c8_sys_ss.v \
  mini_test.cpp > build/verilator.log 2>&1 || { tail -30 build/verilator.log; exit 1; }
case $OBJ in /*) BIN=$OBJ/Vmini_sim_top;; *) BIN=$PWD/$OBJ/Vmini_sim_top;; esac
cd $M/board-rtl   # $readmemh files
"$BIN" "$1" "$2" "${3:-12}"
