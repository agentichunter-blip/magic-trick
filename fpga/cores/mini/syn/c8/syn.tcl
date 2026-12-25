# CHIP-8 / SUPER-CHIP machine -> Gowin netlist (impl/gwsynthesis/c8_sys.vg) for tools/scanify.py.
set_device GW5A-EV25UG256CC1/I0 -device_version A
add_file -type verilog "../../c8-rtl/c8_sys.v"
set_option -top_module c8_sys
set_option -verilog_std sysv2017
set_option -disable_io_insertion 1
set_option -output_base_name c8_sys
run syn
