#!/bin/bash
# RTL check of the 7800 system alone (a78_rtl_tb.cpp). usage: run_a78_rtl.sh ROM OUT.raw [frames]
set -euo pipefail
cd "$(dirname "$0")"
V=../../vendor/Atari7800_MiSTer/rtl; R=../../a78-rtl
export PATH=${OSS_CAD:-../../../../../../toolchains/oss-cad-suite}/bin:$PATH
files=()
for f in 6502/mos6502_pkg 6502/mos6502_alu 6502/mos6502_decode 6502/mos6502_dp 6502/mos6502_ctl 6502/mos6502 6502/sally \
  Maria/DMA Maria/maria Maria/control Maria/video_sync Pokey/pokey_cells Pokey/pokey_clkgen Pokey/pokey_bus Pokey/pokey_poly \
  Pokey/pokey_clkdiv Pokey/pokey_chan Pokey/pokey_audio Pokey/pokey_mixer Pokey/pokey_irq Pokey/pokey_pots Pokey/pokey_kbd \
  Pokey/pokey_serial Pokey/pokey Pokey/pokey_adapter RIOT/M6532; do files+=("$V/$f.sv"); done
mkdir -p build
verilator ${A78_VFLAGS:-} --cc --exe --build -j 8 -O2 -Wno-fatal -Wno-lint -Wno-style --top-module a78_sys -Mdir build/a78rtl \
  "${files[@]}" $V/bram.v $R/cache_ram.v $R/line_ram.sv $R/TIA.sv $R/a78_cart.sv $R/a78_parts.sv $R/a78_sys.sv a78_rtl_tb.cpp \
  > build/a78rtl.log 2>&1 || { tail -20 build/a78rtl.log; exit 1; }
build/a78rtl/Va78_sys "$@"
