# Arduboy system -> Gowin netlist (impl/gwsynthesis/ab_sys.vg) for tools/scanify.py.
set_device GW5A-EV25UG256CC1/I0 -device_version A
set r ../../ab-rtl
foreach f {atmega-eep atmega-pio atmega-pll atmega-spi-m atmega-tim-10bit atmega-tim-16bit atmega-tim-8bit
           atmega-uart atmega32u4 mega-alu mega-core mega-reg ab_noise ab_oled ab_ram ab_sys} {
    add_file -type verilog "$r/$f.v"
}
set_option -include_path $r
set_option -top_module ab_sys
set_option -verilog_std sysv2017
set_option -disable_io_insertion 1
set_option -output_base_name ab_sys
run syn
