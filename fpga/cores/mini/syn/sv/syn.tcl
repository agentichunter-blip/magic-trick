# Watara Supervision system -> Gowin netlist (impl/gwsynthesis/sv_sys.vg) for tools/scanify.py.
set_device GW5A-EV25UG256CC1/I0 -device_version A
set r ../../sv-rtl
foreach f {regbank_axy reg_sp reg_pc fsm_intnmi fsm_execution_unit core r65c02_tc} {
    add_file -type vhdl "$r/cpu/$f.vhd"
}
foreach f {bram.v sv_sys.v} { add_file -type verilog "$r/$f" }
foreach f {supervision lcd dma audio} { add_file -type verilog "$r/$f.sv" }
set_option -top_module sv_sys
set_option -vhdl_std vhd2008
set_option -verilog_std sysv2017
set_option -disable_io_insertion 1
set_option -output_base_name sv_sys
run syn
