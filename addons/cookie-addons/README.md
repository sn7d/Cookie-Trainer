# Cookie Addons

Cookie Trainer's own features as a Kerosene addon, for people who play with
[Kerosene](https://github.com/ACDevkit/Kerosene) (or any menu that loads Kerosene addons). Cookie Trainer has all of
this built in, so with Cookie Trainer you don't need it.

| Page | What it does |
|---|---|
| **Garage** | Save the car you're in under a name (in `garage.txt`), then spawn it any time. Rename, overwrite or delete a saved car. |
| **Vehicle Extras** | **Appearance**: dirt, keep clean, headlights, indicators, interior light, hide neons, silent siren, doors, windows, wheelies. **Damage**: engine, body and fuel tank health, no dents, wheels / lights / parts stay on, fuel tank protected, and ways to break it. |
| **Auto-Drive** (EXP) | Your character drives you to your waypoint, or around the city, with the game's own driving AI. Four driving styles, a speed limit; press accelerate or brake to take over. |
| **Shops** | Repair shops and specialist shops (customs, motorcycles, marinas, hangars), nearest first or by town. Teleports you with your vehicle and lands you on the ground (or the water). **Shop for This Vehicle** picks the right kind for what you're driving. |
| **Field of View** (EXP) | A wider or narrower camera, done inside the game's own camera so it never lags. Game build 1.0.2.1 only. |
| **About** | Version, an update check (off until you use it), report a problem, credits. |

Switches and values are kept between sessions (Kerosene's saved values). *Turn Everything Off* switches its effects off.

## Install

Download `CookieAddons-<version>-addon.zip` from a [Cookie Trainer release](https://github.com/sn7d/Cookie-Trainer/releases)
(or its own release, titled **Addon: Cookie Addons**, tag `addon-v<version>`), and copy `mods\CookieAddons.asi` into your mods folder, next to `Kerosene.asi`. Needs Kerosene 0.10.0 or later. Full
steps: [release/INSTALL-CookieAddons.txt](../../release/INSTALL-CookieAddons.txt).

## Build

Double-click `build.bat` (Visual Studio 2022 or newer with *Desktop development with C++*). It uses the ViceHook SDK in
`..\..\sdk\vicehook` and writes `CookieAddons.asi` here. `release.bat` at the top builds it too, into
`dist\CookieAddons-<version>-addon.zip`, and GitHub's build attaches that zip to every Cookie Trainer release and
publishes it as a release of its own (`addon-v<version>`).

The shops and the vehicle categories come from Cookie Trainer's `data\locations.txt` and `data\vehicles.txt`; after
changing those, run `python3 tools/gen_cookie_addons_data.py` to remake `cookie_addons_data.inc`. The simulator
(`tests/sim/run_sim.sh`) loads Cookie Addons as an addon and checks every page (`tests/sim/cookie_addons_test.cpp`).

## Credits

By Cookiecodes ([sn7d](https://github.com/sn7d)), from Cookie Trainer. Field of View hooks the spot in the game's camera
code found by [ChuangHoward902](https://github.com/ChuangHoward902)
([first-person-native](https://github.com/ChuangHoward902/first-person-native), MIT). The teleport landing follows
Kerosene's, and the addon API is Kerosene's, by [NaVAWU](https://github.com/NaVAWU)
([Kerosene pull request #30](https://github.com/ACDevkit/Kerosene/pull/30)); Kerosene by
[ACDevkit](https://github.com/ACDevkit) and its contributors (MIT). Shop places from the GTA VI Landmarks Data
(CC BY 4.0, gtadb.org and contributors). MIT License, like Cookie Trainer.
