#!/bin/zsh
# run.sh BIOS CART.p8c SECONDS NAME   (FIT=0|1|2, NOBUILD=1)   the circuit Gowin really built against the source, same memory and buttons
# Run it after every build, before an image goes on a Chromatic: a source-only simulation cannot show logic that the synthesis
# dropped (2026-12-30: names used before their declaration, black screen on the Chromatic). About 2 minutes per 0.1 s.
# Check to 0.2 s: "lit pixels 569", sound, and identical requests. Gowin picks new names for the memory signals of p8_board
# in each build: if the model does not compile, look them up in p8_pager's and PSRAMBIST_Burst's netlist and fix gate_top.sv.
cd ${0:a:h}; R=../..; V=${VG:-$R/impl/gwsynthesis/magic_trick_pico8.vg}; mkdir -p out
python3 - $V <<'P' || exit 1
import sys
L=open(sys.argv[1]).read(); a=L.index('module p8_bram ('); b=L.index('endmodule',L.index('module p8_board ('))
open('core.vg','w').write(L[a:b+9].replace('module p8_board (','module p8_board_gate (')+'\n')
P
W=(-Wno-fatal -Wno-lint -Wno-style); O=(--cc --exe --build -O3 -j 4 --top-module p8_board --x-assign fast --x-initial fast --no-assert --no-timing $W -CFLAGS "-O2 -march=native")
F=($R/p8defs.svh); for r in p8_bram rv32_cpu p8_icache p8_dcache p8_tunit p8_pix p8_ddr_arb p8_video p8_audio p8_blit p8_ext p8_save p8_soc p8_pager; do F+=($R/p8-rtl/$r.sv); done
[[ -n $NOBUILD ]] || {
verilator $O --Mdir objg lean.v core.vg gate_top.sv tb.cpp -o sim > objg.log 2>&1 || { grep rror objg.log | head; exit 1; }
verilator $O --Mdir objr $F $R/p8_panel.sv $R/p8_board.sv tb.cpp -o sim > objr.log 2>&1 || { grep rror objr.log | head; exit 1; }
}
for k in r g; do obj$k/sim $1 $2 $3 out/$4-$k > out/$4-$k.txt & done; wait
tail -qn1 out/$4-r.txt out/$4-g.txt; wc -l out/$4-r.snd; for e in req snd ppm $([[ -e out/$4-r.sav ]] && echo sav) $([[ -e out/$4-r.sts ]] && echo sts); do cmp out/$4-r.$e out/$4-g.$e || { echo "DIFFERENT"; exit 1; }; done; echo "PASS: identical"
