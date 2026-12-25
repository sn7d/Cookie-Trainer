#!/bin/sh
# Runs Cookie Trainer against a simulated game (Linux, g++). Needs: a ViceHook checkout (VICEHOOK=path),
# /tmp/veh_names.txt and /tmp/kits.txt (the vehicle / ped-kit name lists; see tools/_gen_default_lists.py).
set -e
cd "$(dirname "$0")"
VICEHOOK=${VICEHOOK:-../../../vicehook}
python3 gen_native_db.py "$VICEHOOK/data/natives-1794606036.json"
g++ -std=c++17 -O1 -w -Ishim -I"$VICEHOOK/sdk/inc" -I../../src -I../../include sim.cpp menu_dump.cpp training_test.cpp hashspawn_test.cpp addons_test.cpp bodyshape_test.cpp cookie_addons_test.cpp  workshop_test.cpp hud_test.cpp noclip_test.cpp input_test.cpp events_test.cpp apitest_test.cpp services_test.cpp theme_test.cpp ../../addons/cookie-addons/cookie_addons.cpp ../../src/*.cpp -o sim -ldl
# Super Punch's hit rules (Kerosene 0.14.0, codeApe-7's #227): 1,440 approach angles on four vehicle lengths, damage
# sources, stale flags, body contact, grapples, slaps and riding.
g++ -std=c++17 -O1 -I"$VICEHOOK/sdk/inc" -I../../src punch_rules_test.cpp -o punch_rules_test && ./punch_rules_test
# Notifications sized for ultrawide screens (Kerosene 0.14.1, Paladin173's #334).
(
toast_test=$(mktemp)
trap 'rm -f -- "$toast_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../toast_layout_test.cpp -o "$toast_test"
"$toast_test"
)
# Vehicle Pictures: the game's own store, not a pack's patch layer (#308).
(
store_test=$(mktemp)
trap 'rm -f -- "$store_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../vpreview_store_test.cpp -o "$store_test"
"$store_test"
)
# ScooterBros (0.14.2, #257): the app's focus (10,000 selection changes).
(
scooter_test=$(mktemp)
trap 'rm -f -- "$scooter_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../scooter_focus_test.cpp -o "$scooter_test" && "$scooter_test"
)
# Mod Shop (0.14.2, #363, #146): Back to Stock's plan and part names without the game's text markup.
(
shop_test=$(mktemp)
trap 'rm -f -- "$shop_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../vehshop_stock_test.cpp -o "$shop_test" && "$shop_test"
)
# Menu input (0.14.2, #335): taps between two of ViceHook's key reads reach the menu, once.
(
tap_test=$(mktemp)
trap 'rm -f -- "$tap_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../tap_rescue_test.cpp -o "$tap_test" && "$tap_test"
)
# A number row's Left, Right and Enter with any range an addon gives it (0.15.0).
(
step_test=$(mktemp)
trap 'rm -f -- "$step_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../row_step_test.cpp -o "$step_test" && "$step_test"
)
# The d-pad keeps to the direction pressed first (0.14.5, #386): a roll onto Right while Down is held doesn't page.
(
axis_test=$(mktemp)
trap 'rm -f -- "$axis_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../dpad_axis_test.cpp -o "$axis_test" && "$axis_test"
)
# Auto Repair's hit watch (0.14.5, #384): a crash on an indestructible car is repaired once, nothing else is.
(
hit_test=$(mktemp)
trap 'rm -f -- "$hit_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../hit_watch_test.cpp -o "$hit_test" && "$hit_test"
)
# Body Armor by part of the body (0.14.5): torso, arm and leg pieces are worn together.
(
parts_test=$(mktemp)
trap 'rm -f -- "$parts_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../wear_parts_test.cpp -o "$parts_test" && "$parts_test"
)
# Delete This Theme on real folders (0.15.0, #315), and what it finishes at the next start.
(
theme_test=$(mktemp)
trap 'rm -f -- "$theme_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../theme_delete_test.cpp -o "$theme_test" && "$theme_test"
)
# Saved loadouts of any length, and the ones 0.14.5 cut read back (0.15.0, #413).
(
loadouts_test=$(mktemp)
trap 'rm -f -- "$loadouts_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../saved_loadouts_test.cpp -o "$loadouts_test" && "$loadouts_test"
)
# Which base part a gun wears, a unique variant hiding its parts (0.15.0, #413).
(
base_test=$(mktemp)
trap 'rm -f -- "$base_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../gun_base_test.cpp -o "$base_test" && "$base_test"
)
# The Main Menu under every page, so Back always leads out (0.15.0, #411).
(
stack_test=$(mktemp)
trap 'rm -f -- "$stack_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../menu_stack_test.cpp -o "$stack_test" && "$stack_test"
)
# A plane's boosts: off with the brake, back with the throttle (0.15.0, #404, #353).
(
plane_test=$(mktemp)
trap 'rm -f -- "$plane_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../plane_boost_test.cpp -o "$plane_test" && "$plane_test"
)
# Everyone Ignores You: whose reactions are blocked, who is calmed (0.15.0, #409).
(
ignore_test=$(mktemp)
trap 'rm -f -- "$ignore_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../ignore_you_test.cpp -o "$ignore_test" && "$ignore_test"
)
# Which pieces the game's purchase is tried for, and what a whole build dropped (0.15.0, #406, #407).
(
rules_test=$(mktemp)
trap 'rm -f -- "$rules_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../wardrobe_rules_test.cpp -o "$rules_test" && "$rules_test"
)
# A window message going round between Cookie Trainer's procedure and an overlay's (0.15.0, #385).
(
chain_test=$(mktemp)
trap 'rm -f -- "$chain_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../window_chain_test.cpp -o "$chain_test" && "$chain_test"
)
# Whose a left click in Spooner Mode is (0.15.0).
(
claim_test=$(mktemp)
trap 'rm -f -- "$claim_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../click_claim_test.cpp -o "$claim_test" && "$claim_test"
)
# Turning a camera with the mouse where the layer doesn't (0.15.0).
(
turn_test=$(mktemp)
trap 'rm -f -- "$turn_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../mouse_turn_test.cpp -o "$turn_test" && "$turn_test"
)
# How Cookie Trainer's cameras move, the same at every frame rate (0.15.0).
(
motion_test=$(mktemp)
trap 'rm -f -- "$motion_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../camera_motion_test.cpp -o "$motion_test" && "$motion_test"
)
# Picture cards for animals, weapons, items and props (0.14.2, #151): the tables, and with COOKIETRAINER_SIM_TTPF every picture.
(
pic_test=$(mktemp)
trap 'rm -f -- "$pic_test"' 0
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../picture_keys_test.cpp ../../src/ttpf.cpp -o "$pic_test" && "$pic_test"
)
rm -rf run && mkdir -p run/mods/CookieTrainer && cp -r ../../data/* run/mods/CookieTrainer/
COOKIETRAINER_SIM_ROOT="$PWD/run/" ./sim

# Kerosene's features, each in its own session (Remember Options and Kerosene's Auto Drive aren't in Cookie Trainer), and 0.11.1's Delete Current Vehicle.
fresh() { rm -rf "$1" && mkdir -p "$1/mods/CookieTrainer" && cp -r ../../data/* "$1/mods/CookieTrainer/"; }
fresh run_heat;     COOKIETRAINER_SIM_ROOT="$PWD/run_heat/" COOKIETRAINER_SIM_HEAT=1 ./sim
fresh run_health;   COOKIETRAINER_SIM_ROOT="$PWD/run_health/" COOKIETRAINER_SIM_HEALTH=1 ./sim
fresh run_jump;     COOKIETRAINER_SIM_ROOT="$PWD/run_jump/" COOKIETRAINER_SIM_JUMP=1 ./sim
fresh run_delete;   COOKIETRAINER_SIM_ROOT="$PWD/run_delete/" COOKIETRAINER_SIM_DELETE=1 ./sim
fresh run_new;      COOKIETRAINER_SIM_ROOT="$PWD/run_new/" COOKIETRAINER_SIM_NEW=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_new/" COOKIETRAINER_SIM_NEW=2 ./sim
fresh run_grip;     COOKIETRAINER_SIM_ROOT="$PWD/run_grip/" COOKIETRAINER_SIM_GRIP=1 ./sim
fresh run_vjump;    COOKIETRAINER_SIM_ROOT="$PWD/run_vjump/" COOKIETRAINER_SIM_VJUMP=1 ./sim
fresh run_padkeys;  COOKIETRAINER_SIM_ROOT="$PWD/run_padkeys/" COOKIETRAINER_SIM_PADKEYS=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_padkeys/" COOKIETRAINER_SIM_PADKEYS=2 ./sim
fresh run_keybinds; COOKIETRAINER_SIM_ROOT="$PWD/run_keybinds/" COOKIETRAINER_SIM_KEYBINDS=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_keybinds/" COOKIETRAINER_SIM_KEYBINDS=2 ./sim
# Kerosene 0.12.0's Training Levels and Spawn by Hash: two sessions each, the second under MiniXS's keys.
fresh run_training; COOKIETRAINER_SIM_ROOT="$PWD/run_training/" COOKIETRAINER_SIM_TRAINING=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_training/" COOKIETRAINER_SIM_LAYER=minixs COOKIETRAINER_SIM_TRAINING=2 ./sim
fresh run_hash;     COOKIETRAINER_SIM_ROOT="$PWD/run_hash/" COOKIETRAINER_SIM_HASH=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_hash/" COOKIETRAINER_SIM_LAYER=minixs COOKIETRAINER_SIM_HASH=2 ./sim
# Kerosene 0.13.0 (Cookie Trainer 1.5.0): text boxes, Search All and Favorites (two sessions on one folder), the weapon
# catalog (#17), the Item Spawner (#17), Cookie Trainer's favorites.txt brought over (two sessions), Customize Weapons
# (#195), and Fix Game Weather on a stand-in game image; then
# Fix Game Weather again with Snow on the Ground built in, as a lab build has it (-DCOOKIETRAINER_SNOW_GROUND).
fresh run_quick;    COOKIETRAINER_SIM_ROOT="$PWD/run_quick/" COOKIETRAINER_SIM_QUICK=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_quick/" COOKIETRAINER_SIM_QUICK=2 ./sim
fresh run_weapons;  COOKIETRAINER_SIM_ROOT="$PWD/run_weapons/" COOKIETRAINER_SIM_WEAPONS=1 ./sim
fresh run_items;    COOKIETRAINER_SIM_ROOT="$PWD/run_items/" COOKIETRAINER_SIM_ITEMS=1 ./sim
fresh run_favimport; COOKIETRAINER_SIM_ROOT="$PWD/run_favimport/" COOKIETRAINER_SIM_FAVIMPORT=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_favimport/" COOKIETRAINER_SIM_FAVIMPORT=2 ./sim
fresh run_wmods;    COOKIETRAINER_SIM_ROOT="$PWD/run_wmods/" COOKIETRAINER_SIM_WMODS=1 ./sim
fresh run_wfix;     COOKIETRAINER_SIM_ROOT="$PWD/run_wfix/" COOKIETRAINER_SIM_WFIX=1 ./sim
g++ -std=c++17 -O1 -w -DCOOKIETRAINER_SNOW_GROUND -Ishim -I"$VICEHOOK/sdk/inc" -I../../src -I../../include sim.cpp menu_dump.cpp training_test.cpp hashspawn_test.cpp addons_test.cpp bodyshape_test.cpp cookie_addons_test.cpp workshop_test.cpp hud_test.cpp noclip_test.cpp input_test.cpp events_test.cpp apitest_test.cpp services_test.cpp theme_test.cpp ../../addons/cookie-addons/cookie_addons.cpp ../../src/*.cpp -o sim_ground -ldl
fresh run_wfix;     COOKIETRAINER_SIM_ROOT="$PWD/run_wfix/" COOKIETRAINER_SIM_WFIX=1 ./sim_ground
rm -f sim_ground
# Kerosene 0.14.0 (Cookie Trainer 1.6.0): Sprint Indoors (Daniel210191's #296) and No Restricted Areas' page
# (artinMirzay's #290); Locations on the street beside a building, hotels at their door (MaximiliumM's #84); and
# Drivetrain & Sound (Daniel210191's #211): its menu, kept settings and a restart after restoring defaults, then its own tests.
fresh run_indoor;   COOKIETRAINER_SIM_ROOT="$PWD/run_indoor/" COOKIETRAINER_SIM_INDOOR=1 ./sim
fresh run_tp;       COOKIETRAINER_SIM_ROOT="$PWD/run_tp/" COOKIETRAINER_SIM_TP=1 ./sim
command -v python3 >/dev/null 2>&1 && (cd ../.. && python3 -m unittest tests/tools/test_gen_surveyed.py)
fresh run_drivetrain
COOKIETRAINER_SIM_ROOT="$PWD/run_drivetrain/" COOKIETRAINER_SIM_DRIVETRAIN=1 ./sim
COOKIETRAINER_SIM_ROOT="$PWD/run_drivetrain/" COOKIETRAINER_SIM_DRIVETRAIN=2 ./sim
COOKIETRAINER_SIM_ROOT="$PWD/run_drivetrain/" COOKIETRAINER_SIM_DRIVETRAIN=3 ./sim
for test in drivetrain_stability_test drivetrain_wheelbrake_test drivetrain_esc_throttle_test \
    drivetrain_native_lift_test drivetrain_lift_lifetime_test drivetrain_lift_preview_test drivetrain_lift_flames_test \
    drivetrain_manual_compare_test drivetrain_asr_test drivetrain_transitions_test drivetrain_rpm_test drivetrain_instruments_test \
    drivetrain_boost_test drivetrain_fuel_test drivetrain_tuning_test drivetrain_stop_test drivetrain_power_test drivetrain_test \
    launch_release_test drivetrain_hud_test drivetrain_routes_test; do
    g++ -std=c++17 -O2 -Wall -Wextra -Werror "../$test.cpp" -o "run_drivetrain/$test"
    "run_drivetrain/$test"
done
g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread ../wheel_probe_test.cpp -o run_drivetrain/wheel_probe_test
run_drivetrain/wheel_probe_test
# The update check: what GitHub answers, and what the menu does with it.
for m in newer:v99.0.0-alpha same:v1.5.0-alpha older:v1.4.1-alpha none: junk:latest off:v99.0.0-alpha; do
  fresh run_update; COOKIETRAINER_SIM_ROOT="$PWD/run_update/" COOKIETRAINER_SIM_UPDATE="${m%%:*}" COOKIETRAINER_SIM_LATEST="${m#*:}" ./sim
done
# Mod Shop, Saved Vehicles, Brake Power, versions (0.11.1).
fresh run_shop
COOKIETRAINER_SIM_ROOT="$PWD/run_shop/" COOKIETRAINER_SIM_SHOP=1 ./sim
# Kerosene 0.12.1 (Cookie Trainer 1.4.1): Aim Assist (selebate's #29), then a second start on the same folder.
fresh run_aim;      COOKIETRAINER_SIM_ROOT="$PWD/run_aim/" COOKIETRAINER_SIM_AIM=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_aim/" COOKIETRAINER_SIM_AIM=2 ./sim
# Linux (wine.cpp, herabel's #42 and To0wnn's #38): Windows, Gamescope (UseTakeFocus unset and set), Wayland (two starts) and Proton's Wayland driver.
for mode in windows gamescope gamescope-set wayland driver; do
  fresh run_wine;   COOKIETRAINER_SIM_ROOT="$PWD/run_wine/" COOKIETRAINER_SIM_WINE_RUN=$mode ./sim
  if [ "$mode" = wayland ]; then COOKIETRAINER_SIM_ROOT="$PWD/run_wine/" COOKIETRAINER_SIM_WINE_RUN=$mode COOKIETRAINER_SIM_WINE_SECOND=1 ./sim; fi
done
# No Vehicle Ejection (#161): switched on on a bike, a restart, then off while mounted.
fresh run_ejection; COOKIETRAINER_SIM_ROOT="$PWD/run_ejection/" COOKIETRAINER_SIM_EJECTION=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_ejection/" COOKIETRAINER_SIM_EJECTION=2 ./sim
# Remove All Ammo through the ammo records (#120): a fake weapon pool in memory.
fresh run_ammo;     COOKIETRAINER_SIM_ROOT="$PWD/run_ammo/" COOKIETRAINER_SIM_AMMO=1 ./sim
# Vehicle Pictures (Kerosene 0.13.0): the game's own pictures, when its store is there (COOKIETRAINER_SIM_TTPF, else skipped).
fresh run_vpic;     COOKIETRAINER_SIM_ROOT="$PWD/run_vpic/" COOKIETRAINER_SIM_VPIC=1 ./sim
# Kerosene 0.13.5 (Cookie Trainer 1.5.5): HUD widgets, addon hotkeys and input, events, services and dependencies (addon
# API 1.3): fake addons that draw, read and keep input, hear the game (through a stand-in for ViceHook's event bus) and
# each other, need each other and call each other's services; and examples/api-test-addon, run as it is.
# examples/library-addon (Wallet and Bounties), built as they are, for the services run to load.
# ScooterBros (Kerosene 0.14.2, Daniel210191's #257): the phone card and its settings, on a fresh folder (the same store).
fresh run_vpic;     COOKIETRAINER_SIM_ROOT="$PWD/run_vpic/" COOKIETRAINER_SIM_VPIC=1 COOKIETRAINER_SIM_SCOOTER=1 ./sim
# Saved outfit names (Kerosene 0.14.5, #319, #372), in a fresh folder.
fresh run_outfits;  COOKIETRAINER_SIM_ROOT="$PWD/run_outfits/" COOKIETRAINER_SIM_OUTFITS=1 ./sim
# Kerosene 0.15.0 (Cookie Trainer 1.7.0): Always Shoeless (#194), and Num + / Num - in Noclip (#171).
fresh run_shoeless; COOKIETRAINER_SIM_ROOT="$PWD/run_shoeless/" COOKIETRAINER_SIM_SHOELESS=1 ./sim
fresh run_noclip;   COOKIETRAINER_SIM_ROOT="$PWD/run_noclip/" COOKIETRAINER_SIM_NOCLIP=1 ./sim
for x in wallet bounties; do g++ -std=c++17 -O1 -shared -fPIC -I../../include ../../examples/library-addon/${x}_addon.cpp -o lib$x.so; done
export COOKIETRAINER_SIM_EXAMPLES="$PWD"
for m in HUD=1 HUD=2 INPUT=1 EVENTS=1 SERVICES=1 APITEST=1; do
  fresh run_api13;  env COOKIETRAINER_SIM_ROOT="$PWD/run_api13/" COOKIETRAINER_SIM_$m ./sim
done
# Themes (Kerosene 0.13.5): every built-in theme, the example themes and the style engine's test themes on six pages each
# (theme_*.txt; tools/theme_render.py draws them, tools/theme_compare.py compares two builds); the theme key list
# matches src/ui.cpp.
fresh run_theme;    COOKIETRAINER_SIM_ROOT="$PWD/run_theme/" COOKIETRAINER_SIM_THEME=1 ./sim
command -v python3 >/dev/null 2>&1 && python3 ../../tools/theme_keys.py --check
# The Workshop (Kerosene 0.13.5): a kerosene.gg made by Kerosene's publish tool (Node 18+), two sessions on one folder.
if command -v node >/dev/null 2>&1; then
  ws_fixture=$(mktemp -d)
  node workshop_fixture.mjs "$ws_fixture"
  fresh run_ws;     COOKIETRAINER_SIM_ROOT="$PWD/run_ws/" COOKIETRAINER_SIM_WORKSHOP_FIXTURE="$ws_fixture" COOKIETRAINER_SIM_WORKSHOP=1 ./sim
                    COOKIETRAINER_SIM_ROOT="$PWD/run_ws/" COOKIETRAINER_SIM_WORKSHOP_FIXTURE="$ws_fixture" COOKIETRAINER_SIM_WORKSHOP=2 ./sim
  rm -rf "$ws_fixture"
  node ../../tools/workshop/test.mjs
else
  echo "the Workshop run needs Node 18+: skipped"
fi
