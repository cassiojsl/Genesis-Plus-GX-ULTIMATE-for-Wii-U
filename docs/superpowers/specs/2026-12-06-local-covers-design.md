# Local game covers in the ROM browser (Wii U)

Status: waiting for approval. Small change.

## Intent
Show a game's box art in the ROM browser, like the Genesis Plus GX Cover MOD
(portugeek), so players with a cover pack see covers while browsing. Wanted
because the current browser only shows a small landscape screenshot.
A later, separate project may download the covers; this one only reads them
from the card.

## Goals
- A cover in `covers/<system>/<game>.png` (under `DEFAULT_PATH`, the same place
  as `snaps/`) is shown in a portrait area, keeping the image's proportions.
- `<system>` is the existing `Cart_dir` name: md, cd, ms, gg, sg, 32x.
  `<game>` is the ROM file name without its extension, as for `snaps/`.
- Works in a system's browser and in the recent games list.
- Plain PNG files are accepted: RGB (24-bit) and RGBA, any size. The thread
  says the Wii version fails on 24-bit PNGs; this port must not.

## Non-goals
- No download of covers (later project). No covers shipped with the app (the
  rights of cover packs are unknown).
- No system icon column in this step (listed as a possible addition below).
- No change to the SD/USB selection (separate design).

## Anti-goals
- Games without a cover must look exactly as today: cartridge frame (disc for
  Sega CD) with the screenshot from `snaps/`, or TV noise / blank disc.
- Screenshots taken with the Shot button (in `snaps/`) are never stretched
  into the portrait area.

## Constraints (from the code)
- `gx/gui/filesel.c`: the image area is `bg_filesel[7..8]` (`set_snap_area`),
  cartridge labels are `bg_filesel[9+type]`. Screenshots load from
  `snaps/<dir>/<file>.png` when the selection changes.
- `gxTextureOpenPNG` (`gx/gx_video.c:1645`) accepts files only as 8-bit RGBA
  and only when width and height are multiples of 4; anything else returns NULL.
  Built-in images are not affected.

## Approaches considered
1. Same folder as screenshots, portrait area (the mod). Rejected: Shot-button
   screenshots are landscape and would be squashed.
2. Separate `covers/` folder, cover shown instead of the cartridge/disc, and
   today's view when there is none. Chosen by the user.
3. Cover and screenshot side by side. Rejected: no room in the 640x480 layout.

## Design
1. When the selection changes, look for the cover first. If it loads, hide the
   cartridge/disc label and the screenshot, and draw the cover in a portrait
   frame placed where the cartridge label is (right of the list), scaled to fit
   inside the frame with its proportions kept. If not, run today's code.
2. Cover loading: a new function next to `gxTextureOpenPNG` that reads a PNG
   file of any common type (palette, gray, RGB, RGBA, with or without alpha)
   into an RGBA texture, padding width and height up to a multiple of 4 with
   transparent pixels. The existing function stays as it is.
3. Limits: skip covers larger than a set size in pixels, to protect memory and
   loading time. The exact limit is the builder's call.
4. Sega CD: a cover replaces the disc and its round label. Without a cover,
   unchanged.
5. `wiiu/README.md`: document the `covers/` folder, the naming, and the PNG
   formats accepted.

## Left to the builder
- Exact frame position and size in the layout, cover size limit, how to free
  the cover texture when leaving the browser (follow what `bg_filesel[8]` does).
- Whether `covers/` also works on the Wii build (same code, `DEFAULT_PATH`
  differs); not required.
- Testing: compile check only here; the player tests on a Wii U.

## Possible addition (not decided)
A column of small system images (md, cd, ms, gg, sg, 32x) beside the cover,
the current one lit, drawn from the existing `Cart_*` images. Only if the user
asks.
