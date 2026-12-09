#!/bin/sh
# Runs Cookie Trainer against a simulated game (Linux, g++). Needs: a ViceHook checkout (VICEHOOK=path),
# /tmp/veh_names.txt and /tmp/kits.txt (the vehicle / ped-kit name lists; see tools/_gen_default_lists.py).
set -e
cd "$(dirname "$0")"
VICEHOOK=${VICEHOOK:-../../../vicehook}
python3 gen_native_db.py "$VICEHOOK/data/natives-1794606036.json"
g++ -std=c++17 -O1 -w -Ishim -I"$VICEHOOK/sdk/inc" -I../../src -I../../include sim.cpp menu_dump.cpp addons_test.cpp bodyshape_test.cpp cookie_addons_test.cpp ../../addons/cookie-addons/cookie_addons.cpp ../../src/*.cpp -o sim
rm -rf run && mkdir -p run/mods/CookieTrainer && cp -r ../../data/* run/mods/CookieTrainer/
COOKIETRAINER_SIM_ROOT="$PWD/run/" ./sim
