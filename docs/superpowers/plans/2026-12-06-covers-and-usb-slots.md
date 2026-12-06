# Covers and SD/USB1/USB2 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One Wii U test build (`.wuhb`) with local game covers in the ROM browser, a "ROM Load Device" setting with five values (SD, USB, SD + USB, USB1 only, USB2 only), and, in the USB and SD + USB values, a browser button that switches the place of the list.

**Architecture:** Covers: a pure helper (`gx/utils/cover.c`, host-testable) builds the cover path and fits the image in the frame; a new PNG loader reads any common PNG type; `filesel.c` draws the cover instead of the cartridge/disc label when one exists. USB: libmocha gets a second disc interface for the other USB slot, mounted as `usb2:`; on the Wii U `TYPE_USB2` aliases the unused `TYPE_DVD` slot, so `t_config` and `config.ini` do not change.

**Tech Stack:** C, devkitPPC + wut + SDL2 + libfat/libmocha (`wiiu/libs`), libpng; build in Docker `devkitpro/devkitppc` (`make -f Makefile.wiiu`, about 1 minute); host tests with `gcc`.

**Spec:** `docs/superpowers/specs/2026-12-06-local-covers-design.md` (covers). The SD/USB part has no separate spec; its decisions are in "Global Constraints" (the user's words: the browser works as it does today, one place shown at a time, no merged list; with "USB" or "SD + USB" in the settings, a button inside a system's browser switches the place and stays in the browser list). Option order chosen by the user: SD, USB, SD + USB, USB1 only, USB2 only.

## Global Constraints

- Covers: `covers/<dir>/<rom name without extension>.png` under `DEFAULT_PATH` (`/wiiu/apps/genplusultimate`, device default = SD). `<dir>` is `Cart_dir[type]`: md, cd, ms, gg, sg, 32x. Exact name match (my call; no fuzzy match yet).
- No cover: the browser looks exactly as today (cartridge/disc label + screenshot from `snaps/`).
- Cover PNG: any size, RGB/RGBA/gray/palette, 8 or 16 bit; shown inside a portrait frame at x=387, y=140, 170x234, proportions kept, centred.
- `t_config` layout and `CONFIG_VERSION` must not change (old config.ini files keep loading).
- Only FAT12/16/32 drives work (libfat). Wii U-formatted (WFS), exFAT and NTFS drives are never mounted; they are skipped, not an error, and the other drive still works.
- USB1 is the mount called `usb:` and is the first FAT-readable drive (node 01, else 02, as today but skipping unreadable ones); USB2 is the second FAT-readable drive, mounted as `usb2:`. No volume-label display in this build (my call).
- Setting "ROM Load Device" cycles in this order, labels exactly: `SD` → `USB` → `SD + USB` → `USB1 only` → `USB2 only` → `SD`. The browser always shows ONE place's files, as today; nothing is merged.
  - `SD`, `USB1 only`, `USB2 only`: fixed place, the device button does nothing.
  - `USB`: the button switches the browser between USB1 and USB2 (starts on USB1).
  - `SD + USB`: the button switches SD → USB1 → USB2 → SD (starts on SD).
- Stored in the existing `config.l_device` byte: `TYPE_SD`=0, `TYPE_USB`=1 (means USB1 only; an old config with USB keeps working as before), `TYPE_USB2`=2 (USB2 only), `TYPE_MODE_USB`=`TYPE_RECENT+1`, `TYPE_MODE_ALL`=`TYPE_RECENT+2` (Wii U only). The place the browser is on is a runtime variable.
- Saves and settings stay on the SD card.
- No covers or third-party art are added to the repo.
- Nothing can be run on a Wii U here: verification is host tests, the Docker build, and the user's test on hardware.

## Review Focus

- Cover PNG is 24-bit RGB with a width/height not a multiple of 4: shown, not dropped.
- Cover file is corrupt or not a PNG: the browser falls back to today's view, no crash, no leak when moving the selection quickly.
- Huge cover (for example 4000x4000): skipped, no out-of-memory.
- Only one USB drive connected, or none: choosing USB2 says so and returns to the previous place, the browser does not stay on an unreadable device.
- Two drives where the first node is Wii U-formatted and the second is FAT32: USB1 is the FAT32 drive and USB2 reports not found; the app does not give up on the first node.
- Drive unplugged or swapped between slots after the app started: opening a folder on it shows an error prompt, not a hang.
- Switching device inside the browser while a Sega CD game's disc is shown: the next list uses the right disc/cartridge art for that system.
- A saved config.ini with `l_device` = 2 (the old DVD value) on the Wii U: treated as USB2 without crashing when no USB2 exists (falls back to SD); any value above `TYPE_MODE_ALL` becomes SD.
- Setting is `SD + USB` and no USB drive is connected: the browser opens on SD and the button says so instead of switching to an unreadable place; setting is `USB` and only one drive is connected: it opens on that drive.
- Setting is `SD + USB` or `USB`, user leaves the browser on USB2 and opens another system's browser: it opens on the place used last, with that system's remembered folder there.

---

### Task 1: Cover helpers (pure C, host test)

**Files:**
- Create: `gx/utils/cover.h`, `gx/utils/cover.c`
- Test: `tests/cover_test.c`

**Interfaces:**
- Produces:
  - `int cover_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name)` returns 1 and writes `<base>/covers/<dir>/<rom_name without its last extension>.png`; returns 0 if it does not fit in `size`.
  - `void cover_fit(int img_w, int img_h, int box_x, int box_y, int box_w, int box_h, int *x, int *y, int *w, int *h)` largest rectangle with the image's proportions inside the box, centred; if `img_w` or `img_h` is 0 returns the box itself.
  - `#define COVER_MAX_PIXELS (1024*1024)`, `int cover_size_ok(int w, int h)` returns 1 when `w>0, h>0` and `w*h <= COVER_MAX_PIXELS`.

- [ ] **Step 1: Write the failing test** `tests/cover_test.c` with asserts: `cover_path(buf,256,"/a","md","Sonic (W) [!].gen")` gives `/a/covers/md/Sonic (W) [!].png`; a name with no extension keeps its name; a 10-byte buffer returns 0; `cover_fit(300,300,387,140,170,234,...)` gives `w=170,h=170,x=387,y=172`; `cover_fit(100,200,0,0,170,234,...)` gives `w=117,h=234`; `cover_fit(0,0,...)` returns the box; `cover_size_ok(1024,1024)==1`, `cover_size_ok(1025,1024)==0`, `cover_size_ok(0,5)==0`.
- [ ] **Step 2: Run to verify it fails:** `gcc -Igx/utils tests/cover_test.c gx/utils/cover.c -o /tmp/cover_test && /tmp/cover_test` → fails to link (no `cover.c`).
- [ ] **Step 3: Implement** the three functions in `gx/utils/cover.c` (header with the prototypes above; no libogc includes so it builds on the host).
- [ ] **Step 4: Run again;** expected: prints `cover_test: all passed`, exit 0.
- [ ] **Step 5: Commit** `git add gx/utils/cover.* tests/cover_test.c && git commit -m "Add cover path and fit helpers"`.

### Task 2: PNG loader for cover files

**Files:**
- Modify: `gx/gx_video.c` (next to `gxTextureOpenPNG`, ~line 1645), `gx/gx_video.h` or wherever `gxTextureOpenPNG` is declared.

**Interfaces:**
- Consumes: `cover_size_ok` (Task 1).
- Produces: `gx_texture *gxTextureOpenCover(FILE *png_file, int *src_w, int *src_h)`: reads any PNG (palette, gray, RGB, RGBA, 16-bit), converts to RGBA8 with libpng transforms (`png_set_palette_to_rgb`, `png_set_gray_to_rgb`, `png_set_strip_16`, `png_set_add_alpha(...,0xFF,PNG_FILLER_AFTER)`, expand tRNS), pads width and height up to multiples of 4 with transparent pixels, returns a texture the size of the padded image and sets `*src_w`, `*src_h` to the real image size; returns NULL for a bad file or `!cover_size_ok(w,h)`. Must free every libpng and malloc allocation on all error paths. `gxTextureOpenPNG` is not changed.

- [ ] **Step 1: Implement** by reusing the tile conversion at the end of `gxTextureOpenPNG` (do not duplicate it: split it into a static helper both functions call, without changing the behavior of the existing one).
- [ ] **Step 2: Build** with the Docker command below; expected: no new warnings in `gx_video.c`, `.wuhb` still produced.
- [ ] **Step 3: Commit** `git commit -am "Add a PNG loader for covers"`.

Build command used by every build step: `docker run --rm -v "$PWD":/src -w /src devkitpro/devkitppc make -f Makefile.wiiu -j4` (start the daemon first with `dockerd &` if `docker info` fails; build in a copy of the repo outside the working tree to keep it clean).

### Task 3: Show covers in the browser

**Files:**
- Modify: `gx/gui/filesel.c` (image table `bg_filesel`, `set_snap_area`, the selection-change block at ~546-620), `wiiu/README.md`.

**Interfaces:**
- Consumes: `cover_path`, `cover_fit` (Task 1); `gxTextureOpenCover` (Task 2); `Cart_dir[]`, `DEFAULT_PATH`.
- Produces: file-static `static void cover_show(const char *dir, const char *rom_name)` and `static void cover_hide(void)`; one more entry in `bg_filesel` (`bg_filesel[15]`, table grows to 16) used for the cover.

- [ ] **Step 1: Implement** `cover_hide` (close texture, clear `IMAGE_VISIBLE`) and `cover_show` (build path, `fopen`, load, fit into x=387,y=140,w=170,h=234 using the real size, set the entry's x/y/w/h, make visible; on failure leave the cover hidden and return 0). In the selection-change block: call `cover_hide()` first; for a file (not folder) call `cover_show`; if it succeeded hide the cartridge/disc label and the screenshot images for this selection, otherwise run the existing code unchanged. Also call `cover_hide()` on every exit path that closes `dir_icon` (there are 6: search `gxTextureClose(&dir_icon.texture)`).
- [ ] **Step 2: Build** (Docker command above); expected: `.wuhb` produced.
- [ ] **Step 3: Document** `covers/` folder, naming and accepted PNG types in `wiiu/README.md`.
- [ ] **Step 4: Commit** `git commit -am "Show game covers in the ROM browser"`.

### Task 4: USB slots that skip drives the app cannot read

**Why:** libfat reads FAT12/16/32 only (no exFAT, NTFS, or the Wii U's own format, WFS). Today `Mocha_usb_startup` opens the first of `/dev/usb01`, `/dev/usb02` that opens as a raw device, even when that drive is a Wii U-formatted one, and `fatMount` then fails with no retry on the other node. With two drives this is a likely cause of "sometimes it reads, sometimes not".

**Files:**
- Modify: `wiiu/libs/libmocha/source/disc_interface.c`, `wiiu/libs/libmocha/include/mocha/disc_interface.h`, `wiiu/wiiu_sys.c` (~591-640), `wiiu/wiiu_bridge.h`, `gx/main.c:465-466`.

**Interfaces:**
- Produces:
  - `extern const DISC_INTERFACE Mocha_usb01_disc_interface;` and `Mocha_usb02_disc_interface;` each bound to exactly one node (`/dev/usb01`, `/dev/usb02`) with its own FSA client and fd. `Mocha_usb_disc_interface` stays as it is.
  - `int wiiu_usb_mount_slot(int slot)` (`slot` 0 = name `usb`, 1 = name `usb2`): the FAT-readable drives are the nodes, in order 01 then 02, whose `fatMount` succeeds; slot 0 is the first, slot 1 the second. A node that opens but does not mount (Wii U-formatted, exFAT, NTFS, no partition) is closed and skipped. Returns 1 when that slot is mounted, 0 otherwise; calling it again is safe. `int wiiu_usb_mount(void)` stays and equals `wiiu_usb_mount_slot(0)`.
  - `int wiiu_usb_last_error(void)` returns 0 none, 1 no drive, 2 drive present but not FAT (so the prompt can say so).
  - `wiiu_usb_unmount()` unmounts both and closes both nodes.
- Prompt text used by Task 5 on failure: `"No FAT32 USB drive found"`; when `wiiu_usb_last_error()==2`: `"USB drive is not FAT32 (Wii U format not supported)"`.

- [ ] **Step 1: Implement** the two node-bound interfaces by factoring the existing USB functions to take the node path; keep `Mocha_usb_disc_interface` working for any other user.
- [ ] **Step 2: Implement** `wiiu_usb_mount_slot` (mount names `usb` and `usb2`, same cache arguments `32, 64` as today, `wiiu_log` lines saying which node mounted or was skipped and why) and the unmount of both in `wiiu_usb_unmount` and `gx/main.c`.
- [ ] **Step 3: Build;** expected `.wuhb` produced. Real behaviour needs the user's drives (one FAT32, one Wii U-formatted, two FAT32).
- [ ] **Step 4: Commit** `git commit -am "Mount FAT USB drives per node, skipping unreadable ones"`.

### Task 5: USB2 and the cycling modes as load devices

**Files:**
- Modify: `gx/fileio/file_load.h`, `gx/fileio/file_load.c` (`rootdir`, `LoadFile` ~288, `OpenDirectory` ~464), `gx/config.c` (~335-376 defaults, load ~166), `gx/gui/menu.c` (~861-945, ~1076, ~4255); Create: `gx/utils/browsedev.h`, `gx/utils/browsedev.c`; Test: `tests/device_test.c`.

**Interfaces:**
- Produces (Wii U only, `HW_WUP`):
  - `#define TYPE_USB2 TYPE_DVD`, `#define TYPE_MODE_USB (TYPE_RECENT + 1)`, `#define TYPE_MODE_ALL (TYPE_RECENT + 2)`; `rootdir[TYPE_USB2]` is `"usb2:/"`; DVD code paths (`MountDVD`, the `dvd:` check in `LoadFile`) skipped on `HW_WUP`. `config.lastdir[..][TYPE_USB2]` and `lastdir_32x[TYPE_USB2]` default to `"usb2:/"`.
  - In `gx/utils/browsedev.c` (pure C, no libogc, so it builds on the host; takes the place constants as `int` params through `browsedev.h` defines `BD_SD=0, BD_USB1=1, BD_USB2=2, BD_MODE_USB=4, BD_MODE_ALL=5`):
    - `int bd_start(int l_device)` the place the browser opens on: the fixed place for 0/1/2, `BD_USB1` for `BD_MODE_USB`, `BD_SD` for `BD_MODE_ALL`, `BD_SD` for anything else.
    - `int bd_is_cycling(int l_device)` 1 for `BD_MODE_USB` and `BD_MODE_ALL`.
    - `int bd_next(int l_device, int current)` next place for the button: in `BD_MODE_USB` USB1↔USB2; in `BD_MODE_ALL` SD→USB1→USB2→SD; for other modes returns `current`.
    - `int bd_next_setting(int l_device)` the setting cycle `SD(0)` → `BD_MODE_USB` → `BD_MODE_ALL` → `BD_USB1` → `BD_USB2` → `SD(0)`; unknown value → `SD`.
    - `const char *bd_label(int l_device)` `"SD"`, `"USB"`, `"SD + USB"`, `"USB1 only"`, `"USB2 only"`.
  - In `file_load.c`: `int browse_device_get(void)` and `void browse_device_set(int device)` hold the runtime place (reset to `bd_start(config.l_device)` whenever the setting changes or the app starts).
  - Choosing any setting value that includes a USB slot calls `wiiu_usb_mount_slot` for the needed slots; failing slots are tolerated for the cycling modes; for `USB1 only` / `USB2 only` failure shows `GUI_WaitPrompt("USB", "No FAT32 USB drive found")` (`"USB2 not found"` for slot 2) and the previous setting is restored.
  - `menu.c:4255` calls `OpenDirectory(browse_device_get(), filetype)` instead of `config.l_device`; the check at `menu.c:1076` uses `browse_device_get()`.
- Config loading on `HW_WUP`: `l_device` not in {0,1,2,4,5} becomes `TYPE_SD`.

- [ ] **Step 1: Write the failing test** `tests/device_test.c`: `bd_start(0)==0`, `bd_start(1)==1`, `bd_start(2)==2`, `bd_start(4)==1`, `bd_start(5)==0`, `bd_start(9)==0`; `bd_is_cycling` true only for 4 and 5; `bd_next(4,1)==2`, `bd_next(4,2)==1`; `bd_next(5,0)==1`, `bd_next(5,1)==2`, `bd_next(5,2)==0`; `bd_next(0,0)==0`, `bd_next(2,2)==2`; `bd_next_setting` walks 0→4→5→1→2→0 and `bd_next_setting(9)==0`; `bd_label(4)` equals `"USB"`.
- [ ] **Step 2: Run:** `gcc -Igx/utils tests/device_test.c gx/utils/browsedev.c -o /tmp/device_test && /tmp/device_test`; expected: link FAIL first, then `device_test: all passed`.
- [ ] **Step 3: Implement** `browsedev.c`, the defines, the setting cycle in `menu.c` using `bd_next_setting`/`bd_label`, defaults, load-time normalisation and the call-site changes.
- [ ] **Step 4: Build;** expected `.wuhb` produced and no `MountDVD` reachable on the Wii U build.
- [ ] **Step 5: Commit** `git add -A && git commit -m "Add USB2 and the USB / SD + USB modes as ROM load devices"`.

### Task 6: Device button in the browser (USB and SD + USB modes)

**Files:**
- Modify: `gx/gui/filesel.c` (helpers near line 94-110, main loop input at ~700-880).

**Interfaces:**
- Consumes: `OpenDirectory(int device, int type)`, `config.l_device`, `bd_is_cycling`, `bd_next`, `bd_label`, `browse_device_get/set` (Task 5), `wiiu_usb_mount_slot` (Task 4).
- Produces: in `FileSelector`, when `bd_is_cycling(config.l_device) && type >= 0 && offset_ == -1`, pressing `PAD_BUTTON_Y` moves to `bd_next(...)`, skipping places that fail to mount (try at most three times); if no other place can be used, prompt `"No other device found"` and stay. It then calls `browse_device_set(next)`, reopens that system's last folder there with `OpenDirectory`, resets `selection`/`offset`, `old = -1`, and updates a bottom-bar label `"Y: SD"` / `"Y: USB1"` / `"Y: USB2"` (text only, shown only in the cycling modes). In other modes nothing is shown and Y does nothing.

- [ ] **Step 1: Implement** the key handler (reuse the refresh code the A button runs after entering a directory) and the label.
- [ ] **Step 2: Build;** expected `.wuhb` produced.
- [ ] **Step 3: Commit** `git commit -am "Add a device button to the ROM browser"`.

### Task 7: Test build

**Files:**
- Create: `/tmp/.../genplus_wiiu_test.wuhb` copy, not committed.

- [ ] **Step 1:** run the Task 1 host test again and the Docker build from a clean copy; expected: test passes, `genplus_wiiu.wuhb` produced.
- [ ] **Step 2:** copy the `.wuhb` to the working directory's `build-out/` (add to `.gitignore` if needed) and give the user the path plus a checklist: covers in `covers/md/`, a 24-bit PNG, a game without cover, USB1/USB2 button, Sega CD folder.
- [ ] **Step 3: Push** the branch `claude/auto-controller-detection-vc2dd7`.
