## Genesis Plus GX ULTIMATE for Wii U — v1.4.0

Brings in versions 1.2.3 and 1.3.0 of Genesis Plus GX ULTIMATE for the Wii, and adds a fast-forward button, RetroAchievements, updates from GitHub and a widescreen hack. (#18, #19, #24, #25, #28)

### New
- Sega CD 32X games (Mega CD 32X): discs that need the Sega CD and the 32X together, as `.cue`/`.bin`, `.iso` or `.chd`, emulated by PicoDrive. They need the Sega CD BIOS of the region, set in the System ROM Paths as for the other Sega CD games.
- 32X games over 4 MB.
- The Sega CD disc is read ahead in the background (also `.chd`), so a read from the SD card or USB drive no longer stops the game for a moment.
- Fast-forward: while playing, press the **right stick (R3)** on the GamePad or a Wii U Pro Controller, or **− and +** together on a Wii Remote or Classic Controller. Press it again to go back to normal speed. It works with VSYNC on or off. (The Wii version uses − + HOME, which on the Wii U opens the HOME Menu.)
- RetroAchievements (softcore): Settings > Menu Settings > RetroAchievements. Log in with your retroachievements.org account on the Wii U keyboard (only a login token is kept, never the password). A notification shows the game and how many achievements you have when it starts, and each one you unlock. Press **L3** (left stick) on the GamePad or Pro Controller while playing to see the list of the game's achievements, with their progress (or *View Achievements* in the same menu). Sega CD games in `.chd` are recognized too. Hardcore mode is not available yet.
- Updates: the app checks GitHub when it starts and shows **X Update Available!** in the main menu when there is a new version. Settings > Menu Settings > Check for Updates shows what is new, downloads it and installs it; the app opens again in the new version.
- Widescreen Hack (from Genesis Plus GX Wide), for Mega Drive and Sega CD games in 40-cell mode: Settings > Video > Widescreen Hack draws 2 to 24 extra columns on the sides (10 fills a 16:9 TV), with Extra Columns Alpha to make them darker. No ROM patch is needed, but games that only draw the original picture can show glitches or late sprites at the edges. The bezel is off while it is on.

### Fixes
- Games in `.zip` files load again, and zipped 32X games go to PicoDrive.
- The picture of the menu was scrambled after the Aroma plugin menu was opened and closed (until HOME was pressed). (#23, #26)
- In the game list, the TV noise in the cartridges and the blank Sega CD disc were missing after playing a game that has a cover. (#27)

### Install
Copy `genplus_wiiu.wuhb` to `sd:/wiiu/apps/` (Aroma required).
