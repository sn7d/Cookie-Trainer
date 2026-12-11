// Cookie Trainer - Menu settings, diagnostics, about. Settings live in CookieTrainer\settings.ini.
//
// Translations (Kerosene 0.10.0): Menu Settings > Language, by xuanwoa (github.com/xuanwoa, Kerosene pull request #15).
#include "cookietrainer.h"

extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }
int g_waiting = -1;  // the hotkey waiting for a key press (Menu Settings > Hotkeys), or -1
int g_languageChoice = 0;

struct NativeCheck { const char* feature; const char* name; uint64_t id; };
// The natives each feature group stands on, checked with nativeExists in the running game.
const NativeCheck kChecks[] = {
    {"Spawner", "spawnVehicle (ViceHook)", 0},
    {"Spawner", "IS_MODEL_A_VEHICLE", 0xD21824F5CAB09D98ull},
    {"Spawner", "SET_PED_INTO_VEHICLE", 0x61E3F9C208A4F29Dull},
    {"Spawner", "DELETE_VEHICLE", 0x73B58F071DF56F62ull},
    {"Vehicle", "SET_VEHICLE_FIXED", 0x562E51A9867EED7Dull},
    {"Vehicle", "SET_VEHICLE_CHEAT_POWER_INCREASE", 0xAD41E5E73182066Bull},
    {"Vehicle", "MODIFY_VEHICLE_TOP_SPEED", 0x8B353295CA526C73ull},
    {"Vehicle", "GET_ENTITY_SPEED (speedometer)", 0x5ACC207E04945AEFull},
    {"Model", "SET_PLAYER_MODEL", 0x895CEAF912BFC7FFull},
    {"Model", "IS_MODEL_A_PED", 0x292E82253C0F6216ull},
    {"Story", "_CREATE_PERSISTENT_CHARACTER", 0x9A7C26AEB0891C98ull},
    {"NPC", "GET_PED_NEARBY_PEDS", 0x8173B594DC070A03ull},
    {"NPC", "GET_CLOSEST_PED", 0x58807E9B3CC54789ull},
    {"NPC", "GET_SCREEN_COORD_FROM_WORLD_COORD", 0x3374F13934AF2850ull},
    {"NPC", "TASK_COMBAT_PED", 0xF8453B7B0E991B7Bull},
    {"NPC", "TASK_FLEE_PED", 0x9202831602BAE8A5ull},
    {"NPC", "_GIVE_WEAPON_COLLECTION_TO_PED", 0x338DA2FB7665FB50ull},
    {"Weapons", "VI_GIVE_ITEM_TO_PED_ASYNC", 0xF6B90B9A3B4F8493ull},
    {"Weapons", "IS_PED_CARRYING_WEAPON (loadouts)", 0x2BD74AAD0D65E791ull},
    {"Weapons", "_REMOVE_PED_WEAPONS_OF_TYPE (loadouts)", 0xEA2BB98924C11E6Cull},
    {"Freecam", "CREATE_CAMERA", 0x15B993B9A8320786ull},
    {"Freecam", "RENDER_SCRIPT_CAMS", 0x1B6BD1B0CCD7EE98ull},
    {"World", "SET_TIME_SCALE", 0xAF7AB7A9697D509Full},
    {"World", "SET_WEATHER_TYPE", 0x01F6A4A5A6E8B0E5ull},
    {"World", "_SET_WEATHER_TYPE_FROZEN (Keep This Weather)", 0x247EEB5028B53208ull},
    {"World", "_GET_FORCED_WEATHER", 0x0A2C87B322A9F541ull},
    {"World", "CLEAR_AREA", 0x15882A4EC477D569ull},
};
}  // namespace

void load() {
    util::Ini ini;
    ini.load(path());
    i18n::setLanguage(ini.get("language", "en-US"));
    ui::Settings& s = ui::settings;
    s.language = i18n::language();
    s.x = std::max(0.f, std::min(0.75f, ini.getf("menu_x", s.x)));
    s.y = std::max(0.f, std::min(0.40f, ini.getf("menu_y", s.y)));
    s.width = std::max(0.20f, std::min(0.40f, ini.getf("menu_width", s.width)));
    s.textScale = std::max(0.8f, std::min(1.3f, ini.getf("text_size", s.textScale)));
    s.sizeScale = std::max(0.8f, std::min(1.3f, ini.getf("menu_size", s.sizeScale)));
    ui::reloadThemes();
    s.accent = std::max(0, std::min(ui::themeCount() - 1, ini.geti("accent", s.accent)));
    if (int t = ui::themeByFile(ini.get("theme_file")); t >= 0) s.accent = t;  // custom themes are kept by file name
    else if (s.accent >= ui::builtinThemeCount()) s.accent = ui::kDefaultTheme;  // Flip Phone (12, removed in 1.0.2) or a lost file
    s.showLogo = ini.geti("show_logo", s.showLogo) != 0;
    s.snow = ini.geti("snow", s.snow) != 0;
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.pricedown = ini.geti("pricedown_headings", s.pricedown) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    s.remember = ini.geti("remember_toggles", s.remember) != 0;
    s.checkUpdates = ini.geti("check_updates", s.checkUpdates) != 0;
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        s.keys[i] = (v.empty() || v == "auto") ? 0 : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Cookie Trainer can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (!s.keys[i] || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", ui::hotkeyLabel(h), was.c_str(), who.c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    addons::readSettings(ini);
    // Clean recording mode always starts off, so a fresh game never hides the menu's notifications.
}

void save() {
    util::Ini ini;
    ini.load(path());  // keep keys other modules store here (freecam_cam_hash)
    const ui::Settings& s = ui::settings;
    ini.setf("menu_x", s.x);
    ini.setf("menu_y", s.y);
    ini.setf("menu_width", s.width);
    ini.setf("text_size", s.textScale);
    ini.setf("menu_size", s.sizeScale);
    ini.seti("accent", s.accent);
    ini.set("theme_file", ui::themeFile(s.accent));
    ini.seti("show_logo", s.showLogo);
    ini.seti("snow", s.snow);
    ini.seti("show_hints", s.showHints);
    ini.seti("pricedown_headings", s.pricedown);
    ini.set("language", s.language.empty() ? "en-US" : s.language);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    ini.seti("remember_toggles", s.remember);
    ini.seti("check_updates", s.checkUpdates);
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)
        ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] ? ui::keyName(s.keys[i]) : std::string("auto"));
    addons::writeSettings(ini);
    ini.save(path(), "# Cookie Trainer settings (written by the menu; safe to edit while the game is closed)\n"
                     "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key): F1-F12, Home, End, Page Up, Page Down, Delete,\n"
                     "# Num *, Num /, Num -, Num +, Scroll Lock, Pause, or auto (F7/F8/F9/F11/F5; F6/F10/F9/F11/F5 under darner;\n"
                     "# F4/F3/F1/F11/F12 under larp; F5/F8/Home/F11/F12 under Nerr; F4/F2/Home/F11/End under MiniXS;\n"
                     "# F4/F3/F2/F11/F12 under Vodka). Not the emulator's own keys: darner F1-F3/F7/F8, larp F2/F5-F10,\n"
                     "# Nerr F1-F4/F6/F7/F9/F10, MiniXS F1/F3/F5-F8/F10/F12, Vodka F5-F10.\n");
}

int buildMenu() {
    int id = ui::create("Menu Settings", "menu_settings");
    int diag = ui::create("Diagnostics", "diagnostics");
    int about = ui::create("About", "about");
    int keysM = ui::create("Hotkeys", "hotkeys");
    const int profilesM = profiles::buildMenu();
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    g_languageChoice = s.language == "zh-CN" ? 1 : 0;
    auto persist = [] { save(); };

    ui::get(id)
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.40f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        .real("Menu Size", &s.sizeScale, 0.8f, 1.3f, 0.05f, "x%.2f", "The height of the rows, header and footer, on top of "
              "the theme's own (x1.00). Bigger rows are easier to read from the couch; smaller ones fit more on screen.", persist)
        .real("Text Size", &s.textScale, 0.8f, 1.3f, 0.05f, "x%.2f", "The size of all the menu's text, on top of the "
              "theme's own (x1.00). Smaller text fits long names (shops, vehicles) without cutting them off.", persist)
        .list("Theme", &s.accent, accents, "How the whole menu looks. Cookie Trainer's own: Cookie Box (a bakery box), Receipt (a till "
              "receipt), Tabloid (a gossip magazine), Trainer Facts (a nutrition label), Highway (a road sign) and Case "
              "File (a police file). The classic ones are dark with a neon colour; Christmas (Limited) adds snow. "
              "Your own: drop a .ini file in CookieTrainer\\themes and it's listed here (see themes\\README.txt).", persist)
        .action("Reload Themes", "Re-scan CookieTrainer\\themes for theme files (also done every time the menu opens).", [] {
            int n = ui::reloadThemes();
            util::notify("%d custom theme%s found", n, n == 1 ? "" : "s");
        })
        .toggle("Remember Toggles", &s.remember, "Your options come back as you left them the next time you play: god mode, "
                "vehicle and weapon options, ESP, field of view and the rest. Saved in settings.ini within 2 s of a change; "
                "put back 5 s after your character appears. Never brought back: noclip, freecam, Ghost, freeze, riot, the "
                "world and time settings, the wardrobe and the mission rows.", [] { save(); keep::save(); })
        .val([] { return util::fmt("%d options", keep::count()); })
        .toggle("Show Logo Banner", &s.showLogo, "The Cookie Trainer banner (CookieTrainer\\banner.png) in the header, or the drawn wordmark.", persist)
        .toggle("Snow", &s.snow, "Falling snow in the banner on the Christmas theme (and custom themes with snow=1). Off: the menu is completely still while you aren't moving through it.", persist)
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Pricedown Headings", &s.pricedown, "Page titles in the GTA Pricedown font. Off: the overlay's Segoe UI.", persist)
        .list("Language", &g_languageChoice, i18n::languages(), "Saved to settings.ini; reload the plugin for the new language to take effect.", [] {
            ui::settings.language = g_languageChoice == 1 ? "zh-CN" : "en-US";
            save();
            util::notify("Language saved: %s. Reload Cookie Trainer to apply it.", ui::settings.language.c_str());
        })
        .real("Text Vertical Nudge", &s.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f", "Raise or lower text inside its rows if it sits off-centre on your setup.", persist)
        .toggle("Experimental Options", &s.experimental,
                "EXP options are built on natives whose GTA VI arguments aren't confirmed in game yet. Off: they're locked.", persist)
        .toggle("Clean Recording Mode", &s.cleanMode,
                "For OBS: while the menu is closed, Cookie Trainer draws nothing (no marker, freecam bar or notifications). Hotkey: see Hotkeys.")
        .link("Profiles", profilesM, "Save your menu settings, favorites and remembered options under a name, and switch "
              "between them (one for playing, one for filming...).")
        .toggle("Check for Updates at Start", &s.checkUpdates, "Once per start, ask GitHub for the latest Cookie Trainer "
                "release and say so if there's a newer one. One request to api.github.com; nothing about you or your game "
                "is sent. Off by default.", persist)
        .action("Show Tour Again", "The Quick Tour from your first start: opening the menu, moving around, "
                "favorites, search, and picking a theme.", [] { tour::show(); })
        .link("Hotkeys", keysM, "The keys that open the menu, toggle clean recording, Ghost Observer, Noclip and First Person. Press one, then the new key.")
        .link("Diagnostics", diag, "What this game build supports, checked live.")
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the CookieTrainer folder.", [] {
            models::load();
            bookmarks::load();
            favorites::load();
            search::invalidate();
            locations::load();
            util::notify("Data files reloaded");
            addons::event(KEROSENE_EVENT_DATA_RELOADED);
        })
        .action("Turn Everything Off", "Switch off every Cookie Trainer effect: player, world, visuals, NPC, freecam, noclip.", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            firstperson::off();
            player::reset();
            world::reset();
            visuals::reset();
            npc::reset();
            util::notify("All Cookie Trainer effects off");
            addons::event(KEROSENE_EVENT_EFFECTS_OFF);
        })
        .action("Reset UI", "Default position, size and colours.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) ui::settings.keys[i] = keep.keys[i];  // Hotkeys has its own reset
            save();
            util::notify("Menu UI reset");
        })
        .action("Unload Cookie Trainer", "Turns everything off and ignores the menu key until the game restarts (or ViceHook's Insert reload).", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            firstperson::off();
            player::reset();
            world::reset();
            visuals::reset();
            npc::reset();
            bodyshape::off();
            addons::shutdown();
            ui::close();
            g_unloaded = true;
            util::notify("Cookie Trainer unloaded");
        })
        .link("About", about, "Version, credits and licences.");

    // Hotkeys: press a row, then the new key (Esc cancels). Two hotkeys can't share a key.
    ui::get(keysM).rebuild = [](ui::Menu& m) {
        for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
            const ui::Hotkey h = ui::Hotkey(i);
            m.action(ui::hotkeyLabel(h),
                     "Press this, then the key you want: F1-F12, Home, End, Page Up/Down, Delete, numpad * / - +, Scroll Lock "
                     "or Pause. Esc cancels.",
                     [h] {
                         g_waiting = int(h);
                         ui::refresh();
                         ui::captureKey([h](int vk) {
                             g_waiting = -1;
                             if (!vk) {
                                 util::notify("%s unchanged", ui::hotkeyLabel(h));
                                 return ui::refresh();
                             }
                             std::string who;
                             if (ui::reservedKey(vk, &who)) {
                                 util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), who.c_str());
                                 return ui::refresh();
                             }
                             // A key you picked for another hotkey: change that one first. One an automatic hotkey has:
                             // that one moves to a spare key.
                             int moved = -1;
                             for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
                                 if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
                                 if (ui::settings.keys[j]) {
                                     util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(),
                                                  ui::hotkeyLabel(ui::Hotkey(j)));
                                     return ui::refresh();
                                 }
                                 moved = j;
                             }
                             ui::settings.keys[int(h)] = vk;
                             save();
                             if (moved >= 0)
                                 util::notify("%s: %s (%s moves to %s)", ui::hotkeyLabel(h), ui::keyName(vk).c_str(),
                                              ui::hotkeyLabel(ui::Hotkey(moved)), ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str());
                             else
                                 util::notify("%s: %s", ui::hotkeyLabel(h), ui::keyName(vk).c_str());
                             ui::refresh();
                         });
                     })
                .val([h] {
                    if (g_waiting == int(h) && ui::capturingKey()) return std::string("Press a key...");
                    const std::string name = ui::keyName(ui::hotkey(h));
                    return ui::settings.keys[int(h)] ? name : name + " (auto)";
                });
        }
        m.action("Reset Hotkeys", "Back to automatic: F7 / F8 / F9 / F11 / F5 under VIctory, F6 / F10 / F9 / F11 / F5 under darner (it uses F7 and F8), "
                 "F4 / F3 / F1 / F11 / F12 under larp (it uses F5 to F10), F5 / F8 / Home / F11 / F12 under Nerr, "
                 "F4 / F2 / Home / F11 / End under MiniXS, and F4 / F3 / F2 / F11 / F12 under Vodka.", [] {
                for (int& k : ui::settings.keys) k = 0;
                save();
                util::notify("Hotkeys reset: %s / %s / %s / %s / %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::CleanMode)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::FirstPerson)).c_str());
                ui::refresh();
            })
            .info("Pad", "On a pad the menu opens with RB + d-pad left (R1 + left on PlayStation). Not changeable.",
                  [] { return std::string("RB + Left"); })
            .info("Emulator", "The automatic keys depend on it: darner uses F1-F3, F7 and F8 for its own menus; larp F5 (force on foot), F6 (mouse), "
                  "F7 (first person), F8 (camera auto-center), F9 and F10 (GIMZZY's build F2 too); Nerr F1-F4, F6, F7, F9 and F10; "
                  "MiniXS F1, F3, F5-F8, F10 and F12; Vodka F5 to F10 (on foot, cursor, first person, camera, HUD, menu). Those keys can't be hotkeys.",
                  [] { return std::string(ui::layerName()); });
    };

    ui::get(diag).rebuild = [](ui::Menu& m) {
        m.info("Cookie Trainer", "Plugin version.", [] { return std::string("v" COOKIETRAINER_VERSION_STRING); })
            .info("Game Build", "Cookie Trainer was built and checked against " COOKIETRAINER_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == COOKIETRAINER_GAME_BUILD ? std::string(COOKIETRAINER_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .info("One Copy Check", "Only one copy of Cookie Trainer runs a game: any other copy in the mods folder waits (or, if it's Kerosene or "
                  "a copy older than Kerosene 0.9.1, is stopped and named in a notification), so nothing happens twice.", [] { return instance::status(); })
            .info("Vehicle Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return i18n::tr(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? i18n::tr(jobs::current()) : i18n::tr("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the game itself reads "
                  "(game build 1.0.2.1). Without it they go by weapon group.", [] {
                std::string why;
                return carry::supported(&why) ? std::string("read from the game") : "by weapon group (" + why + ")";
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", c.feature, c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return i18n::tr(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    ui::get(about)
        .info("Cookie Trainer", "A story-mode menu for GTA VI, built on the ViceHook SDK.", [] { return std::string("v" COOKIETRAINER_VERSION_STRING); })
        .info("Based On", "Based on Kerosene by ACDevkit (MIT): github.com/ACDevkit/Kerosene. Cookie Trainer keeps Kerosene's "
              "game code and adds its own look and features. Thank you to ACDevkit and the Kerosene contributors.",
              [] { return std::string(COOKIETRAINER_BASED_ON); })
        .info("Target", "", [] { return std::string(COOKIETRAINER_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Translation", "Simplified Chinese and the translation system: xuanwoa (github.com/xuanwoa), Kerosene pull request #15, with wangziyi12939.")
        .info("Wardrobe for Any Ped", "The CMetaPed load-and-equip path: nvianin (github.com/nvianin), Kerosene issue #1.")
        .info("Character Looks", "dschmidt10 (github.com/dschmidt10), Kerosene pull request #26, after the Protagonist Swap Mod (github.com/Sweet-Victory).")
        .info("No Ragdoll", "Explosion-proof hold and high-fall recovery: lemonteaau (github.com/lemonteaau), Kerosene pull request #16.")
        .info("Take Off Everything", "The game's MetaPed removal routine: arcalone (github.com/arcalone), Kerosene issue #13.")
        .info("Addons", "The addon API and the Addons page: NaVAWU (github.com/NaVAWU), Kerosene pull request #30.")
        .info("Vodka and NPCs", "The Vodka port, Play as Nearest NPC, Saved Character Looks, Select Nearest Ped, Unlimited Focus and the "
              "idea of Saved NPCs: woxa99 (github.com/woxa99), Kerosene pull request #20.")
        .info("Focus", "Refill Focus and the special-ability natives behind Unlimited Focus, checked in game: Gamen0ut (github.com/Gamen0ut), "
              "Kerosene pull request #56.")
        .info("Fuel and No Key", "No Key Needed, Unlock (No Key), Refuel and Infinite Fuel: Gamen0ut, Kerosene pull request #54, after "
              "oakboat/gta6master and VISE (both MIT).")
        .info("Criminal Profile", "The temperament score and its setter: lixiangwuxian (github.com/lixiangwuxian), Kerosene pull request #35. "
              "Irredeemable and the lock: Gamen0ut, Kerosene pull request #55.")
        .info("Relationship", "Set past the story's range, with a lock: Gamen0ut, Kerosene pull request #57, after oakboat/gta6master (MIT).")
        .info("Wanted and Money Locks", "Six stars, Lock Wanted Level, Lock Cash and Lock BuckMe: Gamen0ut, Kerosene pull request #58.")
        .info("Reveal Map", "The game's one fog map, found in the running game: Kyuhl (github.com/Kyuhl), Kerosene pull request #48.")
        .info("Add Cash from $0", "Paying the character you control through the game's own transaction: the method from worldsmith by "
              "worldsmithh and the worldsmith contributors (GPL-3.0-or-later, used as research, no code taken), the 1.0.2.1 addresses "
              "found by woxa99. The code is Kerosene's own.")
        .info("Body Shape", "Modmee Character Editor by Modmee (github.com/Modmee), used with permission, on research by KLVS and Z-ROX; "
              "body control names from SixNG by holdmysocks and OpenVI by TheoBIET.")
        .info("Hotkeys under larp", "The menu off larp's F5 and F8, and keys of their own for Nerr and MiniXS: Marek-Codex "
              "(github.com/Marek-Codex), Kerosene pull request #49.")
        .info("Vehicle Mods", "Live custom paint from the game's own paint catalog, and nitrous: Marek-Codex, Kerosene pull request #23, "
              "after VISE by letilav0 (MIT).")
        .info("SDL 3", "In the larp zip, for larp builds without one: the official SDL3.dll (zlib licence), libsdl.org.")
        .info("Offline Only", "Story mode only. Cookie Trainer never touches online play.");
    return id;
}

}  // namespace settingsm
