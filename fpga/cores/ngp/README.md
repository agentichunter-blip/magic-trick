# Neo Geo Pocket core

A Neo Geo Pocket and Neo Geo Pocket Color for the Chromatic, built from [NGPC_MiSTer](https://github.com/MiSTer-devel/NGPC_MiSTer) by Jamie Blanks (revision in `vendor/NGPC_MiSTer/REVISION`) on the Lynx core's board shell, with its own small CPU. FPGA version `50.7`, status identity `'P'`.

## Layout

| Path | What |
|---|---|
| `vendor/NGPC_MiSTer/` | the upstream files the build uses, unchanged, with their license |
| `generated/` | made by `tools/generate.sh`: the CPU's microcode, and the three upstream files that are changed (each starts with a notice) |
| `ngp-rtl/engine.sv`, `cpu.sv` | the small TLCS-900/H CPU: a microcoded engine on NGPC_MiSTer's bus unit |
| `ngp-rtl/ngpc_board.sv` | the console without its memories, and the launcher |
| `ngp-rtl/ngpc_mem.sv` | BIOS, cartridge flash and the launch block in the shell's PSRAM |
| `ngp-rtl/ngpc_video_bridge.sv` | console rows to the panel; the panel driver's line store holds 38.4 rows |
| `ngp-rtl/ngpc_clocks.sv`, `ngpc_pll.v`, `ngpc_ram.v`, `defs.v` | console clock (49.133 MHz), block RAM, build switches |
| `emu_system_top.v`, `src/`, `board-rtl/` | board shell, from the Lynx core |
| `tools/microcode.py` | the microcode's source; reads `vendor/NGPC_MiSTer/rtl/t900/tables` |
| `tools/patch_console.py` | the changes to the three upstream files |

## Building

From this directory, with Gowin EDA V1.9.12.04: `gw_sh build.tcl`. The image is `impl/pnr/magic_trick_ngp.bin`. Nothing outside this repository is read. Run `tools/generate.sh` (Python 3) after changing the microcode or the patches.

## BIOS, saves and limits

The MCU loads the player's own color BIOS from the SD card (`CHROMAGIC/BIOS`), or from a game cart that carries it; none is included. Games save by rewriting their cartridge flash; the MCU keeps the changed parts in `<game>.SAV`. There are no save states, no USB and no link cable. Games on a cart are put in PSRAM by the Game Boy core, which can read the cartridge, before the switch to this one.

## License

NGPC_MiSTer ships the text of the GPL version 2 (`vendor/NGPC_MiSTer/LICENSE.md`) and states no version in its files. TV80 is MIT. The board shell and this project's own files are GPL version 3. See [CREDITS.md](../../../CREDITS.md) and [NOTICE](../../../NOTICE).
