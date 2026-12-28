# Atari 5200 system -> Gowin netlist (impl/gwsynthesis/a52_sys.vg) for tools/scanify.py.
# Sources: a52-rtl/gowin (made by a52-rtl/make_gowin.sh) and a52-rtl/a52_sys.vhd.
set_device GW5A-EV25UG256CC1/I0 -device_version A
set g ../../a52-rtl/gowin
foreach f {synchronizer.vhdl delay_line.vhdl latch_delay_line.vhdl wide_delay_line.vhdl generic_ram_infer.vhdl
           mult_infer.vhdl simple_low_pass_filter.vhdl syncreset_enable_divider.vhd complete_address_decoder.vhdl
           simple_counter.vhdl enable_divider.vhdl shared_enable.vhdl reg_file.vhdl
           cpu_65xx.vhd cpu.vhd antic_counter.vhdl antic_dma_clock.vhdl antic.vhdl
           gtia_palette.vhdl gtia_player.vhdl gtia_priority_store.vhdl gtia_priority.vhdl gtia.vhdl
           pokey_poly_4.vhdl pokey_poly_5.vhdl pokey_poly_17_9.vhdl pokey_countdown_timer.vhdl pokey_noise_filter.vhdl
           pokey_keyboard_scanner.vhdl pokey_mixer_simple.vhdl pokey.vhdl pot_from_signed.vhdl ps2_to_atari5200.vhdl
           irq_glue.vhdl pia.vhdl pbi_rom.vhdl covox.vhd freezer_logic.vhd cart_logic.vhd address_decoder.vhdl
           internalromram.vhd atari5200core.vhd atari5200core_simplesdram.vhd} {
    add_file -type vhdl "$g/$f"
}
add_file -type vhdl ../../a52-rtl/a52_sys.vhd
set_option -top_module a52_sys
set_option -vhdl_std vhd2008
set_option -disable_io_insertion 1
set_option -output_base_name a52_sys
run syn
