<p align="center">
  <img src="website/magic-trick/press/magic-trick-wordmark-1128x776.png" alt="Magic Trick" width="420">
</p>

<h3 align="center">Your Chromatic. More Magical.</h3>

<p align="center">
  <a href="https://ryansag.com/magic-trick/">Website</a> ·
  <a href="https://github.com/agentichunter-blip/magic-trick/releases/tag/v1.0.0-beta.52">Download</a> ·
  <a href="https://x.com/ryansagdotcom">X</a> ·
  <a href="https://www.youtube.com/@RyanSag">YouTube</a> ·
  <a href="https://ko-fi.com/ryansag">Support my work</a>
</p>

# Magic Trick

**Magic Trick** is a free, open-source game library mod for the ModRetro Chromatic, built on [CursedToast's ChroMagic](https://github.com/cursedtoast2/ChroMagic). It plays Game Boy, Game Boy Color, Game Gear, Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8, Neo Geo Pocket and PICO-8 games from the SD card, or most of them from a rewritable Game Boy cart with no SD card at all, and switches FPGA cores automatically. It turns the file list into a game library with cover art, looping gameplay previews, Game Genie cheats, a Recent folder and last-game startup, and adds native save states, Wi-Fi file transfers and a boot animation.

> **Standing on the shoulders of ChroMagic.** Magic Trick wouldn't exist without CursedToast's ChroMagic and ChroMagician, ModRetro's decision to open-source the Chromatic firmware and FPGA design, and the MiSTer Game Boy and SMS cores. Full credits are [below](#credits-and-licenses) and in [CREDITS.md](CREDITS.md).

**Version:** Magic Trick **1.0 beta**: MCU `v1.0.0-beta.34`, FPGA `50.1` (Game Boy / Game Boy Color), `50.2` (Game Gear and Master System), `50.3` (Atari Lynx), `50.4` (NES), `50.5` (Atari 2600, Arduboy and CHIP-8), `50.6` (Atari 7800 and Atari 5200), `50.7` (Neo Geo Pocket and Neo Geo Pocket Color) and `50.8` (PICO-8). Status reports "Magic Trick 1.0 beta".

This is an independent community project with no guaranteed support or release schedule. It isn't affiliated with ModRetro, Nintendo, Sega, Atari, SNK or Lexaloffle Games. No game ROMs, personal saves, cover packs or gameplay video packs are included. Supply your own games and media.

## Features

- **Fifteen systems:** Game Boy, Game Boy Color, Game Gear (with sound), Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8, Neo Geo Pocket, Neo Geo Pocket Color and PICO-8 on eight FPGA cores (Master System and SG-1000 games run on the Game Gear core; Atari 2600, Arduboy and CHIP-8 share the mini core; Atari 7800 and Atari 5200 share the Atari core; both Neo Geo Pockets share one). Opening a game for another system loads the right core automatically.
- **Pick your cores:** the Chromatic's FPGA flash has room for five cores. Game Boy / Game Boy Color is always one of them, and the installer picks the other four (**CORES: … CHANGE** on its INSTALL / UPDATE tile) from Game Gear / Master System / SG-1000, NES, Atari 2600 / Arduboy / CHIP-8, Atari Lynx, Atari 7800 / 5200, Neo Geo Pocket and PICO-8. A new install gets every core except the Atari 7800 / 5200, Neo Geo Pocket and PICO-8 ones. Systems whose core you leave out are hidden on the Chromatic, and their games stay on the SD card. Changing the pick later rewrites only the slots that change. Game Gear buttons sit where they do on a Game Gear: B is button 1, A is button 2.
- **Atari Lynx** (`.lnx`, `.lyx`, `.o`) on a core adapted from MiSTer's: games start without a Lynx BIOS file, run at a steady 60 Hz (games that run faster are slowed to the screen's rate, without changing the sound), and have save states. Sideways games such as Centipede, Klax and Gauntlet: The Third Encounter turn upright on their own, with the D-pad turned to match. The **SCREEN FIT** setting shows the picture letterboxed or stretched to fill the screen. Wi-Fi Files and USB TRANSFERS aren't available while a Lynx game is loaded: play a Game Boy or Game Gear game first.
- **GB SCREEN** (Display tab, only there in original Game Boy games) makes original Game Boy games look as they did on an old screen. **1989** is the first Game Boy: a yellow-green screen, dark blue-green instead of black, and a short trail behind things that move. **POCKET** is the grayer Game Boy Pocket. Press **Menu+A+B** during a game to turn the last one you used on or off. (1.0.0-beta.49 called this 1989 MODE and had only the first.) With **CROSSTALK** (on unless you turn it off, listed under GB SCREEN while a look is on) dark areas leave a faint shadow below them, as on the old screens. **GRAIN** (also on unless you turn it off) makes light areas very slightly uneven, like the paper-like layer behind those screens. Your own palette and frame blending settings come back when it's off. Game Boy Color games don't change. The colors are based on photos and video of real Game Boys; the two middle shades and the length of the trail are partly our judgment (the trail is a little shorter than on a real Game Boy, so that moving things stay readable), and the strength of the crosstalk and the grain follows brickboy-dmg-fpgacore.
- **Frame blending** (Display → **FRAME BLEND**) for Game Boy and Game Boy Color: LIGHT is the earlier ON setting; STRONG makes things that blink every other frame, such as shadows and see-through sprites, look steady; TRAILS fades moving things out over a few frames. On the other systems STRONG and TRAILS look like LIGHT.
- **DEAD LINES** (Home tab, off by default), for fun: lines of an original Game Boy game's picture go missing, as on a worn-out Game Boy. Pick how many (FEW, SOME, MANY). **LINE PATTERN** then appears under it, with five patterns to choose from. The lines change in the game behind the menu as you choose. Four of the patterns follow photos of real worn Game Boys. Your screen isn't affected.
- **Game Gear picture:** games fill the screen. To see them in the shape of a real Game Gear's wider screen, set Display → **GG SCREEN** to 4:3 (it's only there in Game Gear games): the picture is then 160x120, with black bars above and below.
- **Master System** (`.sms`) on the Game Gear core in Master System mode: the 256x192 picture is scaled to the screen (letterboxed, or stretched with the **SCREEN FIT** setting), with save states and in-game saves. Start is the Pause button.
- **SG-1000** (`.sg`) on the Game Gear core in Master System mode, with the SG-1000's own colours, save states and the Master System's scaled picture. In a simulated run of all 203 SG-1000 games, Champion Ice Hockey, Hyper Sports and the Taiwanese Magical Kid Wiz showed nothing, and Terebi Oekaki needs its drawing tablet.
- **Atari 2600** (`.a26`) on the mini core, adapted from MiSTer's, with save states. The 192 lines of a 2600 picture are fitted to the 144-line screen, three rows for every four lines, keeping one-line details such as score digits. The D-pad is the joystick, A or B fire, Start is Reset and Select is Game Select. Bank switching is picked from the game file (every No-Intro dump was checked in simulation). Supercharger tape games are refused, and games for paddles, keypads or driving controllers can't be played.
- **Arduboy** (`.hex`, or `.arduboy` packages, which the installer unpacks) on the mini core: MiSTer's ATmega32U4 at full speed, the 128x64 screen scaled to 160x80, with save states. Arduboy FX games, which need the FX's extra memory chip, don't run. In a simulated run of 531 Arduboy games, a few non-FX games (such as 1nvader v1.1, Orbs and Tronduboy) never drew a picture. **A game's own saves (high scores, progress) are kept** on the SD card as `<game>.SAV` (the Arduboy's 1 KB EEPROM): written within 5 seconds of a change and when you leave the game, and put back when it starts, so the game starts twice in a split second. Loading a save state keeps the save you had before as `<game>.SAV.before-load-0001.sav`.
- **CHIP-8 and SUPER-CHIP** (`.ch8`) on the mini core, with save states. Each Chromatic button stands for a key of the 16-key keypad. The installer writes the speed, quirks and buttons for the CHIP-8 Archive's games and for 32 classic games next to each game as `<game>.ch8.cfg`. A SUPER-CHIP game that exits (such as Ant after you die) starts again.
- **Mini core settings:** a text file next to the game named like it plus `.cfg` (`Pong.ch8.cfg`, `Combat.a26.cfg`) sets, one per line: `keys=5879 64--` (CHIP-8 keys for Up Down Left Right A B Select Start, `-` for none), `platform=chip8` or `schip`, `ipf=15` (instructions per frame), `quirks=shift,loadstore,jump,logic,clip,vblank` (or `none`), `colors=#000000,#FFFFFF` (CHIP-8 background and foreground, Arduboy pixels off and on), and for the 2600 `pal=1`, `bw=1`, `left=A`, `right=A` (TV type and console switches) and `scheme=F8SC` (bank switching).
- **Atari 7800** (`.a78`, with or without the 128-byte A78 header) on the Atari core, adapted from MiSTer's, with save states. The D-pad is the joystick and A and B are the two buttons. Start is the console's Reset switch, Select its Select switch and Select+A its Pause switch. A game with an A78 header gets its board, POKEY sound chip and TV type from the header. A headerless game (as No-Intro lists them) runs by its size, up to 48 KB as a plain cartridge and larger as a SuperGame cartridge, and runs as PAL when its file name has a European region tag.
- **Atari 5200** (`.a52`) on the Atari core, adapted from MiSTer's Atari 800 core, with save states. No BIOS file is needed: the free AltirraOS 5200 BIOS is built into the firmware. The D-pad moves the analogue stick to its edges, A and B are the top and bottom fire buttons, Start is Start and Select pressed alone is Pause. Hold Select for the keypad: Up, Right, Down and Left are 1 to 4, A is `*`, B is `#` and Start is Reset. Games that need other keypad keys, or a trackball, can't be fully played. 16 KB games come in two layouts, picked from the game's own code; a `(one chip)` or `(two chip)` tag in the file name overrides it. Only controller 1 is connected.
- **Neo Geo Pocket and Neo Geo Pocket Color** (`.ngp`, `.ngc`) on a seventh FPGA core, adapted from MiSTer's, with a small CPU made for this project (the original core is too big for this chip: its CPU takes about 15,000 logic cells, ours about 2,400). **You need your own color BIOS file** (64 KB): put it in `CHROMAGIC/BIOS` on the SD card, for example as `ngpcbios.rom`. The black-and-white console's BIOS isn't accepted. Black-and-white games run on the color console, as on the real one. The D-pad is the stick, A and B are A and B, and Start or Select is the Option button. The 152-line picture is fitted to the 144-line screen by turning every 19 lines into 18. **A game's own saves are kept** on the SD card as `<game>.SAV`: written about a second after the game saves and when you leave it. There are no save states, cheats or link cable. These games can also go on a [game cart](installer/README.md#game-carts), with your BIOS file next to them. Wi-Fi Files and USB TRANSFERS aren't available while one is loaded: play a Game Boy or Game Gear game first. Most of the library hasn't been tried yet.
- **PICO-8** on an eighth FPGA core, adapted from 1Retro's P8 core for MiSTer. **PICO-8 games (`.p8`, `.p8.png`) are converted first, on your computer:** add them with the installer's **SD card library**, which converts them and puts the finished games (`.p8c`) and the BIOS they need on the card. The converter and BIOS are 1Retro's; the installer downloads them from their release page the first time. A is O, B is X and Start opens PICO-8's pause menu. The 128x128 picture is shown 1:1 in the middle of the screen, or enlarged to 144x144 with **SCREEN FIT** on STRETCH. **A game's own save is kept** on the SD card as `<game>.SAV`, and there are save states (these need an SD card). Demanding games run slower than on a computer; in simulated runs of 36 games, the slowest managed about 24 frames a second. Games made of several carts, mouse and keyboard games and cheats don't work, only one save per game is kept, and on a game cart PICO-8 games need space (a 2 MB cart holds one small game) and an SD card for save states. Wi-Fi Files and USB TRANSFERS aren't available while one is loaded: play a Game Boy or Game Gear game first.
- **NES** (`.nes`, iNES and NES 2.0) on a core adapted from MiSTer's, with save states and battery saves (`<game>.SAV`). Supported boards: NROM, MMC1, UxROM, CNROM, MMC3, AxROM, MMC2, MMC4, VRC2/VRC4, Color Dreams, GxROM, Sunsoft FME-7, Codemasters, Action 53 and UNROM 512 (mappers 0-4, 7, 9-11, 21-23, 25, 28, 30, 66, 69, 71). UNROM 512 and Action 53 games get 8 KB of CHR RAM: a NES 2.0 header asking for more is refused, and UNROM 512 games that save to their own flash play but don't keep those saves. A game on any other board stops with NES MAPPER N NOT SUPPORTED YET. The 256x240 picture is scaled to 160x140. European (PAL) games run at 50 Hz with PAL timing, picked from the NES 2.0 or iNES header or, failing that, from European-only region tags in the file name. Games with graphics in CHR ROM on MMC3 or CNROM can run a fraction of a percent below 60 Hz. While an NES game is loaded the cartridge slot reads as empty (the core has no room for its cartridge logic): play a Game Boy game to back up or write a cart. Wi-Fi Files and USB TRANSFERS aren't available while an NES game is loaded either: play a Game Boy or Game Gear game first.
- **Native save states** for Game Boy, Game Boy Color, Game Gear, Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8 and PICO-8: three slots per game in System → Save States, plus Menu+Select to save and Menu+Start to load the slot you used last; a shortcut shows "State saved" or "State loaded", then returns to the game. Each slot is written to the SD card next to the game (`<game>.state`, `.state2`, `.state3`), so you can load it again after turning the Chromatic off. Game Boy games with MBC1, MBC3 (including the clock in Pokémon Gold, Silver and Crystal) or MBC5 are supported, as are Game Gear, Master System and NES games. PICO-8 states are 1 to 6 MB each, so they take a few seconds and need an SD card, and they only load in the PICO-8 version that made them. Loading a state keeps the in-game save you had before as `<game>.SAV.before-load-0001.sav`.
- **Custom Game Boy palettes:** put Analogue Pocket (`.pal`, the APGB format) or MiSTer (`.gbp`) palette files in `CHROMAGIC/PALETTES` on the SD card and up to 16 of them appear in the Palette tab after the built-in palettes, named after their files (read at power-on; Menu+Up/Down cycles through them too). Arrows under the list show that there's another page.
- **Color temperature** for Game Boy, Game Boy Color and Game Gear games, ported from ModRetro's stock firmware 4.6. In color games the **Color Temp** tab takes the Palette tab's place and goes from Neutral to Warm 5. Like ModRetro's, it warms only bright areas such as white text and title screens, so dark scenes barely change. **Menu+Up** warms and **Menu+Down** cools during play; in Game Boy games the same keys cycle the palette, as on stock firmware. Original Game Boy games have a level of their own, **Display → COLOR TEMP**, which works together with any palette and is off while GB SCREEN is on. Controls → hot keys lists every shortcut.
- **Support for revised Chromatic boards**, ported from ModRetro's FPGA 18.9–18.14: the firmware detects the board, configures the charger as ModRetro does (charge current, watchdog off, slower charging when a revised board's battery is cold), sequences cartridge power, and uses board-specific battery levels. Switched off on USB power, the Chromatic stays dark.
- **In-game saves for Game Gear:** battery and EEPROM saves are kept on the SD card as `<game>.SAV` and loaded before the game starts, including games with 32 KiB of cartridge RAM such as Shining Force – The Sword of Hajya.
- **Game carts:** the installer's **CARTRIDGE** section backs up a rewritable Game Boy cart (a ModRetro cart, most flash carts) and puts Game Gear, Master System, NES, Atari (2600, 5200, 7800 and Lynx), Neo Geo Pocket and Game Boy games on it, with box art. Neo Geo Pocket games also need your own color BIOS on the cart or the card. PICO-8 games fit too: one small game on a 2 MB cart, more on carts of 4 MB and up. The Chromatic lists them under **Games > Cartridge** and plays them **without an SD card**, keeping their saves and save states in its internal memory (on the card when one is in). The cart's own game can be swapped for a Game Boy or Game Boy Color game of your choice, so an original Game Boy plays it too (untested on original hardware so far); on the Chromatic it gets save states, and its save stays on the cart. REPLACE ROM swaps a game for another build and keeps its name, box art and (if you choose) its saves; BACKUP HISTORY keeps every cart backup and exports its save. See [Game carts](installer/README.md#game-carts).
- **Game library:** cover art followed by an optional silent, looping gameplay preview, a five-row selector when holding Up/Down, accelerated navigation and scrolling titles. To browse by name only, set Display → **GAME LIST** to LIST ONLY: the list stays up, A starts the game and no art is read. A folder with more than 600 games opens as letter ranges (such as 0-C, D-K, L-R, S-Z), so a full set can sit in one folder.
- **Cheats** for SD games: Game Genie for Game Boy, Game Boy Color, Game Gear and NES; GameShark / Action Replay for Game Boy and Game Boy Color (up to 8 codes at once); Action Replay for Game Gear. See [cheats](docs/cheats.md).
- **Recent games** and **last-game startup** (hold B at power-on to skip, or set System → **START-UP** to GAMES MENU). A physical cartridge boots once, after the boot animation.
- **Wi-Fi file transfers** to and from the SD card in a web browser. Files already on the card are skipped, so you can drop a whole folder again after an interruption.
- **SD card library** in the installer: puts each game in the folder for its system, keeps the subfolders you sorted your games into, downloads box art for them, converts your gameplay clips into previews and removes games you no longer want, over a card reader, Wi-Fi or USB.
- **USB file transfers** with [ChroMagician](https://github.com/cursedtoast2/ChroMagician) (Windows and Linux): turn on **USB TRANSFERS** in the menu, with Wi-Fi off. It's the same switch ChroMagician calls **C. MAGICIAN**. With the Magic Trick installer, USB copies about 50 KB/s, as fast as Wi-Fi; a card reader is fastest for a big library.
- **Boot animation** with the Magic Trick logo.
- Files beginning with `[BIOS]` are hidden without being deleted. Demo and Kiosk ROMs are filtered out.

ChroMagic's cartridge backup and save features remain available. The game library and on-device backups need an SD card, except for games on a cart (see [Game carts](installer/README.md#game-carts)).

## Install

Download **[Magic Trick Installer 1.0.0-beta.52](https://github.com/agentichunter-blip/magic-trick/releases/tag/v1.0.0-beta.52)** for Mac, Windows or Linux. Firmware is bundled, so no internet connection is needed (adding PICO-8 games needs one, once). It installs from stock 4.2/4.5/4.6, ChroMagic 1.0.1 or art-series firmware, updates an earlier 1.0 install, and can **uninstall** back to ChroMagic. It always makes and verifies a private MCU backup first. Read the [installer guide](installer/README.md) and the [recovery guide](docs/recovery.md) before you start. **Beta firmware, installed at your own risk.**

- **Updates take 5 to 20 minutes,** depending on how many FPGA cores change. An update from 1.0.0-beta.48 to 1.0.0-beta.51 writes the MCU firmware and the Game Boy core and takes about 10 minutes, and a few more for each core you add or swap under CORES. An update from 1.0.0-beta.44 to 1.0.0-beta.47 writes the MCU firmware and, if it is in your pick, the Game Gear core (4:3 picture, issue #25), which also rewrites the Game Boy core; it takes about 12 minutes, and a few more for each core you add or swap under CORES, such as Neo Geo Pocket or PICO-8. An update from 1.0.0-beta.43 to 1.0.0-beta.44 writes the MCU firmware and the Game Boy core (Wi-Fi without a cartridge, issue #23) and takes about 10 minutes. An update from 1.0.0-beta.42 to 1.0.0-beta.43 writes only the MCU firmware (Ballblazer and Commando sound on the 7800) and takes about 8 minutes, most of it the backup. An update from 1.0.0-beta.41 to 1.0.0-beta.42 writes the MCU firmware (Rampage and Double Dragon on the 7800) and, if it is in your pick, the Atari 7800 / 5200 core (Rampart and Pole Position II fixes) and takes about 12 minutes; from 1.0.0-beta.40 it also writes the Game Boy core. An update from 1.0.0-beta.40 to 1.0.0-beta.41 writes the Game Boy core (issue #23) and, if it is in your pick, the Atari 7800 / 5200 core (Moon Patrol fix), no MCU firmware, and takes about 10 minutes, most of it the backup. An update from 1.0.0-beta.38 or 1.0.0-beta.39 to 1.0.0-beta.40 writes the MCU firmware and the Game Boy core (two fixes for issue #16) and takes about 10 minutes, a few more for each core you add or swap under CORES. An update from 1.0.0-beta.38 to 1.0.0-beta.39 writes the mini core (Atari 2600 and save-state fixes) and the usual temporary swap of the Game Boy core, no MCU firmware, and takes about 10 minutes, most of it the backup. An update to 1.0.0-beta.38 or later from any earlier 1.0 writes the MCU firmware and all five FPGA cores (the cores moved to make room for the mini core) and takes about 15 minutes, about 6 of them for the backup (less when you choose the folder that holds your previous backup), and longer when FPGA writes need retries. An update from 1.0.0-beta.33 to 1.0.0-beta.36 writes only the MCU firmware and takes about 10 minutes, or about 3 when you choose the folder that holds your previous backup. An update from 1.0.0-beta.27 to 1.0.0-beta.32 writes the MCU firmware and the Game Boy, Game Gear and NES cores (no dimming on USB power) and takes about 20 minutes. An update from 1.0.0-beta.26 writes the MCU firmware and the Game Boy and Game Gear cores (GameShark / Action Replay) and takes about 20 minutes. An update from 1.0.0-beta.18 to 1.0.0-beta.23 writes the MCU firmware and the NES core (PAL support from 1.0.0-beta.21, UNROM 512 and Action 53 from 1.0.0-beta.24) and takes about 12 minutes. An update from 1.0.0-beta.17 writes only the MCU firmware and takes about 10 minutes. An update from 1.0.0-beta.13 to 1.0.0-beta.16 writes the MCU firmware, the Game Gear core (now with Master System) and the new NES core, and rewrites the Game Boy core along the way; it takes about 20 minutes. The NES core goes in the flash slot at `0x300000`. FPGA writes often need several attempts; the installer restarts the FPGA, retries and verifies every write on its own.
- **Going back:** ModRetro's updater and ChroMagician can't reflash the FPGA of a device running Magic Trick 1.0. Use **Uninstall** in the Magic Trick installer first. After that, ModRetro's updater works normally.
- **Beta:** hardware-tested on one Chromatic with the Mac app (install from stock 4.6 and ChroMagic, updates, uninstall, Restore backup, back to stock with ModRetro's updater, core switching, Atari Lynx, Atari 7800 and Atari 5200 games, Neo Geo Pocket Color with Sonic, PICO-8 with Celeste, the SD card library over a card reader, Wi-Fi and USB, and game carts on a ModRetro MR.TETRIS cart over USB and Wi-Fi). The Windows app (install, update, uninstall, Restore backup) and the Linux app (install, uninstall) were also tested on hardware.

### Build from source

- **MCU:** with ESP-IDF v5.3 activated, run `mcu/tools/build_wifi.sh`. It builds the app (`mcu_fw.bin`) for the Wi-Fi partition table in `mcu/partitions.wifi.csv` (application at `0x260000`) and runs the host tests. More in [docs/building.md](docs/building.md).
- **FPGA:** see [fpga/cores/README.md](fpga/cores/README.md). The cores rebuild from this repository with Gowin EDA V1.9.12.04.
- **Installing your own build:** the MCU app, the FPGA cores and the partition table have to go on together. Use the installer's code in [`installer/`](installer) as the reference sequence. Never run the multi-region `idf.py flash` command printed by the build: it would overwrite the bootloader.

## Cheats

Show an SD game’s preview in BACKUPS and press **Select** to open **CHEATS** (Game Genie, GameShark and Action Replay codes). If the selector is open, press **A** first to reveal the preview. Use Up/Down to browse,
**A** to toggle, and **B** to return. **Disable all** clears that game's options.
A gold lamp inside the green frame identifies available cheat packs. It uses the
lower-right black padding when available, or sits beside the title for wider
artwork and video. Media size stays unchanged. An outlined
lamp means options are available, and a filled lamp means options are selected
for the next launch. The cheat menu has a matching lamp-and-wordmark header.
Choices are remembered and take effect the next time the game starts, including
automatic startup. All options default off; the original ROM files are unchanged.

The installer's SD card library adds the cheat packs: **GET CHEATS** makes one for every game on the card
that has cheats in the [libretro cheat database](https://github.com/libretro/libretro-database), and
**ADD GAMES** does the same for each game it adds. Packs are made on your computer from your own ROMs;
the installer downloads only the cheat lists it needs. You can also build them yourself with the
preparation tool. Unsupported games show a clear no-cheats message; live toggling isn't supported.
See [coverage, installation and limitations](docs/cheats.md).

## Recent games

Inside GB and GBC, **Recent** appears above the alphabetical folders after you
successfully launch an SD game for that system. It keeps the last **20** games
per system, newest first, across power cycles. Replaying a game moves it to the
top without duplicates. Failed launches do not enter the history, and missing
files are skipped. History starts with games launched on art30 or later.

Recent uses the original game paths, so covers, video previews, cheats, saves,
and the B button's return navigation work as usual. It does not copy or move
SD files. History is stored in MCU settings, with no writes while browsing and
no repeated write when the newest game is launched again.

## Last-game startup

Cartridge detection runs as soon as the MCU transports are ready, before menu
setup and the startup delay. A detected cartridge is not probed again afterward.
The Game Boy core stays in reset from power-on until this check is done, and a
cartridge then stays held until the boot animation ends, so it starts exactly
once, after the animation (flash carts such as the EverDrive need a single
start).

After installing this build, launch a game from BACKUPS once to remember it.
On later startups, an inserted cartridge takes priority. With no cartridge, the
MCU checks live button state and loads the remembered SD game through the normal
loader. Hold **B while turning the device on** for five seconds, then release it
to open BACKUPS instead. To always open the games menu, set System →
**START-UP** to GAMES MENU (LAST GAME is the default).
Cartridge detection cross-checks two read-only header samples when the presence
flag is asserted, because this device also asserts it with an empty slot.
Opening the menu manually or enabling C. MAGICIAN also prevents automatic loading.

A missing card/game, an unreadable record, or failed cartridge detection
falls back to the menu once the buttons are released. If live button telemetry
is unavailable, automatic loading is cancelled; use the physical Menu button. Only a successful load replaces the remembered path;
selecting a game or a failed launch does not. The path is stored in MCU settings,
so it survives power-off and does not add files to the SD card. Replaying the same
game does not rewrite the record. First boot without a record opens BACKUPS.

This reopens the game with its normal saved progress; it is not an exact-position
save state. Existing save behavior is unchanged. The FPGA/core is unchanged.

## Controls

At the system picker, the systems (Game Boy, Game Boy Color, Game Gear, Master System, SG-1000, NES, Atari Lynx, Atari 2600, Atari 7800, Atari 5200, Arduboy, CHIP-8, Neo Geo Pocket, PICO-8; only those whose core is installed) and Cartridge are stacked rows (five show at a time; the list scrolls). The order is fixed, and after a power-on the list opens on the system of the last SD card game you played. Starting a game for a system on another FPGA core restarts the menu, which then opens in that game's folder, with the game selected. Up/Down moves between them and A opens one. Up at the first row or B returns focus to the tabs. Roots with additional entries use the normal folder list.

In a folder, tapping Up/Down selects the next cover directly. Holding for 350 milliseconds opens the five-row selector and starts repeating; continuing to hold accelerates scrolling. The selector stays open after release, and taps fine-tune the highlighted game. Press **A** to reveal that game’s cover/video preview, then **A** again to launch. **B** goes back. Videos start after the cover has been unobscured for 1.5 seconds. Missing clips leave the cover visible. Press **Select** from the preview to open cheats.

ROMs explicitly tagged **Demo** or **Kiosk** are excluded from browsing, Recent, and last-game startup. Full-game titles such as Demolition Man are unaffected.

## Development and testing

See [building and testing](docs/building.md), [media preparation](docs/media.md), and [validation status](docs/validation.md). Firmware source lives in `mcu/`; upstream FPGA source is retained in `fpga/`. Converter tools live in `mcu/tools/`.

When reporting an issue, include your MCU/FPGA versions, steps to reproduce, and whether it occurs with previews removed. Do not attach ROMs, saves, private flash dumps, or full personal library inventories.

## Credits and licenses

Magic Trick is a modification of other people's work, and they deserve the credit for most of what runs on your Chromatic:

- **[CursedToast](https://github.com/cursedtoast2)**: creator of [ChroMagic](https://github.com/cursedtoast2/ChroMagic), the firmware Magic Trick is built on, and [ChroMagician](https://github.com/cursedtoast2/ChroMagician), whose installer tooling the Magic Trick installer bundles on Windows and Linux. Magic Trick starts from ChroMagic 1.0.1 and installs the ChroMagic 1.0.1 FPGA image unchanged. Please support the original project.
- **[ModRetro](https://modretro.com/)**: the Chromatic hardware, plus the original firmware and FPGA design they released as open source under GPL-3.0.
- **[Gameboy_MiSTer](https://github.com/MiSTer-devel/Gameboy_MiSTer)** and **[Gameboy for MiST](https://github.com/mist-devel/gameboy)** contributors: the Game Boy core inside the FPGA design.
- **[SameBoy](https://github.com/LIJI32/SameBoy/)** contributors: boot ROM sources adapted upstream (MIT).
- **rayjt9**: boot ROM palette improvements, credited upstream.
- **[brickboy-dmg-fpgacore](https://github.com/kathoc/brickboy-dmg-fpgacore)** by kathoc: measurements of original Game Boy screens that helped set the 1989 look's colors, and findings on worn screens that DEAD LINES follows.
- **[Atari7800_MiSTer](https://github.com/MiSTer-devel/Atari7800_MiSTer)** by Jamie Blanks and contributors (MIT): the Atari 7800 in the Atari core.
- **Mark Watson** and the **[Atari800_MiSTer](https://github.com/MiSTer-devel/Atari800_MiSTer)** contributors: the Atari 5200 in the Atari core, built from Mark Watson's Atari 800 FPGA core. Its VHDL is free for non-commercial use only; commercial use needs his permission (see [CREDITS.md](CREDITS.md)).
- **[NGPC_MiSTer](https://github.com/MiSTer-devel/NGPC_MiSTer)** by Jamie Blanks (GPL): the Neo Geo Pocket core, apart from its CPU.
- **[P8_MiSTer](https://github.com/one-retro/P8_MiSTer)** by 1Retro (MIT): the PICO-8 core, and the BIOS and game converter the installer downloads.
- **Avery Lee**: AltirraOS, the free Atari 5200 BIOS built into the firmware.
- **[GOWIN Semiconductor](https://www.gowinsemi.com/en/)**: acknowledged in the upstream FPGA notices.
- **[Espressif ESP-IDF and esptool](https://github.com/espressif)**, **[LVGL](https://lvgl.io/)**, **[openFPGALoader](https://github.com/trabucayre/openFPGALoader)**, **[libusb](https://libusb.info/)**, **Python** and **PyInstaller**: firmware framework, UI library, and the flashing tools bundled in the installer.
- **[libretro-database](https://github.com/libretro/libretro-database)** contributors: the optional external cheat data used by the cheat pack compiler. No database or generated pack is bundled.
- **[FFmpeg](https://ffmpeg.org)** (GPL-2.0-or-later build, bundled through [imageio-ffmpeg](https://github.com/imageio/imageio-ffmpeg)): converts gameplay clips in the installer's SD card library. See [NOTICE](NOTICE) for its source.
- **[ScreenScraper](https://www.screenscraper.fr)** contributors and **[chipster6502](https://github.com/chipster6502/MiSTer_artwork_pack)**: the box art the installer's SD card library downloads, collected and matched in the MiSTer Artwork Pack. No artwork is bundled.

Additional authors are named in the source file headers; those notices are preserved. See [CREDITS.md](CREDITS.md) for source provenance and exactly what Magic Trick adds. The repository's neutral commit author does not claim authorship of upstream work.

Magic Trick is released under the **GNU GPL v3.0**, the same license as the upstream firmware and FPGA design: see [LICENSE](LICENSE), [mcu/LICENSE](mcu/LICENSE), [fpga/LICENSE](fpga/LICENSE) and [NOTICE](NOTICE). Bundled tools keep their own licenses, and the Atari core's 5200 part keeps Mark Watson's non-commercial license (see [CREDITS.md](CREDITS.md)). The Atari Lynx, Arduboy and Neo Geo Pocket parts come from projects that ship the GPL version 2 text, which the installer packages include as `LICENSE-GPL-2.0.txt`. `SOURCE_SNAPSHOT.json` records upstream component snapshots; the base ChroMagic commit is `e611a1ef36eb9aa93f706d836f5b0e46129d7137`.

Game Boy and Game Boy Color are trademarks of Nintendo. NES is a trademark of Nintendo. Game Gear and Master System are trademarks of Sega. Atari and Lynx are trademarks of Atari. Neo Geo Pocket is a trademark of SNK. PICO-8 is a trademark of Lexaloffle Games. Chromatic is a trademark of ModRetro. Magic Trick is not affiliated with or endorsed by any of them. If you enjoy PICO-8 games, consider [buying PICO-8](https://www.lexaloffle.com/pico-8.php).

## Follow and support

Magic Trick is free. Development updates go out on [X](https://x.com/ryansagdotcom) and [YouTube](https://www.youtube.com/@RyanSag), and the project site is [ryansag.com/magic-trick](https://ryansag.com/magic-trick/). Tips on [Ko-fi](https://ko-fi.com/ryansag) are optional and help fund development. Bugs and feature requests go in [GitHub issues](https://github.com/agentichunter-blip/magic-trick/issues).
