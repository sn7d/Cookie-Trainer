# Cookie Trainer

A story-mode mod menu for **GTA VI** (Xbox Series build **1.0.2.1**), built on the **ViceHook** SDK. It runs under
**VIctory**, **foxhound**, **Ocean Drive**, **darner** and **larp** (CNF, GIMZZY's build, larp-amd). Offline only: it
never touches online play.

> **Based on [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors (MIT).**
> Nearly all of the game code comes from Kerosene: spawning, teleports, the wardrobe, the build tables, the one-copy
> check, the installer and the simulator. Cookie Trainer adds its own look and a few features on top. Thank you,
> ACDevkit and everyone who worked on Kerosene.

Version **1.0.0-alpha**, in progress. Built from Kerosene 0.9.2-alpha.

![The seven Cookie Trainer themes](docs/previews/themes.png)

## Install

You need a Windows PC with one of the emulators above, running GTA VI 1.0.2.1.

**Easy way**

1. Download the zip for your emulator from [Releases](https://github.com/sn7d/Cookie-Trainer/releases):
   - `CookieTrainer-<version>-victory-darner.zip` for VIctory, foxhound, Ocean Drive and darner
   - `CookieTrainer-<version>-larp.zip` for larp and its forks

   No release published yet? Build it yourself (see [Building from source](#building-from-source)).
2. Extract the zip (right-click, *Extract All*).
3. Close the game, then double-click **`install.bat`**.

`install.bat` finds your emulator's folder and copies Cookie Trainer in. It moves any second menu out of the mods
folder (an old `Kerosene.asi` too), so only one menu runs. Anything it replaces goes into a `CookieTrainer-backup`
folder. It needs no admin rights and no internet. It's a plain batch file, so you can read it in Notepad first.

**By hand**

1. Open your emulator's mods folder (paste the path into Explorer's address bar):
   - VIctory, foxhound or Ocean Drive: `%LOCALAPPDATA%\victory\mods`
   - darner: `%LOCALAPPDATA%\darner\mods`
   - larp: copy the zip's `bin` and `mods` folders into larp's own folder (the one with `series-x.cmd`)
2. Copy everything from the zip's `mods` folder into it: `ViceHook.dll`, `CookieTrainer.asi` and the
   `CookieTrainer` folder.

`INSTALL.txt` in each zip covers updating, uninstalling and what to check if the menu doesn't open.

**Coming from Kerosene?** Install as above. On its first start, Cookie Trainer copies your Kerosene settings,
bookmarks, loadouts, saved outfits and themes into its own folder. Your `Kerosene` folder is left as it is.

## Setup

Start the game. A notification says **"Cookie Trainer ... ready"** and names the key that opens the menu:

| Emulator | Menu key |
|---|---|
| VIctory, foxhound, Ocean Drive | **F7** |
| darner | **F6** (darner uses F7 itself) |
| larp and its forks | **F5** (larp uses F7 for its first-person view) |
| Any, with a controller | **RB + d-pad left** (PlayStation: R1 + left) |

Everything else is under **Menu Settings**:

- **Hotkeys:** pick a row, then press the new key. They're stored in `CookieTrainer\settings.ini`.
- **Theme:** seven looks of its own (Cookie Box, Receipt, Tabloid, Trainer Facts, Highway, Case File, Flip Phone),
  the six classic accent colours, and your own from `CookieTrainer\themes\*.ini` (see `themes\README.txt`).
- **Menu position and size**, and **Clean Recording Mode** (hides everything the menu draws, for OBS).
- **Diagnostics:** checks every feature's natives live in your game.

If the menu doesn't show in full screen, switch the game to borderless or windowed full screen (Alt+Enter under larp).
Ocean Drive doesn't detect a PlayStation pad on its own, so start DS4Windows or Steam Input first.

## Use

| | Keyboard | Controller |
|---|---|---|
| Open / close | F7 (F6 darner, F5 larp) | RB + d-pad left |
| Move | Up / Down | d-pad |
| Change a value, page a long list | Left / Right | d-pad left / right |
| Select | Enter | A (cross) |
| Back | Backspace | B (circle) |
| Star a row for Favorites | Space | X (square) |
| Ghost Observer | F9 (F4 under larp) | |
| Noclip | F11 | |
| First Person | F5 (F12 under larp) | |
| Clean recording mode | F8 (F10 under darner) | |

Text prompts (names, searches, coordinates): type, then press Enter to save or Esc to cancel.

Rows can carry a badge:
- **No badge:** checked in the running game.
- **EXP:** experimental. The native exists, but its GTA VI arguments aren't confirmed in game. You can lock these
  under *Menu Settings > Experimental Options*.
- **N/A:** this game build has no native for it yet. The row says what to use instead.

## Features

The main menu has a section for each job, each with its own icon: Favorites, Player, Cash / BuckMe, Wanted Level,
Movement, Weapons, Vehicle Spawner, Vehicle Options, Locations, Teleport & Bookmarks, Wardrobe, Animations, Peds,
NPC Inspector, Bodyguards, Camera & Freecam, World, Time & Weather, Visuals, Story & Mission and Menu Settings.

- **Favorites:** star any row with Space (pad X) and it's on the Favorites page at the top of the menu, kept between
  sessions. Starred vehicles, peds and places work straight from there.
- **Vehicles:** all 327 vehicles in the game's own categories, plus police, coast guard, military and taxi versions.
  Each car lands in a clear spot, without a tracker. **Vehicle Options** has three pages: Performance (engine power,
  top speed, boost), Appearance (factory paint and trim, dirt, headlights, indicators, doors, windows) and Damage &
  Repair (repair, indestructible, health, what can't break, or wreck it). Go to Repair Shop and Go to Specialist Shop
  take you and your car to the nearest body shop, or to customs, the bike shop, a marina or a hangar.
- **Peds:** spawn any of 2,319 peds, or become one with the model changer.
- **Player and weapons:** god mode, invisibility, wanted level, noclip and first person. Also cash (EXP), every weapon
  by name, infinite ammo, explosive rounds, one-hit kills and saved loadouts.
- **Bodyguards:** armed guards that follow you, ride with you and fight for you.
- **Wardrobe:** Jason's and Lucia's full catalog of 6,311 pieces. Changes apply where they stand, and you can save
  outfits.
- **Teleport:** 1,414 named locations, your own bookmarks and the waypoint. You always land on the ground.
- **World and director tools:** freecam, field of view, Ghost Observer, slow motion, time of day, every weather type, clearing an
  area, freezing traffic and riots. Also NPC Inspector and 1,424 scenario animations.
- **Seven themes**, custom themes, and support for keyboard and Xbox / PlayStation pads.

**Still coming in 1.0.0:** button prompts for keyboard, Xbox and DualSense, Search the whole menu, Remember toggles
across restarts, Auto-drive to waypoint (EXP), a Garage for saved cars, Profiles and a first-start tour.

Every feature and its status: [docs/FEATURES.md](docs/FEATURES.md). What can't work yet: [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).
Version numbers below 1.0.0 in the docs are Kerosene releases.

## Building from source

1. Install [Visual Studio](https://visualstudio.microsoft.com) 2022 or newer (Community is free), or the Build Tools,
   with the **Desktop development with C++** workload.
2. Double-click `build.bat`. It builds against the ViceHook SDK in `sdk\vicehook` and writes `build\CookieTrainer.asi`.

`release.bat` does the same, then makes the two install zips in `dist\`. How the code is organised:
[docs/DEVELOPING.md](docs/DEVELOPING.md). `tests/sim/run_sim.sh` runs the menu against a simulated game on Linux.

## Credits

- **[Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors (MIT).** Cookie Trainer
  is a fork of Kerosene 0.9.2-alpha, and the main source code is theirs. Kerosene's changelog is kept in
  [CHANGELOG.md](CHANGELOG.md).
- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Cookie Trainer runs on. Its SDK headers are in
  `sdk\vicehook`. The bundled `ViceHook.dll` is the [`larp-support`](https://github.com/ACDevkit/vicehook/tree/larp-support) build.
- [ScriptHook VI](https://github.com/modpapi/scripthook-vi)'s GTA VI NativeDB (CC BY 4.0): native names and signatures.
- ViceViewerVI / OpenVI-CE public name list (MIT): model names.
- [Tabler Icons](https://tabler.io/icons) (MIT) and [Font Awesome Free](https://fontawesome.com) (CC BY 4.0): the
  section icons. Poppins, Courier Prime, VT323, Archivo Black and Overpass (SIL OFL 1.1): the theme lettering.
- [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt`.
- [arcalone](https://github.com/arcalone), [KillianG/gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk),
  [letilav0/VISE](https://github.com/letilav0/VISE), [ChuangHoward902/first-person-native](https://github.com/ChuangHoward902/first-person-native),
  [openrage](https://github.com/ragetools/openrage) and [oakboat/gta6master](https://github.com/oakboat/gta6master):
  research behind Take Off Everything, cash, loadouts, first person, minimap blips and World. Details are in
  `release\THIRD-PARTY.txt`.

Not affiliated with Rockstar Games or Take-Two Interactive. This repository contains no game files.

## Licence

MIT (`LICENSE`). Copyright (c) 2026 Cookiecodes, with portions copyright (c) 2026 ACDevkit and the Kerosene
contributors. If you fork it, keep both copyright lines and the third-party credits. The NativeDB and the landmarks
data need attribution under CC BY 4.0.
