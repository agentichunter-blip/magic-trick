#!/bin/zsh
# run.sh  the pager on the real controller, four seeds at once (oss-cad-suite's ghdl and iverilog on PATH; about a minute)
cd ${0:a:h}; mkdir -p obj; python3 convert.py ../../../../esp32t/src/rtl/BSP > obj/convert.log 2>&1 || { tail obj/convert.log; exit 1; }
iverilog -g2012 -o obj/tb tb.sv obj/ctrl.v ../../p8-rtl/p8_pager.sv || exit 1
for s in 1 2 3 4; do (vvp obj/tb +seed=$s > obj/run$s.txt 2>&1) & done; wait; grep -L PASS obj/run[1-4].txt | grep . && exit 1; grep -h "round 2" obj/run[1-4].txt; echo PASS
