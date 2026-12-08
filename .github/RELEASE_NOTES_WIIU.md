## Genesis Plus GX ULTIMATE for Wii U — v1.0.2

### New
- Game covers in the ROM browser: covers/<system>/<game>.png or .jpg (up to 8 MP), loaded in the background; the folders are created automatically.
- Download Covers (Options > Menu): gets the missing covers from libretro-thumbnails, by the No-Intro name or the game's title. Log in covers/download.log.
- USB drives (FAT32) for games and saves: ROM Load Device SD / USB / SD + USB, Saves Device SD / USB. Y in the browser switches between SD and USB.
- The browser opens in the last folder of each system, on the SD card and on the USB drive.
- Show All Files (Options > Menu, OFF by default): each section shows only the files of its system.
- Scanlines (Options > Video): OFF, 25%, 50%, 75%.
- If the controller of a player is not connected, the game starts with one that is; the setting is kept, and comes back when the controller does. The Controllers menu shows the controller in use, with a Wii U Pro Controller icon.

### Changes
- The Exit window shows the Wii U version and opens on Exit to System Menu.
- Deflickering and Trap filters removed from Video (Wii hardware only).

### Fixes
- The USB drive is unmounted whenever the app closes (Exit or HOME), and the Sega CD image is closed first: no more hang when leaving after a Sega CD game from USB.
- Empty browser after Back from the root, and Back now returns to the folder where the climb started.

### Install
Copy `genplus_wiiu.wuhb` to `sd:/wiiu/apps/` (Aroma required).
