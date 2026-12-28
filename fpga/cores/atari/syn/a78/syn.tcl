# Atari 7800 system -> Gowin netlist (impl/gwsynthesis/a78_sys.vg) for tools/scanify.py.
set_device GW5A-EV25UG256CC1/I0 -device_version A
set v ../../vendor/Atari7800_MiSTer/rtl
set r ../../a78-rtl
foreach f {6502/mos6502_pkg 6502/mos6502_alu 6502/mos6502_decode 6502/mos6502_dp 6502/mos6502_ctl 6502/mos6502 6502/sally
           Maria/DMA Maria/maria Maria/control Maria/video_sync
           Pokey/pokey_cells Pokey/pokey_clkgen Pokey/pokey_bus Pokey/pokey_poly Pokey/pokey_clkdiv Pokey/pokey_chan
           Pokey/pokey_audio Pokey/pokey_mixer Pokey/pokey_irq Pokey/pokey_pots Pokey/pokey_kbd Pokey/pokey_serial
           Pokey/pokey Pokey/pokey_adapter RIOT/M6532} {
    add_file -type verilog "$v/$f.sv"
}
add_file -type verilog "$v/bram.v"
foreach f {cache_ram.v line_ram.sv TIA.sv a78_cart.sv a78_parts.sv a78_sys.sv} { add_file -type verilog "$r/$f" }
set_option -top_module a78_sys
set_option -verilog_std sysv2017
set_option -disable_io_insertion 1
set_option -rw_check_on_ram 0
set_option -output_base_name a78_sys
run syn
