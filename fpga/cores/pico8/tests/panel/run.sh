#!/bin/zsh
# run.sh  the picture path up to the panel's pins (Verilator, about a minute)
cd ${0:a:h}; R=../..; mkdir -p obj
verilator --cc --exe --build -O3 -j 4 --x-assign 0 --x-initial 0 -Wno-fatal -Wno-lint -Wno-style -Wno-MULTIDRIVEN -CFLAGS -O2 --top-module panel_top --Mdir obj panel_top.sv $R/p8_panel.sv $R/src/rtl/BSP/ST7785_panel_master.v \
 $R/src/rtl/BSP/mm_burst_read_to_stream.v $R/../../esp32t/src/rtl/BSP/gb_burst_write.v panel.cpp -o panel > obj/build.log 2>&1 || { grep -E "rror" obj/build.log | head; exit 1; }
for a in "0 0 0" "1 0 0" "0 1 0" "1 1 0" "1 1 1" "0 0 1" "1 1 2" "0 0 2"; do n=12; [[ $a = *2 ]] && n=60; obj/panel $n ${=a} > obj/${a// /}.txt || echo "FAILED $a" >> obj/${a// /}.txt & done; wait; cat obj/[01][01][012].txt
