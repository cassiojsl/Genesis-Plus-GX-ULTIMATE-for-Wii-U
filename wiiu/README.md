# Genesis Plus GX ULTIMATE — Wii U

A native Wii U app that emulates the Sega Mega Drive / Genesis, Sega CD, 32X, Master System, Game Gear and SG-1000. It is a port of **Genesis Plus GX ULTIMATE** to the Wii U, with some additions of its own.

Genesis Plus GX ULTIMATE, by VrepliroidV, is a modified version of [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX) (Eke-Eke) for the Wii. It adds Sega 32X, emulated by [PicoDrive](https://github.com/irixxxx/picodrive) (notaz, irixxxx and others) with PicoDrive's settings in System > 32X Settings, and Paprium, with its cartridge chip emulated by the code of [Genesis Plus GX PUNCHiUM](https://github.com/pav1388/Genesis-Plus-GX-PUNCHiUM) (pav1388) and its music read from MP3 or OGG files in a `paprium` folder next to the ROM. It also has PNG bezels around the game, an Auto Crop of the borders in the video settings, an automatic overclock of the main and Sega CD 68k, of the Z80 of the 8-bit games and of the 32X CPUs, per-game settings, and menu music from the `music` folder with a mini player.

This is a **native Wii U port** (not vWii) of Genesis Plus GX ULTIMATE: a Wii U app, built with the Wii U SDK (wut) and launched from Aroma, with the same interface as the Wii version: the menus, settings, file browser, cheats, save manager, menu music, bezels, Auto Crop and Sega 32X (PicoDrive) of the Wii port, in widescreen on the TV and the GamePad. It uses the Wii U hardware: its three CPU cores (the game is emulated on one core while the frame before is drawn on another), the GPU at 720p, the GamePad (touch screen, Wii U HOME Menu), and the JIT area of the system for PicoDrive's SH-2 recompiler.

## Install

1. Aroma (Wii U homebrew environment) is required.
2. Copy `genplus_wiiu.wuhb` to `sd:/wiiu/apps/`.
3. Games go in `sd:/wiiu/apps/genplusultimate/roms/` (the app makes the other folders on its first start), or anywhere on a FAT32 USB drive (Settings > Menu > ROM Load Device: USB).
4. BIOS and Lock-On files go in `sd:/wiiu/apps/genplusultimate/bios/` and `sd:/wiiu/apps/genplusultimate/lock-on/`; the 32X BIOS is optional (PicoDrive has its own replacement).

| Folder (SD card) | Contents |
|---|---|
| `wiiu/apps/genplusultimate/roms/` | Mega Drive, Mega CD, 32X, Master System, Game Gear and SG-1000 games |
| `wiiu/apps/genplusultimate/saves/` | Battery saves, save states and their pictures |
| `wiiu/apps/genplusultimate/cheats/` | Cheat files |
| `wiiu/apps/genplusultimate/snaps/` | Screenshots (Shot button) |
| `wiiu/apps/genplusultimate/covers/<system>/` | Game covers shown in the file browser: `<system>` is `md`, `cd`, `ms`, `gg`, `sg` or `32x`, and the file has the name of the game without its extension, as a PNG or a JPEG (`covers/md/Sonic The Hedgehog (W) (REV00) [!].png`, `.jpg` or `.jpeg`). Any type; sizes up to 2 megapixels and 4 MB (big covers are scaled down when loaded); the folders are created at startup; the cover keeps its proportions. A game without a cover shows its screenshot as before. See [Covers](#covers) |
| `wiiu/apps/genplusultimate/bezels/` | PNG bezels |
| `wiiu/apps/genplusultimate/music/` | OGG music for the menu |
| `wiiu/apps/genplusultimate/config.ini` | Settings |

A USB drive is only for games: the file browser starts at its root, and saves and settings stay on the SD card.

## Controls

- **Wii U GamePad**: player 1 by default; when player 1 uses another controller and no player uses the GamePad, the GamePad also plays as player 1. In the menus: D-Pad / left stick to move, **A** to confirm, **B** to go back, **+ / L / ZL** and **− / R / ZR** to change values, and the **touch screen** to point and tap the buttons.
- **Wii Remote** (pointer, with or without Nunchuk), **Classic Controller** and **Wii U Pro Controller**: as in the Wii version.
- **HOME** opens the emulator menu while playing (as on the Wii). **HOME** again in the emulator menu opens the Wii U HOME Menu.
- **Fast-forward** (on / off) while playing: press the **right stick (R3)** on the GamePad or a Wii U Pro Controller, or **− and +** together on a Wii Remote or Classic Controller. Press it again to go back to normal speed. (The Wii version uses − + HOME, which on the Wii U opens the HOME Menu.)
- **Achievements** list while playing: press the **left stick (L3)** on the GamePad or a Wii U Pro Controller (with RetroAchievements on); L3, B or HOME closes it.
- Keys can be set per player in Settings > Controls, as on the Wii.

## Covers

The file browser shows the cover of the selected game, in `covers/<system>/` (see the table above). Covers come from three places: you copy them, Download Covers gets them from the web, or Custom Cover sets one from the browser.

### Download Covers

In **Options > Menu > Download Covers** (needs the Wii U online):

- **Download All**: the covers of every system.
- **Download by System...**: pick one system and download only its covers.
- **ROM Folders...**: where the games of each system are (below).

It looks for the games on the card, and for each one that has no cover yet gets the box art of the same name from the [libretro-thumbnails](https://github.com/libretro-thumbnails) repository of the system, saved as a PNG in `covers/<system>/`. The games are searched down to two levels of subfolders. For Sega CD only `.cue`, `.chd` and `.iso` files count, so a game in its own folder with its tracks is found once. A game whose name is not the one of its box art is not found: use Custom Cover for it. **B** cancels the download, between two games or in the middle of one; the covers already downloaded are kept.

**ROM Folders...** lists the systems, each with **AUTO** or **CUSTOM**:

- **AUTO**: the last folder opened in the file browser for that system (on the SD card and on the USB drive), but never the root of the device.
- **CUSTOM**: the folder you chose, where the games are (for example the Sega CD folder that has one folder per game).

Tap a system for **Choose Folder...** and **Reset Folder** (back to AUTO). Choose Folder opens the file browser: go into the folder and press **X** (Use this folder); **Y** changes between the SD card and the USB drive, and **A** on a file uses the folder of that file. The choices are saved in `covers/folders.ini`.

### Custom Cover

In the file browser, with a game selected, **X** (Custom Cover) lists the folders and the images (PNG and JPEG) to pick one as the cover of the game. It starts on the SD card, in the last folder you used there; **Y** changes to the USB drive (it is only read). The image under the bar is shown in the cover frame. **A** saves it as `covers/<system>/<game>.jpg`: scaled down if it is bigger than 360×396, as a JPEG (transparent areas turn black), and an older cover of the game with another extension is removed. **B** at the root, or **HOME**, goes back to the games. Images of up to 2 megapixels and 4 MB.

The X button is on the GamePad, the Classic Controller and the Wii U Pro Controller. The Wii Remote has none, and the recent games list has no Custom Cover.

The covers are decoded once and kept in `covers/.cache/`; that folder can be deleted at any time.

## Differences from the Wii version

- The menu is drawn in widescreen: the Wii menu at its own proportions in the middle, the backgrounds and banners extended to the sides, the title, logo, key helpers and the Play / Shot / Info buttons at the edges.
- Menu font: M+ 1p (free font close to the GameCube/Wii IPL font, which is in their ROM and cannot be read on the Wii U nor shipped).
- Storage: the SD card and FAT32 USB drives (no DVD drive, no GameCube memory cards). The data folder is `sd:/wiiu/apps/genplusultimate/`, next to the app.
- GameCube controllers (through the Wii U GameCube adapter), USB pads (Xbox 360) and the USB mouse are not supported yet.
- Video: the picture is 16:9: ORIGINAL (4:3) keeps the game at 4:3, and PIXEL PERFECT (in place of ORIGINAL (16:9)) draws each pixel of the game as the same whole number of screen pixels. Auto Crop is on (FIT) by default. VSync shows the picture without tearing. The Gamma Correction setting is applied to the game picture in software.
- Sega 32X: PicoDrive's SH-2 recompiler (Dynamic Recompiler in System > 32X Settings) uses the JIT (codegen) area that Aroma gives to the app. It is on by default, and used only if the JIT area works.
- It has the fixes of the official Genesis Plus GX up to November 11, 2026.

## Build

With Docker:

```bash
docker run --rm -v "$PWD":/src -w /src devkitpro/devkitppc make -f Makefile.wiiu
```

Or with devkitPro installed (`wiiu-dev`, `wii-dev` for the libogc headers, `wiiu-sdl2`, `wiiu-sdl2_ttf`, `wiiu-sdl2_image`):

```bash
make -f Makefile.wiiu
```

The output is `genplus_wiiu.wuhb` (and `.rpx`).

## How the port works

The Wii code (`gx/`) is built as it is, with the libogc headers. What talks to the Wii hardware is replaced by `wiiu/`:

| File | Role |
|---|---|
| `wiiu/wiiu_video.c` | Menus (textures, fonts, widescreen layout), game picture, bezels, Auto Crop, sharp scaling, gamma (SDL2) |
| `wiiu/wiiu_audio.c` | `gx_audio.c` of the Wii with the game sound sent to SDL instead of the audio DMA; the menu music is the same |
| `wiiu/wiiu_asnd.c` | ASND (libogc mixer) on SDL2: game sound, menu sounds, OGG player |
| `wiiu/wiiu_ogc.c` | libogc functions: Wii controllers (WPAD) and the GamePad (WiiDRC) from the Wii U, threads, system, storage |
| `wiiu/wiiu_sys.c` | Wii U side (wut): VPAD/KPAD, HOME Menu, time, threads, emulation on another core, JIT area for the 32X, the `sd:` and `usb:` devices, exit to the Wii U Menu |
| `wiiu/ogc/` | Replacements of libogc headers |
| `wiiu/libs/` | USB drives: [libfat](https://github.com/wiiu-env/libfat) and [libmocha](https://github.com/wiiu-env/libmocha) (LGPL 3) of wiiu-env |
| `wiiu/images/`, `wiiu/fonts/`, `wiiu/meta/` | Wii U banner, menu font (M+ 1p, SIL OFL 1.1), app icon and splash screens |

Changes to the Wii code are limited to `#ifdef HW_WUP` blocks, so the Wii build is unchanged.
