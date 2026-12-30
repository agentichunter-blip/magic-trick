# Neo Geo Pocket / Neo Geo Pocket Color core. From this directory: gw_sh build.tcl
set_device GW5A-EV25UG256CC1/I0 -device_version A
source sources.tcl
set_option -synthesis_tool gowinsynthesis
set_option -top_module top
set_option -verilog_std sysv2017
set_option -vhdl_std vhd2008
set_option -rw_check_on_ram 0
set_option -use_sspi_as_gpio 1
set_option -power_on_reset_monitor 1
set_option -use_i2c_as_gpio 1
set_option -use_cpu_as_gpio 1
set_option -multi_boot 1
set_option -bit_format bin
# Compressed bitstream: the five-core flash layout gives each slot 768 KiB.
set_option -bit_compress 1
set_option -bg_programming userlogic
set_option -use_mspi_as_gpio 1
set_option -multiboot_address_width 24
set_option -multiboot_mode single
# Next boot: the installer sets it for the slot this core is put in (fpga/tools/set_next_boot.py).
set_option -multiboot_spi_flash_address 0
set_option -output_base_name magic_trick_ngp
# Placement 3 met timing (console clock 55.6 MHz, 49.133 needed) and is the build tested on hardware (2026-12-30).
set_option -place_option 3
set_option -route_option 0
add_file -type cst "src/board/evt1_x2/evt1_x2.cst"
add_file -type sdc "src/board/evt1_x2/ngp_board.sdc"
add_file -type verilog "../../esp32t/src/gowin_pll_preevt/gowin_pll.v"
add_file -type verilog "core_reload.sv"
run all
