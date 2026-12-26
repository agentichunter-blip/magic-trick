# Mini core: Atari 2600, Arduboy, CHIP-8

Three small systems in one FPGA image, one running at a time (the MCU's info block picks it). FPGA version `50.5`, status identity `'M'`. Built on the Lynx core's board shell and state engine.

| System | Source | Files |
|---|---|---|
| Atari 2600 | [Atari2600_MiSTer](https://github.com/MiSTer-devel/Atari2600_MiSTer) (GPL-3.0, revision in `vendor/Atari2600_MiSTer/REVISION`) | `.a26` |
| Arduboy | ATmega32u4 from [Arduboy_MiSTer](https://github.com/MiSTer-devel/Arduboy_MiSTer) (GPL-2.0-or-later `rtl/avr` files, revision and what was copied in `vendor/Arduboy_MiSTer/REVISION`); board, display and noise written for this core | `.hex` (`.arduboy` packages are unpacked by the installer) |
| CHIP-8 / SUPER-CHIP | written for this core (`c8-rtl/c8_sys.v`) | `.ch8` |

## Layout

| Path | What |
|---|---|
| `vendor/` | upstream sources, unchanged |
| `a26-rtl/`, `ab-rtl/`, `c8-rtl/` | each system as built, with a top (`a26_sys.vhd`, `ab_sys.v`, `c8_sys.v`) that has one clock and no clock enables |
| `sv-rtl/`, `syn/sv/`, `vendor/console-supervision/` | the Watara Supervision, which the Arduboy replaced (not built) |
| `syn/<system>/syn.tcl` | Gowin synthesis of one system on its own |
| `tools/scanify.py` | scan insertion on that netlist: every flip-flop gets a clock enable and joins a scan chain, every block RAM gets a port the save-state engine can use (`generated/<system>_sys_ss.v`) |
| `tools/build_netlists.sh` | synthesis + scan insertion + `generated/mini_ss_table.vh` for all three |
| `mini_board_core.sv` | info block and loader, clock enables, ROM fetches, video and audio front ends |
| `board-rtl/mini_ss_adapter.sv` | saves and loads a system through its scan chain and RAM ports |
| `board-rtl/mini_video_bridge.sv` | 160x144 panel framebuffer, per-system colours |
| `lynx_state_engine.sv` | the Lynx core's state engine (17 blocks of 1 KiB at ROM window 0x200000) |
| `tests/sim/` | Verilator: the real `emu_system_top` (`run.sh`), each scanned netlist on its own (`run_ss.sh`), CHIP-8 RTL against `tools/c8_ref.py` (`run_c8_all.py`) |

## Save states

Each system is synthesized alone and turned into a scanned netlist, so a save state is the whole machine: every register and every RAM, with no per-core save code. The image is a 64-bit word stream: header `MSS1`, system byte, version, length, then the chain bits, then each RAM. A load is refused unless the header matches the running system. Sizes: 2600 527 words, Arduboy 1048, CHIP-8 1287. The Arduboy's 32 KiB program flash is left out (`--not-in-state`): it is loaded from the game file again, so a state holds the CPU, RAM, EEPROM and SPM buffer.

## Clocking and timing

Everything runs on the board's 67.108864 MHz `xclk` with clock enables: the 2600 colour clock is 229090880/2^32 of `xclk` and the Arduboy's 16 MHz 15625/65536 of it. CHIP-8 ticks every clock (1,118,481 ticks per 60 Hz frame). The upstream cores were written for slow clocks, so their logic is deep. Two ticks are at least 4 clocks apart (2600 and Arduboy), and every path inside those systems is a multicycle path (`src/board/evt1_x2/mini_board.sdc`). The board reads system outputs only once they have settled, and changes system inputs only on a tick edge. A tick that needs a cartridge byte waits for the ROM cache and is made up afterwards, so the average rate stays exact. The Arduboy's data RAM is clocked on the falling edge upstream; here it runs on `xclk` with its own enable (`ss_cef`) 2 clocks after each tick, and its paths are 2-clock multicycle paths.

## Changes to the upstream cores

- **2600**: the internal tri-state data bus is replaced by explicit muxes (A6507, A6532, TIA, A2601Core, A2601top). `T65.vhd`'s `Rdy` port loses its `:= '1'` default: Gowin synthesis gives a connected input port with a default the default value, which removed WSYNC.
- **Arduboy** (`ab-rtl/`, each change marked `Magic Trick:`): one clock (Timer 4's PLL clock and the `lpm_mux` prescalers become clock enables and plain muxes); the data RAM is two Gowin DPB blocks with a reset clear (`ab_ram.v`); flash, RAM and EEPROM are write-through (the GW5A refuses read-before-write); the Altera-copyrighted `ring_counter.v` and `unstable_counters.v` are replaced by `ab_noise.v` (ADC noise from the board). `ab_oled.v` follows the SSD1306 commands on the SPI pins and reports each display byte, so there is no display RAM.
- **CHIP-8**: memories are write-through modules (Gowin rejects read-before-write); FX33's divides take two register stages.

## Screen

- 2600: 160 pixels; the 192 lines after VBLANK become 144 rows, three for every four lines: the third row of each group shows its third line, and each pixel of the fourth line where the third only repeats the second (so one-line details such as score digits keep all their rows).
- Arduboy: the 128x64 display scaled by 5/4 to 160x80 (panel rows 32-111, black above and below) with the CHIP-8 scaler, from a copy of the display RAM kept by the board core; the bridge sends the panel its own 60 Hz frames whatever the game's frame rate. Invert, display off and all-on follow the display's commands.
- CHIP-8: the 128x64 framebuffer (64x32 doubled in low-res mode) scaled by 5/4 to 160x80 with coverage mixing, two colours from the info block.

## Controls

- 2600: D-pad = joystick, A or B = fire, Start = Reset, Select = Game Select. Difficulty and colour switches come from the options file (`mcu/main/mini_rom.h`).
- Arduboy: D-pad, A, B as on the Arduboy.
- CHIP-8: each Chromatic button maps to a CHIP-8 key from the options file or the defaults.

## Flash slot and switching

Slot `0x270000`, next boot `0x330000` (Lynx). Core switching uses the cycle GB -> GG -> NES -> mini -> Lynx -> GB.

| Core | Slot | Image |
|---|---|---|
| GB/GBC | `0x000000` (0xF0000) | uncompressed |
| Game Gear | `0x0F0000` (0xC0000) | compressed |
| NES | `0x1B0000` (0xC0000) | compressed |
| mini | `0x270000` (0xC0000) | compressed |
| Lynx | `0x330000` (0xC0000) | compressed |

Slot 0 stays uncompressed: with a compressed core there, JTAG writes to the other slots fail (erase timeouts and bad verifies; 13 attempts in a row on hardware, against first-try success with ChroMagic in slot 0). `fpga/tools/set_next_boot.py` changes an image's next-boot address without a rebuild (a rebuild gives the same bytes).

## Building

`tools/build_netlists.sh` after changing a system's RTL, then `gw_sh build.tcl` from this directory (Gowin EDA V1.9.12.04). Simulation: `tests/sim/run.sh GAME OUTDIR` (Verilator 5 from OSS CAD Suite).
