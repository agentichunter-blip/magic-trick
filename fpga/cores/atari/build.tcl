source sources.tcl
set_device GW5A-EV25UG256CC1/I0 -device_version A 
set_option -synthesis_tool gowinsynthesis
set_option -top_module top
set_option -verilog_std sysv2017
set_option -vhdl_std vhd2008
# No read/write collision bypass logic (as the Lynx core): the systems' RAMs
# come from their own netlists, and every block of logic counts.
set_option -rw_check_on_ram 0
set_option -use_sspi_as_gpio 1
set_option -power_on_reset_monitor 1
set_option -use_i2c_as_gpio 1
set_option -use_cpu_as_gpio 1
set_option -multi_boot 1
set_option -bit_format bin
set_option -bg_programming userlogic
set_option -output_base_name magic_trick_atari
# Compressed bitstream: the five-core flash layout gives each slot 768 KiB.
set_option -bit_compress 1
set_option -include_path {generated}
set_option -use_mspi_as_gpio 1
add_file -type cst      "src/board/evt1_x2/evt1_x2.cst"
#add_file -type gao      "src/psram.rao"

#add_file -type verilog "src/rtl/USB/USBUVC/usbuvc_top.v"
#add_file -type verilog "src/rtl/USB/USBUVC/Gowin_PLL_UVC/Gowin_PLL_UVC.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb_video/usb_defs.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb_video/usb_descriptor_video.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb_video/uvc_defs.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb_device_controller/usb_device_controller.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb2_0_softphy/usb2_0_softphy_top.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb2_0_softphy/usb2_0_softphy_name.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb2_0_softphy/usb2_0_softphy_encryption.v"
#add_file -type verilog "src/rtl/USB/USBUVC/usb2_0_softphy/static_macro_define.v"


add_file -type verilog "../../esp32t/src/gowin_pll_preevt/gowin_pll.v"
add_file -type verilog "src/top.v"
# Placement algorithm 3: with the Rampart and pixel-pair changes (2026-12-28), 4 left
# xclk 0.15 ns short of 67.109 MHz; 3 gives 67.46 (0, 1 and 2 also met it, by less).
set_option -place_option 3
# Timing-driven routing: route_option 0 left the 5200 memory-hole fix 0.3-0.4 ns
# short of 67.109 MHz (2026-12-27); 1 gives 67.49 MHz.
set_option -route_option 1
add_file -type sdc "src/board/evt1_x2/atari_board.sdc"
add_file -type verilog "core_reload.sv"
set_option -multiboot_address_width 24
set_option -multiboot_mode single
# Next boot: the installer sets it for the slot this core is put in
# (tools/set_next_boot.py); built for slot 0x270000 (in place of the mini
# core), followed by the Lynx core (slot 0x330000).
set_option -multiboot_spi_flash_address 0x330000
run all
