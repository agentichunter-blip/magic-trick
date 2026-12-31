#!/bin/zsh
# run.sh  save states over the real QSPI receiver, four seeds at once (iverilog on PATH)
cd ${0:a:h}; mkdir -p obj; iverilog -g2012 -DVERILATOR -o obj/tb tb.sv ../../p8-rtl/p8_save.sv ../../../../esp32t/src/rtl/BSP/qspi_slave.v || exit 1
for s in 1 2 3 4; do (vvp obj/tb +seed=$s > obj/run$s.txt 2>&1) & done; wait; tail -qn3 obj/run[1-4].txt; [ $(cat obj/run[1-4].txt | grep -c "^PASS") = 4 ] && echo "ALL PASS"
