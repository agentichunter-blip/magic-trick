# Atari 2600 system -> Gowin netlist (impl/gwsynthesis/a26_sys.vg) for tools/scanify.py.
set_device GW5A-EV25UG256CC1/I0 -device_version A
set r ../../a26-rtl
foreach f {T65/T65_Pack T65/T65_ALU T65/T65_MCode T65/T65 TIA/Common TIA/NTSCLookups TIA/VGAColorTable
           TIA/audio_argh2600 TIA/TIA A6507 A6532 A2601Core A2601top a26_sys} {
    add_file -type vhdl "$r/$f.vhd"
}
set_option -top_module a26_sys
set_option -vhdl_std vhd2008
set_option -disable_io_insertion 1
set_option -output_base_name a26_sys
run syn
