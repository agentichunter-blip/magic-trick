#!/bin/zsh
# build.sh  Verilator model of the board module; then: obj/sim BIOS CART.p8c SECONDS OUT [play] [CART2.p8c]
cd ${0:a:h}; R=../..
F=($R/p8defs.svh); for r in p8_bram rv32_cpu p8_icache p8_dcache p8_tunit p8_pix p8_ddr_arb p8_video p8_audio p8_blit p8_ext p8_save p8_soc p8_pager; do F+=($R/p8-rtl/$r.sv); done
verilator --cc --exe --build -O3 -j 4 --top-module p8_board --x-assign fast --x-initial fast --no-assert -Wno-fatal -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM \
 -CFLAGS "-O3 -march=native" --Mdir obj pub.vlt $F $R/p8_panel.sv $R/p8_board.sv tb.cpp -o sim > build.log 2>&1 && echo ok || { echo FAILED; grep -E "rror" build.log | head; }
