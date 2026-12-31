# PICO-8 core (FPGA version 50.8)

P8_MiSTer 1.3 (one-retro; RTL under the MIT licence, `LICENSE-MIT`), cut down to the Chromatic's FPGA and 8 MiB of memory,
in the Atari Lynx core's board shell. It runs PICO-8 games compiled on a computer (`.p8c`) with the core's own BIOS
(P8_MiSTer's `boot.rom`, Apache-2.0), which goes on the SD card as `CHROMAGIC/BIOS/pico8.rom`.

- `p8-rtl/`: the core. `p8_pager.sv` maps its 32 MiB onto the PSRAM in 16 KiB pages; `p8_ext.sv` keeps part of PICO-8's
  own 64 KiB there too. Smaller caches; sound at half level, with less bass on the speaker (`p8_audio_out.sv`); no curves, no scaled-sprite unit.
- `p8_board.sv`, `p8_panel.sv`: the core on the board; the core's scan runs at the panel's pace, so the 128x128 picture goes
  out in the middle of 160x144 without another frame buffer: 1:1, or 144x144 with every 8th column and row twice when the
  menu's SCREEN FIT is on STRETCH (settings bit 15, shared with Lynx and Master System).
- `emu_system_top.v`, `src/`: the shell. A = O, B = X, Start = PICO-8's pause menu. No USB.
- `p8-rtl/p8_save.sv`: the game's own save (cartdata): one 512-byte block, loaded with the game and read by the MCU whenever the
  game has written it (`.SAV` next to the game, P8_MiSTer's format). One id per game; a second id is not kept.
- Save states: the BIOS makes and reads the whole state itself (P8_MiSTer's SS_* registers), 1-6 MB depending on the game.
  `p8_save.sv` passes it on in blocks of 1 KiB through the other half of its RAM and the BIOS waits for each, so the game stands
  still meanwhile and no memory is needed. MCU: `Pico8State*` in `virtual_cart.c`; a block for loading goes to `0xFC00`.
  The BIOS refuses a state of another game or another BIOS version.
- Memory at a start (written by `mcu/main/virtual_cart.c`, format in `mcu/main/pico8_rom.h`): BIOS at `0x20000`, game at
  `0x1C8000`, the save (512 bytes, or zeros) at `0xFC00`, `"P8M1"` and the game's size at `0xFFF0`.

Build: `gw_sh build.tcl` (Gowin V1.9.12.04). 86% of the logic, all 56 block RAMs.

Tests (`tests/`):
- `sim/build.sh`, then `sim/obj/sim BIOS GAME.p8c SECONDS OUT [play] [SECOND.p8c]`: the board module in Verilator with the
  memory controller's cycle rules and the shell's frame buffer; writes the panel picture; stops the first game and starts
  the second. `STOPS=n` adds n random stops first; `EACH=1 STOPS=n` aims them at each pager state in turn, late enough that
  a dead restart shows (no BIOS line, "never started"). `SSAT=S SLAT=S` save and load a state; `cmp.py OUT S S` compares the
  pictures after the load with those after the save.
- Stopping: the caches finish their transaction after `reset`, so the pager must keep serving them until `quiet`
  (`p8_board.sv`); resetting it with the core made the next game hang now and then.
- `psram/run.sh`: the pager on the real VHDL memory controller (ghdl) with a memory-chip model on its pins.
