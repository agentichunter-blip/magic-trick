#!/bin/sh
# Makes a52-rtl/gowin/: the Atari800_MiSTer a8core files the 5200 uses, with the
# two changes Gowin needs. Run again after updating vendor/Atari800_MiSTer.
#  - address_decoder.vhdl: Gowin cannot index the result of a type conversion
#    (two SuperCart bank lines; same value, written without the slice).
#  - antic.vhdl: playfield DMA ends at or after its end clock (Moon Patrol, below).
#  - pot_wobble.py: a held d-pad direction wobbles 0-2 lines at its stop, as a
#    real stick does (Galaxian calibrates only from even readings).
#  - tools/strip_defaults.py: connect every input with a default that an instance
#    leaves out to that default, then drop the defaults (Gowin honours neither).
set -e
cd "$(dirname "$0")"
V=../vendor/Atari800_MiSTer/rtl/common
rm -rf gowin && mkdir gowin
for f in atari5200core.vhd atari5200core_simplesdram.vhd internalromram.vhd cart_logic.vhd covox.vhd cpu.vhd \
         cpu_65xx.vhd freezer_logic.vhd address_decoder.vhdl antic.vhdl antic_counter.vhdl antic_dma_clock.vhdl \
         enable_divider.vhdl gtia.vhdl gtia_palette.vhdl gtia_player.vhdl gtia_priority_store.vhdl gtia_priority.vhdl \
         irq_glue.vhdl pbi_rom.vhdl pia.vhdl pokey.vhdl pokey_countdown_timer.vhdl pokey_keyboard_scanner.vhdl \
         pokey_mixer_simple.vhdl pokey_noise_filter.vhdl pokey_poly_17_9.vhdl pokey_poly_4.vhdl pokey_poly_5.vhdl \
         pot_from_signed.vhdl ps2_to_atari5200.vhdl reg_file.vhdl shared_enable.vhdl simple_counter.vhdl \
         wide_delay_line.vhdl; do
	tr -d '\r' < $V/a8core/$f > gowin/$f
done
for f in syncreset_enable_divider.vhd complete_address_decoder.vhdl delay_line.vhdl generic_ram_infer.vhdl \
         mult_infer.vhdl synchronizer.vhdl latch_delay_line.vhdl simple_low_pass_filter.vhdl; do
	tr -d '\r' < $V/components/$f > gowin/$f
done
perl -0pi -e "s/std_logic_vector\(unsigned\('0' & bank1next & bank0next\)\+1\)\(4 downto 1\)/std_logic_vector(unsigned('0' & bank1next & bank0next(1))+1)/; s/std_logic_vector\(unsigned\('0' & bank1next & bank0next\)\+1\)\(3 downto 1\)/std_logic_vector(unsigned(bank1next & bank0next(1))+1)/" gowin/address_decoder.vhdl
grep -q "bank0next(1))+1)" gowin/address_decoder.vhdl
python3 pot_wobble.py gowin/pot_from_signed.vhdl
# ANTIC: end playfield DMA once hcount reaches or passes its end, not only on the
# exact clock. The end moves with HSCROL; a smaller HSCROL written just before it
# (Moon Patrol's DLI writes one at cycle ~106) moved it behind hcount, the DMA ran
# on into the next line and its character-name fetch cancelled the display-list
# fetch there: ANTIC repeated a DLI row down the screen and the stacked DLIs ran the
# VBI twice (2026-12-28).
perl -0pi -e 's/if \(hcount_reg = playfield_dma_end_cycle\) then/if (unsigned(hcount_reg) >= unsigned(playfield_dma_end_cycle)) then/' gowin/antic.vhdl
grep -q "unsigned(hcount_reg) >= unsigned(playfield_dma_end_cycle)" gowin/antic.vhdl
# Only controller 1 exists: ports 2-4 read as unplugged (every POT 228, as a
# real 5200 with nothing in them) instead of centred sticks. Galaxian checks
# port 2 at each turn and, if a stick is there, may read it instead (2026-12-28).
perl -0pi -e "s/(pot[2-7] : entity work\.pot_from_signed.*?ENABLED => )CONSOL_OUT\(2\)/\$1'0'/gs" gowin/atari5200core_simplesdram.vhd
[ "$(grep -c "ENABLED => '0'" gowin/atari5200core_simplesdram.vhd)" = 6 ]
cp a52_sys.vhd gowin/a52_sys.vhd
python3 ../tools/strip_defaults.py gowin/*.vhd gowin/*.vhdl
rm gowin/a52_sys.vhd
