# Covers and SD/USB1/USB2 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One Wii U test build (`.wuhb`) with local game covers in the ROM browser and a browser button that switches between SD, USB1 and USB2.

**Architecture:** Covers: a pure helper (`gx/utils/cover.c`, host-testable) builds the cover path and fits the image in the frame; a new PNG loader reads any common PNG type; `filesel.c` draws the cover instead of the cartridge/disc label when one exists. USB: libmocha gets a second disc interface for the other USB slot, mounted as `usb2:`; on the Wii U `TYPE_USB2` aliases the unused `TYPE_DVD` slot, so `t_config` and `config.ini` do not change.

**Tech Stack:** C, devkitPPC + wut + SDL2 + libfat/libmocha (`wiiu/libs`), libpng; build in Docker `devkitpro/devkitppc` (`make -f Makefile.wiiu`, about 1 minute); host tests with `gcc`.

**Spec:** `docs/superpowers/specs/2026-12-06-local-covers-design.md` (covers). The SD/USB part has no separate spec; its decisions are in "Global Constraints" (the user chose a button in the browser, one place shown at a time, `SD / USB1 / USB2`).

## Global Constraints

- Covers: `covers/<dir>/<rom name without extension>.png` under `DEFAULT_PATH` (`/wiiu/apps/genplusultimate`, device default = SD). `<dir>` is `Cart_dir[type]`: md, cd, ms, gg, sg, 32x. Exact name match (my call; no fuzzy match yet).
- No cover: the browser looks exactly as today (cartridge/disc label + screenshot from `snaps/`).
- Cover PNG: any size, RGB/RGBA/gray/palette, 8 or 16 bit; shown inside a portrait frame at x=387, y=140, 170x234, proportions kept, centred.
- `t_config` layout and `CONFIG_VERSION` must not change (old config.ini files keep loading).
- USB1 is the mount called `usb:` (first drive found, as today); USB2 is the other slot, `usb2:`. No volume-label display in this build (my call).
- Saves and settings stay on the SD card.
- No covers or third-party art are added to the repo.
- Nothing can be run on a Wii U here: verification is host tests, the Docker build, and the user's test on hardware.

## Review Focus

- Cover PNG is 24-bit RGB with a width/height not a multiple of 4: shown, not dropped.
- Cover file is corrupt or not a PNG: the browser falls back to today's view, no crash, no leak when moving the selection quickly.
- Huge cover (for example 4000x4000): skipped, no out-of-memory.
- Only one USB drive connected, or none: choosing USB2 says so and returns to the previous place, the browser does not stay on an unreadable device.
- Drive unplugged or swapped between slots after the app started: opening a folder on it shows an error prompt, not a hang.
- Switching device inside the browser while a Sega CD game's disc is shown: the next list uses the right disc/cartridge art for that system.
- A saved config.ini with `l_device` = 2 (the old DVD value) on the Wii U: treated as USB2 without crashing when no USB2 exists (falls back to SD).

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

### Task 4: Second USB slot (libmocha, mounts)

**Files:**
- Modify: `wiiu/libs/libmocha/source/disc_interface.c`, `wiiu/libs/libmocha/include/mocha/disc_interface.h`, `wiiu/wiiu_sys.c` (~591-640), `wiiu/wiiu_bridge.h`, `gx/main.c:465-466`.

**Interfaces:**
- Produces:
  - `extern const DISC_INTERFACE Mocha_usb2_disc_interface;` opens the `/dev/usb0N` that `Mocha_usb_disc_interface` did **not** open; its own FSA client and fd; fails (startup returns false) if there is no other slot.
  - `int wiiu_usb_mount_slot(int slot)` (`slot` 0 = `usb:`, 1 = `usb2:`) returns 1 when mounted; slot 1 requires slot 0 mounted first (mounts it itself if needed). `int wiiu_usb_mount(void)` stays and equals `wiiu_usb_mount_slot(0)`.
  - `wiiu_usb_unmount()` unmounts both.

- [ ] **Step 1: Implement** the interface by copying the USB functions' structure with separate `fsaFdUsb2`/`usb2Fd` and a shared `usbSlotUsed` (set by the first interface to 1 or 2 when it opens); the second opens `/dev/usb02` if the first took `usb01`, else `/dev/usb01`.
- [ ] **Step 2: Implement** `wiiu_usb_mount_slot` with `fatMount("usb2", &Mocha_usb2_disc_interface, 0, 32, 64)`, log lines like the existing ones (`wiiu_log`), and add `fatUnmount("usb2:")` next to `fatUnmount("usb:")` in `gx/main.c` and in `wiiu_usb_unmount`.
- [ ] **Step 3: Build;** expected `.wuhb` produced. Real behaviour needs the user's two drives (see Review Focus).
- [ ] **Step 4: Commit** `git commit -am "Mount a second USB drive as usb2:"`.

### Task 5: USB2 as a device (settings and file loading)

**Files:**
- Modify: `gx/fileio/file_load.h`, `gx/fileio/file_load.c` (`rootdir`, `LoadFile` ~288, `OpenDirectory` ~464), `gx/config.c` (~335-376 defaults, load ~166), `gx/gui/menu.c` (~861-945, ~1076).

**Interfaces:**
- Produces: on `HW_WUP`, `#define TYPE_USB2 TYPE_DVD`; `rootdir[TYPE_USB2]` is `"usb2:/"`; the DVD code paths (`MountDVD`, the `dvd:` check in `LoadFile`) are compiled out or skipped on `HW_WUP`. `config.lastdir[..][TYPE_USB2]` default is `"usb2:/"` (like USB). The "ROM Load Device" setting cycles SD → USB1 → USB2 → SD, label `SD`, `USB1`, `USB2`; choosing a USB slot calls `wiiu_usb_mount_slot` and on failure shows `GUI_WaitPrompt("USB", "No FAT32 USB drive found")` (`"USB2 not found"` for slot 1) and goes back to the previous device. After loading config on `HW_WUP`, `l_device` values other than SD/USB/USB2 become SD, and USB2 with no drive is only checked when the browser opens.

- [ ] **Step 1: Implement** the changes above.
- [ ] **Step 2: Build;** expected `.wuhb` produced and no `dvd`/`MountDVD` references reachable on the Wii U build (`grep` the build log for warnings).
- [ ] **Step 3: Commit** `git commit -am "Add USB2 as a ROM load device"`.

### Task 6: Device button in the browser

**Files:**
- Modify: `gx/gui/filesel.c` (helpers near line 94-110, main loop input at ~700-880), `gx/gui/filesel.h` if a prototype is needed.

**Interfaces:**
- Consumes: `OpenDirectory(int device, int type)`, `config.l_device`, `wiiu_usb_mount_slot` (Tasks 4-5).
- Produces: pressing `PAD_BUTTON_Y` in the browser (not in the recent list and not in the System ROM browser, `type >= 0 && offset_ == -1`) switches `config.l_device` to the next available place (SD → USB1 → USB2, skipping ones that fail to mount, showing the prompt only if nothing else is available), reopens the last folder of that place for the current system (`OpenDirectory`), resets the selection, and updates a helper label `"Device: SD"` / `"USB1"` / `"USB2"` shown in the bottom bar.

- [ ] **Step 1: Implement** the key handler (reuse the code that the A button runs after entering a directory to refresh `maxfiles`, `selection`, `offset`, `old = -1`) and the helper label (a `gui_item` like `action_cancel`, centred at the bottom bar; no new image: use text only).
- [ ] **Step 2: Build;** expected `.wuhb` produced.
- [ ] **Step 3: Commit** `git commit -am "Add a device button to the ROM browser"`.

### Task 7: Test build

**Files:**
- Create: `/tmp/.../genplus_wiiu_test.wuhb` copy, not committed.

- [ ] **Step 1:** run the Task 1 host test again and the Docker build from a clean copy; expected: test passes, `genplus_wiiu.wuhb` produced.
- [ ] **Step 2:** copy the `.wuhb` to the working directory's `build-out/` (add to `.gitignore` if needed) and give the user the path plus a checklist: covers in `covers/md/`, a 24-bit PNG, a game without cover, USB1/USB2 button, Sega CD folder.
- [ ] **Step 3: Push** the branch `claude/auto-controller-detection-vc2dd7`.
