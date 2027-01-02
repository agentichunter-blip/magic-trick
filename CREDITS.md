# Credits and source provenance

Magic Trick is a modification of existing work. The neutral name used for this repository's import commit identifies the packaging of this source snapshot; it does not claim authorship of the upstream code.

## ChroMagic and Chromatic

- **CursedToast** — creator of [ChroMagic](https://github.com/cursedtoast2/ChroMagic), the firmware this mod builds on. The starting point is ChroMagic 1.0.1, commit [`e611a1e`](https://github.com/cursedtoast2/ChroMagic/commit/e611a1ef36eb9aa93f706d836f5b0e46129d7137). Consult that repository for the original development history and contributor attribution.
- **ModRetro** — original Chromatic firmware and FPGA design on which ChroMagic is based.
- **CursedToast** — also creator of [ChroMagician](https://github.com/cursedtoast2/ChroMagician). The Magic Trick installer bundles ChroMagician 1.0.3's programmer tools on Windows and Linux, and installs the unmodified ChroMagic 1.0.1 FPGA image downloaded from the ChroMagic releases.
- **Magic Trick (this repository)** — artwork and gameplay-preview browsing, Recent folders, last-game startup, the Game Genie selector/compiler, related navigation/loading UI, media conversion tools, the desktop installer, the project website, and associated fixes/tests described in the README. The multi-system firmware adds Game Gear, Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8, Neo Geo Pocket and PICO-8 browsing and launching, the installer's core picker, automatic core switching, native save-state controls, Wi-Fi file transfers, the boot animation (made for this project and released with it under GPL-3.0), and the FPGA board integration in [`fpga/cores`](fpga/cores). It is an independent modification, not an official ChroMagic or ModRetro release.

## FPGA, emulation, and boot ROM work

The upstream acknowledgments in [NOTICE](NOTICE) are retained:

- [Gameboy_MiSTer contributors](https://github.com/MiSTer-devel/Gameboy_MiSTer), whose core is included in the FPGA source.
- [Gameboy for MiST contributors](https://github.com/mist-devel/gameboy), from which the MiSTer core was ported.
- [SameBoy contributors](https://github.com/LIJI32/SameBoy/), whose boot ROM sources were adapted upstream; their MIT notices remain in the relevant source files.
- **rayjt9**, credited upstream for boot ROM palette improvements.
- **kathoc**'s [brickboy-dmg-fpgacore](https://github.com/kathoc/brickboy-dmg-fpgacore) (GPL-3.0-or-later), a core that models the original Game Boy's screen: the 1989 look's lightest shade uses a value it measured on a real unit, DEAD LINES follows its findings on how worn screens fail, CROSSTALK follows its model of the shadow below dark areas and its strength, and GRAIN follows the pattern and strength of its paper-like reflector sheet (the small table of patches in `vid_system_top.v` is sampled from that model). The code for all four was written for this project.
- GB SCREEN's POCKET look: its four shades are the values the author of [BGB](https://bgb.bircd.org/reality/) measured on a Game Boy Pocket under calibrated light.
- DEAD LINES patterns: which lines are dead was measured from photos of worn Game Boys in a [screen repair log](https://website-e0c.pages.dev/posts/dmg-gameboy-screen-repair), [Valoroso's repair guide](https://www.valoroso.it/en/riparazione-righe-monitor-gameboy/) and an [iFixit question](https://www.ifixit.com/Answers/View/777126/Around+6+rows+of+dead+pixels+on+only+the+left+side), among others. No photo is included.
- **GOWIN Semiconductor**, acknowledged in the upstream FPGA notices.
- **Jakub Cabal**, whose [UART](https://github.com/jakubcabal/uart-for-fpga) is in the Chromatic FPGA design (MIT, notice in [NOTICE](NOTICE)).

## Game Gear core and save states (`fpga/cores`)

- [SMS_MiSTer](https://github.com/MiSTer-devel/SMS_MiSTer) contributors, revision `66f16d5c656fd8906d62570da4d258875bcee684`, a MiSTer port of Ben's Papilio SMS core. It provides the Game Gear VDP, I/O, mappers and system logic. Upstream has no license file and most of its VHDL files carry no license header. It is included with credit, and its authors can ask for it to be removed.
- **T80** Z80 CPU: Daniel Wallner (2001–2002), with later work by MikeJ, TobiFlex, Sean Riddle and Sorgelig. BSD-style license; the notice required for synthesized forms is reproduced in [NOTICE](NOTICE).
- **[jt89](https://github.com/jotego/jt89)** SN76489 sound chip by Jose Tejada (jotego), GPL-3.0-or-later.
- `AudioMix.vhd` by Alastair M. Robinson. `MC8123.v` by blackwine. `SEGASYS1_PRGDEC.v` and `parts.v` by MiSTer-X. These are SMS_MiSTer files, included unchanged.
- Game Genie `CODES` engine by **Kitrinx**, also used by the Game Boy core.
- Native Game Boy save states build on the save-state engine from [Gameboy_MiSTer](https://github.com/MiSTer-devel/Gameboy_MiSTer) (`gb_savestates.vhd` and related files).
## NES core (`fpga/cores/nes`)

- [NES_MiSTer](https://github.com/MiSTer-devel/NES_MiSTer) contributors, revision `cf7fe6c394b9568896b903c62b38aa4ee58491f2` (recorded in `fpga/cores/nes/core/REVISION`), GPL-3.0 (license in `fpga/cores/nes/core/LICENSE`). It is based on [FPGANES](https://github.com/strigeus/fpganes) by Ludvig Strigeus, with later work by Sorgelig and others named in the source headers. It provides the NES CPU, PPU, APU, mappers and save-state logic. `fpga/cores/nes/core/tools/gen_rtl.py` generates the adapted sources in `rtl/gen/` from that revision; the Chromatic changes are listed in [fpga/cores/nes/core/README.md](fpga/cores/nes/core/README.md).
- **T65** 6502 CPU: Daniel Wallner, Mike Johnson, Wolfgang Scherr and Morten Leikvoll (2002–2015), via NES_MiSTer. BSD-style license; the notice required for synthesized forms is reproduced in [NOTICE](NOTICE).
- Master System games run on the Game Gear core, using SMS_MiSTer's Master System mode. SG-1000 games run in the same mode, on the TMS9918 video modes that SMS_MiSTer's VDP already has; the TMS9918 palette was added for this project.

## Atari Lynx core (`fpga/cores/lynx`)

- [AtariLynx_MiSTer](https://github.com/MiSTer-devel/AtariLynx_MiSTer) contributors, revision `3708e457e413aa7a33f8bec8fcd79eba45ce4702`, GPL-2.0 (license in `fpga/cores/lynx/vendor/AtariLynx_MiSTer/LICENSE`). It provides the Lynx CPU, Mikey, Suzy, cartridge and save-state logic; the Chromatic changes are listed in [fpga/cores/lynx/README.md](fpga/cores/lynx/README.md).
- The MCU starts `.lnx` games without the Lynx boot ROM by decrypting the cartridge loader itself (`mcu/main/lynx_hle.c`, written for this project and checked against the cc65 project's Lynx boot loader). No Atari boot ROM is included.

## Mini core: Atari 2600, Arduboy, CHIP-8 (`fpga/cores/mini`)

- [Atari2600_MiSTer](https://github.com/MiSTer-devel/Atari2600_MiSTer) contributors, revision `59411dc51e6fa489688f4a921489c48a1777d7de`, GPL-3.0 (license in `fpga/cores/mini/vendor/Atari2600_MiSTer/LICENSE.txt`). It is a port of **A2601** by Retromaster (2006, 2010) and provides the 6507 system, TIA, RIOT and cartridge bank switching; its 6502 is **T65** (notice in [NOTICE](NOTICE)).
- The Arduboy's ATmega32u4 is **Iulian Gheorghiu**'s [atmega-xmega-soft-core](https://github.com/MorgothCreator/atmega-xmega-soft-core) (GPL-2.0-or-later), via **Dan O'Shea**'s [Arduboy_MiSTer](https://github.com/MiSTer-devel/Arduboy_MiSTer), revision `6e5b3a2d283c4e66cf7d0869afb63aa1af4482b2` (license in `fpga/cores/mini/vendor/Arduboy_MiSTer/LICENSE`; what was copied is listed in `vendor/Arduboy_MiSTer/REVISION`). The board, display and noise logic were written for this project.
- The CHIP-8 / SUPER-CHIP machine (`c8-rtl/c8_sys.v`) was written for this project.
- The board shell and save-state engine are the Lynx core's (above). The Chromatic changes are listed in [fpga/cores/mini/README.md](fpga/cores/mini/README.md).
- CHIP-8 game settings bundled with the installer: speeds, quirks and colours from the [CHIP-8 Archive](https://github.com/JohnEarnest/chip8Archive) by John Earnest and its authors (CC0 1.0), and controls and machine types from the [CHIP-8 database](https://github.com/chip-8/chip-8-database) (MIT, notice in [NOTICE](NOTICE)). No CHIP-8 programs are bundled.

## Atari core: Atari 7800, Atari 5200 (`fpga/cores/atari`)

- [Atari7800_MiSTer](https://github.com/MiSTer-devel/Atari7800_MiSTer) by **Jamie Blanks** and contributors, revision `7bd1fde6a0c17afcbff4c6a22536432bd16d7a29`, MIT (license in `fpga/cores/atari/vendor/Atari7800_MiSTer/LICENSE`). It provides the 7800's 6502 (SALLY), MARIA, TIA, RIOT, POKEY and cartridge logic, unchanged. Its SOUPER mapper (`souper.v`) is by **Osman Celimli** (zlib license, in the file header).
- The Atari 5200 is **Mark Watson**'s Atari 800 core (ANTIC, GTIA, POKEY, PIA and 6502), taken from [Atari800_MiSTer](https://github.com/MiSTer-devel/Atari800_MiSTer), revision `79a6da539103d2f056fe4008408f3d8bef6e5fcd` (`rtl/common/a8core`). **Its license is not GPL:** Mark Watson allows non-commercial use of these VHDL files, in source, binary and derived form; commercial use or sale needs his explicit permission (full notice in `fpga/cores/atari/vendor/Atari800_MiSTer/COPYRIGHT_NOTICE`). Three files in the same build are under the LGPL 2.1 or later instead: the cartridge and freezer logic (`cart_logic.vhd`, `freezer_logic.vhd`) by **Matthias Reichl** and `pbi_rom.vhdl` by **Wojciech Mostowski**, based on his work (licenses in the file headers). The Gowin build patches are scripts in `fpga/cores/atari/a52-rtl`.
- The 5200 BIOS built into the MCU firmware (`mcu/main/atari5200_bios.h`) is **AltirraOS** for the 5200 SuperSystem by **Avery Lee**, from Atari800_MiSTer's `altirra` folder, under an all-permissive license (notice in the file). No BIOS made by Atari is included.
- The board shell, picture scaling and save-state engine are the mini and Lynx cores' (above), with the Atari-specific board in `fpga/cores/atari/atari_board_core.sv`.

## Neo Geo Pocket core (`fpga/cores/ngp`)

- [NGPC_MiSTer](https://github.com/MiSTer-devel/NGPC_MiSTer) by **Jamie Blanks**, revision `238299fd4c128406d506daa787e5b6abf92915ad`. Its license file is the GPL version 2 (`fpga/cores/ngp/vendor/NGPC_MiSTer/LICENSE.md`); no file states "version 2 only" or "or later". It provides the K2 chip, video, sound, cartridge flash, the CPU's bus unit and the opcode tables. The files used are included unchanged in `vendor/`; the three changed ones are in `generated/`, each with a notice at the top.
- **TV80** Z80 CPU by **Guy Hutchison** (MIT, notice in [NOTICE](NOTICE)), based on T80 by Daniel Wallner, via NGPC_MiSTer.
- The small TLCS-900/H CPU (`ngp-rtl/engine.sv`, `ngp-rtl/cpu.sv`, `tools/microcode.py`) was written for this project. Its microcode is generated from NGPC_MiSTer's opcode tables and it was checked against NGPC_MiSTer's CPU in simulation, so it counts as based on that project.
- The BIOS is not included: players use their own file.
- The board shell is the Lynx core's (above). See [fpga/cores/ngp/README.md](fpga/cores/ngp/README.md).

## PICO-8 core (`fpga/cores/pico8`)

- [P8_MiSTer](https://github.com/one-retro/P8_MiSTer) by **1Retro**, release 1.3 (revision `36145cbb89bafa47c05573ceef8cd1a5a2e21bb3`), MIT for the files used (license in `fpga/cores/pico8/LICENSE-MIT`, Copyright (c) 2026 Hans Larsen). It provides the RISC-V CPU, blitter, audio, video and caches. For the Chromatic they were cut down and changed, and the memory pager, save, panel and audio-output parts (`p8_pager.sv`, `p8_ext.sv`, `p8_save.sv`, `p8_panel.sv`, `p8_audio_out.sv`) were written for this project. None of the MiSTer framework it ships with is used.
- 1Retro's **BIOS** (`boot.rom`, Apache License 2.0) and **converter** (`p8c`) make PICO-8 games run. Neither is included here or in the installer: the installer downloads them from 1Retro's release page when you add a PICO-8 game.
- The board shell is the Lynx core's (above). See [fpga/cores/pico8/README.md](fpga/cores/pico8/README.md).
- [PICO-8](https://www.lexaloffle.com/pico-8.php) is made by Lexaloffle Games, who aren't involved in this project. No games are included.

- **GHDL** and **Yosys** generated the Verilog netlists from the VHDL sources. The tools are not included; see [fpga/cores/README.md](fpga/cores/README.md).

Additional authors are identified in the source headers. Those notices are preserved; this list is not a replacement for them or an exhaustive list of contributors.

## Dependencies and visual assets

- **Espressif ESP-IDF** and **LVGL** provide the firmware framework and UI library. Build dependencies retain their own licenses and notices.
- The desktop installer bundles **[esptool](https://github.com/espressif/esptool)** (Espressif), **[openFPGALoader](https://github.com/trabucayre/openFPGALoader)** (Gwenhael Goavec-Merou and contributors), **[libusb](https://libusb.info/)**, **Python** and **PyInstaller** output. Their licenses ship in the installer's `programmer/licenses` folder; corresponding sources are linked from each release.
- **Unscii** by viznut (public domain): the pixel font in the installer window (`installer/assets/unscii-8.ttf`).
- The system picker names Game Boy, Game Boy Color, Game Gear, Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8, Neo Geo Pocket and PICO-8 in plain text; neither it nor the boot animation includes Nintendo, Sega, Atari, Arduboy, SNK or PICO-8 logo artwork. Those trademarks remain their owners'.
- The installer's SD card library downloads box art on request from [chipster6502's MiSTer artwork pack](https://github.com/chipster6502/MiSTer_artwork_pack) databases (including its Atari 2600 catalogue), and pictures for Arduboy games from [Erwin's Arduboy Collection](https://github.com/eried/ArduboyCollection) by Erwin Ried and its contributors (BSD-3-Clause, notice in [NOTICE](NOTICE)); only a list matching games to pictures is bundled, no artwork. It converts gameplay clips with **FFmpeg**, bundled from imageio-ffmpeg (see [NOTICE](NOTICE)).
- The Wi-Fi transfer page's pairing words come from the [EFF short wordlist](https://www.eff.org/files/2016/09/08/eff_short_wordlist_1.txt) (CC BY 4.0, Electronic Frontier Foundation). The Wi-Fi server uses ESP-IDF's HTTP server and cJSON (MIT).
- **libretro-database contributors** provide the optional external cheat database used by the pack compiler. See [cheat preparation and attribution](docs/cheats.md). No database or generated cheat pack is bundled.
- No third-party cover or gameplay-video pack is included in this repository.

## Licenses and provenance

See [mcu/LICENSE](mcu/LICENSE), [fpga/LICENSE](fpga/LICENSE), and individual source notices. This mod does not replace upstream license terms or remove upstream attribution.

[SOURCE_SNAPSHOT.json](SOURCE_SNAPSHOT.json) records the upstream component revisions. This repository starts with a clean source import rather than reproducing the upstream Git history; the original ChroMagic repository linked above remains the reference for that history.
