// Cookie Trainer - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Cookie Trainer runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "cookietrainer.h"
#include "surface_grip.h"
#include "drivetrain.h"
#include "undo.h"
#include "vhx.h"

#include <chrono>

HMODULE g_module = nullptr;
bool g_unloaded = false;

// The version, where update.bat and install.bat /list read it from CookieTrainer.asi without loading it (older builds are
// read by their "v<version>" string). Kept in the file by the linker's /include below.
extern "C" {
extern const char cookietrainer_version_marker[];
const char cookietrainer_version_marker[] = "COOKIETRAINER-VERSION:" COOKIETRAINER_VERSION_STRING ":";
}
#ifdef _MSC_VER
#pragma comment(linker, "/include:cookietrainer_version_marker")
#endif

namespace {
// ---- Per-frame timings (0.11.1, settings.ini perf_log=1) -------------------------------------------------------------
// What each of Cookie Trainer's per-frame steps costs on the game's script thread, logged every 10 s (ViceHook.log, "perf:"):
// the whole frame's average and worst, and the five steps that took the most. Off: nothing is timed (one flag read a step).
namespace perf {
bool g_on = false;
struct Step { const char* name; double sum, worst; };
Step g_steps[64];
int g_count = 0;
double g_frameSum = 0, g_frameWorst = 0, g_since = -1;
int g_frames = 0;
std::chrono::steady_clock::time_point g_frameStart;
void addMs(const char* name, double ms) {
    for (int i = 0; i < g_count; ++i)
        if (g_steps[i].name == name) {
            g_steps[i].sum += ms;
            g_steps[i].worst = std::max(g_steps[i].worst, ms);
            return;
        }
    if (g_count < 64) g_steps[g_count++] = {name, ms, ms};
}
void add(const char* name, std::chrono::steady_clock::time_point t0) {
    addMs(name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}
void frameStart() { if (g_on) g_frameStart = std::chrono::steady_clock::now(); }
void frameEnd(double now) {
    if (!g_on) return;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_frameStart).count();
    g_frameSum += ms;
    g_frameWorst = std::max(g_frameWorst, ms);
    ++g_frames;
    if (g_since < 0) g_since = now;
    if (now - g_since < 10.0 || g_frames == 0) return;
    Step top[5] = {};
    for (int i = 0; i < g_count; ++i) {
        Step s = g_steps[i];
        for (int k = 0; k < 5; ++k)
            if (!top[k].name || s.sum > top[k].sum) std::swap(s, top[k]);
    }
    std::string line;
    for (const Step& t : top)
        if (t.name) line += util::fmt("%s%s %.3f ms avg, %.2f worst", line.empty() ? "" : "; ", t.name, t.sum / g_frames, t.worst);
    util::log("perf: %d frames in %.0f s (%.1f a second): Cookie Trainer %.3f ms a frame on average, %.2f ms at worst. Most: %s", g_frames,
              now - g_since, g_frames / (now - g_since), g_frameSum / g_frames, g_frameWorst, line.c_str());
    g_count = 0;
    g_frameSum = g_frameWorst = 0;
    g_frames = 0;
    g_since = now;
}
}  // namespace perf
#define PERF(name, call) \
    do { \
        if (!perf::g_on) { call; break; } \
        const auto perfT0_ = std::chrono::steady_clock::now(); \
        call; \
        perf::add(name, perfT0_); \
    } while (0)

void buildMenus() {
    const int home = ui::create("Main Menu", "main_menu");  // id 0: where the menu opens
    const int playerM = player::buildMenu();
    const int moneyM = player::buildMoney();
    const int wantedM = player::buildWanted();
    const int moveM = player::buildMovement();
    const int spawner = vehicles::buildSpawner();
    const int vopts = vehicles::buildOptions();
    const int weaponsM = weapons::buildMenu();
    const int pedM = peds::buildMenu();
    const int wardrobeM = wardrobe::buildMenu();
    const int animsM = anims::buildMenu();
    const int npcM = npc::buildMenu();
    const int guardsM = bodyguards::buildMenu();
    const int camM = freecam::buildMenu();
    const int locs = locations::buildMenu();
    const int marks = bookmarks::buildMenu();
    const int timeM = world::buildTime();
    const int worldM = world::buildWorld(timeM);
    const int visualsM = visuals::buildMenu();
    const int spoonerM = spooner::buildMenu();
    const int sandboxM = sandbox::buildMenu();
    const int mission = world::buildMission();
    const int addonsM = addons::buildMenu();
    const int workshopM = workshop::buildMenu();  // 0.13.5
    hud::buildMenu();                             // 0.13.5: Menu Settings > HUD Widgets (linked by settingsm)
    const int settingsM = settingsm::buildMenu();
    const int favM = favorites::buildMenu();      // Kerosene 0.13.0's Favorites (replaces Cookie Trainer's own since 1.1)
    const int searchM = search::buildMenu();      // Kerosene 0.13.0's Search All: last, so every page it searches exists
    tour::buildMenu();
    const int reportM = ui::create("Report a Problem", "main_menu");
    ui::get(reportM)
        .action("Open Issues on GitHub", "Opens Cookie Trainer's GitHub page for problems and ideas in your browser "
                "(github.com/sn7d/Cookie-Trainer/issues). Click New issue, say what you did, what happened and what you "
                "expected, and attach ViceHook.log from your mods folder: its [CookieTrainer] lines show what the menu did.",
                [] { if (util::openUrl("https://github.com/sn7d/Cookie-Trainer/issues")) util::notify("Opened GitHub in your browser"); })
        .action("Open the GitHub Page", "Opens Cookie Trainer's GitHub page in your browser (github.com/sn7d/Cookie-Trainer): "
                "the code, the releases to download and the changelog.",
                [] { if (util::openUrl("https://github.com/sn7d/Cookie-Trainer")) util::notify("Opened GitHub in your browser"); })
        .info("Your Version", "Put this in your report, with your emulator (VIctory, foxhound, Ocean Drive, darner or larp).",
              [] { return std::string(COOKIETRAINER_VERSION_STRING); })
        .info("Log File", "ViceHook.log in your mods folder (beside CookieTrainer.asi). Attach it to your report.",
              [] { return std::string("ViceHook.log"); });

    ui::get(pedM).link("Animations", animsM, "Every scenario animation in the game, on you or the people around you.");
    ui::get(camM).link("Saved Locations", bookmarks::listMenu(), "Your bookmarks: save where you stand or where the freecam is, and teleport back later.");
    // The main menu, by what you're doing: you, your stuff, getting around, other people, the world, the menu.
    ui::get(home)
        .link("Search All", searchM, "Find anything as you type: every option and page, plus vehicles, peds, animations, "
              "weapons, items and places. Use a result right there or press Right to go to it. / opens it from anywhere in "
              "the menu.", [] { search::beginTyping(); })
        .icon("search").markNew("1.5.0")
        .link("Favorites", favM, "Your own shortlist of up to 50 options and pages, plus favorite vehicles, peds, weapons, "
              "items, places and animations. Space (X on a pad) or = adds or removes the option you're on; Shift+= the page.")
        .icon("star").val([] { const int n = favorites::count() + favorites::thingTotal(); return n ? util::fmt("%d", n) : std::string(); })
        .markNew("1.5.0")
        .link("Player", playerM, "Keep yourself alive and out of sight: god mode, invisible, freeze, heal, no ragdoll, your Criminal Profile and Relationship.").icon("player")
        .link("Cash / BuckMe", moneyM, "See and change the cash in your wallet and the money in your BuckMe bank account, add cash even from $0, and lock either amount.").icon("money")
        .link("Wanted Level", wantedM, "Never wanted, police ignore you, clear your stars, set exactly how many you have (up to 6) or lock them.").icon("wanted")
        .link("Movement", moveM, "Noclip through walls, run faster, sprint without getting tired, and unlimited Focus.").icon("movement")
        .link("Weapons", weaponsM, "Get any weapon by name, customize it, save weapons and loadouts, infinite ammo, no spread or recoil, explosive rounds and gun modes.").icon("weapons")
        .link("Vehicle Spawner", spawner, "Spawn any car, bike, boat or aircraft in the game, by category or by name.").icon("car")
        .link("Vehicle Options", vopts, "The vehicle you're in: Performance (engine and speed), Appearance, Vehicle Mods (live paint, nitrous), Damage & Repair, fuel, no key, and the speedometer.").icon("wheel")
        .link("Locations", locs, "Teleport to 1,400+ named places in Leonida: search by name, nearest to you, by region or by category.").icon("map")
        .link("Teleport & Bookmarks", marks, "Teleport to your map waypoint or to typed coordinates, undo a teleport, and your saved spots.").icon("pin")
        .link("Wardrobe", wardrobeM, "Dress Jason, Lucia or any model you turned into: clothing, hair, tattoos, accessories, Character Looks, Body Shape and saved outfits.").icon("shirt")
        .link("Animations", animsM, "Make yourself or the people around you dance, smoke, sit, lean, work out and more.").icon("dance")
        .link("Peds", pedM, "Spawn any person or animal beside you, turn into one, play as the nearest person or save NPCs to come back to.").icon("peds")
        .link("Spawn by Hash", hashspawn::buildMenu(), "Anything the game has, by its hash or name: vehicles, people and animals "
              "(spawn or become), objects, clothing and accessories (wear), vehicle parts, weapons and presets. Ctrl+V pastes.",
              [] { hashspawn::preset(hashspawn::kAuto); })
        .icon("hash")
        .link("Item Spawner", items::buildMenu(), "Put any item in your inventory: STAKS cards, treasures, magazines, story "
              "items, food, tools and more. Missing Only shows what you haven't found yet.")
        .icon("items").markNew("1.5.0")
        .link("NPC Inspector", npcM, "Pick a person near you and control them: freeze, bring, arm, make them flee or fight.").icon("inspect")
        .link("Bodyguards", guardsM, "Hire armed guards who follow you, ride in your car and fight anyone who comes for you.").icon("shield")
        .link("Camera & Freecam", camM, "Field of view, first person, a free-flying camera for screenshots, and Ghost Observer for filming.").icon("camera")
        .link("Spooner", spoonerM, "Place objects, vehicles and people from a free camera: select, drag, turn, edit exactly, attach "
              "to vehicles. By Kyuhl (Kerosene pull request #106).")
        .icon("spooner")  // NEW until opened: the page's own newIn (spooner.cpp)
        .link("World", worldM, "Clear the area, freeze traffic, start a riot, change how many cars and people there are, gravity.").icon("globe")
        .link("Sandbox", sandboxM, "Tornado, Black Hole, Vehicle Gun, Super Punch, Ground Slam, Telekinesis, Car & Ped "
              "Rain, Meteor Shower, Earthquake and more: 24 toys for the world around you. By Gamen0ut (Kerosene pull request #174).")
        .icon("sandbox")  // NEW until opened: the page's own newIn (sandbox.cpp)
        .link("Time & Weather", timeM, "Set the time of day, freeze the clock, slow motion and any weather in the game.").icon("weather")
        .link("Visuals", visualsM, "See through walls: boxes and names over people and vehicles, a crosshair, a radar and an info panel.").icon("eye")
        .link("Workshop", workshopM, "Themes and addons from kerosene.gg, Kerosene's site: browse them, try a theme on, and "
              "install, update or remove them right here. Off until you turn it on in Menu Settings > Workshop.")
        .icon("addons")
        .val([] { const int n = workshop::updateCount(); return n ? util::fmt(i18n::tr(n == 1 ? "%d update" : "%d updates").c_str(), n) : std::string(); })
        .markNew("0.13.5")
        .link("Story & Mission", mission, "Skip the fail screen and cutscenes, fail the mission you're on (to retry or skip it), bring the other story character to you or swap to them.").icon("flag")
        .link("Addons", addonsM, "Pages added by other plugins that use Kerosene's addon API.").icon("addons")
        .link("Report a Problem", reportM, "Something broken, or an idea? Opens the GitHub page where you can report it, "
              "with your version and what to attach.").icon("report")
        .link("Menu Settings", settingsM, "Theme, position and size of this menu, hotkeys, clean recording mode and diagnostics.").icon("gear");
}

// The size the game's header gives, for the log; 0 when it can't be read.
uint32_t gameImageSize() {
#ifdef _MSC_VER
    __try {
        const auto* image = static_cast<const uint8_t*>(getGameBase());
        if (!image) return 0;
        const int32_t pe = *reinterpret_cast<const int32_t*>(image + 0x3C);
        return pe >= 0x40 && pe <= 0x1000 ? *reinterpret_cast<const uint32_t*>(image + pe + 0x50) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
#endif
    return 0;
}

void uiMain() {
    // One UI per copy: a host that starts this script twice gets one menu, not two that both act on every key.
    static bool started = false;
    if (started) {
        util::log("UI script started a second time in this copy: the second one stops");
        return;
    }
    started = true;
    instance::waitForTurn();  // another copy of Cookie Trainer may already run this game: then nothing below runs
    player::initIndoorSprint(g_module);
    surfaceGrip::init(g_module);
    srand(GetTickCount());
    const int migrated = util::migrateFromKerosene();  // before anything reads the data folder
    settingsm::load();
    vhx::start();  // 0.15.0: ViceHook's newer calls, before the modules load and the menus ask which rows are off
    undo::start();  // 0.15.0: what addons change in the game, and the way back: before any addon starts
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        perf::g_on = ini.geti("perf_log", 0) != 0;
        if (perf::g_on) {
            util::log("perf: perf_log=1: Cookie Trainer's per-frame steps are timed and logged every 10 s");
            // ViceHook 0.3.4 times its own share too (the overlay's repaints, keys and pads): one switch for both.
            if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
                if (auto on = reinterpret_cast<void (*)(BOOL)>(reinterpret_cast<void*>(GetProcAddress(vh, "setPerfLog"))))
                    on(TRUE);
        }
    }
    keybinds::load();
    remember::load();
    speedometer::load();
    drive::load();
    visuals::load();
    models::load();
    bookmarks::load();
    locations::load();
    buildMenus();
    remember::snapshotDefaults();  // every module has loaded its own settings: what the rows hold now is their default

    // One log line for the start (the notification says the same, so it isn't logged a second time).
    const uint32_t ver = getGameVersion();
    const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
    util::log("v%s ready (game %u, ViceHook %06X, %s): %s opens the menu", COOKIETRAINER_VERSION_STRING, ver, getHookVersion(),
              ui::layerName(), key.c_str());
    // The same game comes in files of different sizes (a native port packs it into its own .exe): only said, never a condition (#532).
    if (const uint32_t size = gameImageSize()) util::log("game image: %08X bytes (the Xbox file has 0B06D000)", size);
    if (ver != COOKIETRAINER_GAME_BUILD)
        util::toast("Cookie Trainer v%s: untested game build %u (made for %s)", COOKIETRAINER_VERSION_STRING, ver, COOKIETRAINER_GAME_BUILD_STR);
    else
        util::toast("Cookie Trainer v%s ready: %s opens the menu (pad: %s)", COOKIETRAINER_VERSION_STRING, key.c_str(),
                    ui::padComboName(ui::padCombo(ui::Hotkey::Menu)).c_str());
    wine::startup();  // Linux (0.12.1): Wine, Proton and Gamescope; nothing on Windows
    if (migrated) util::toast("Brought over your Kerosene settings, bookmarks and outfits (%d files)", migrated);

    bool recovered = false;
    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!instance::heartbeat(now)) {  // another copy took this game over: stand by until it's ours again
            instance::waitForTurn();
            last = util::now();
            continue;
        }
        if (!g_unloaded) {
            perf::frameStart();
            input::beginFrame();
            noclip::beginFrame();
            if (!recovered && game::me().valid()) {
                freecam::recoverAfterReload();
                noclip::recoverAfterReload();
                spooner::recoverAfterReload();
                sandbox::recoverAfterReload();
                recovered = true;
            }
            PERF("pads::tick", pads::tick());       // the pad reader's log lines; the game's GameInput filter (pads.cpp)
            PERF("hud::draw", hud::draw(now));    // 0.13.5: addons' HUD widgets, first, so the menu is drawn over them
            PERF("ui::tick", ui::tick(now, dt));  // input first: features below read this frame's keys
            if (ui::hotkeyPressed(ui::Hotkey::CleanMode)) {
                ui::settings.cleanMode = !ui::settings.cleanMode;
                if (!ui::settings.cleanMode) util::notify("Clean recording mode off");
            }
            // Reload Plugins' pad combo (0.11.0): its key is ViceHook's own, which reloads by itself.
            if (ui::hotkeyPressed(ui::Hotkey::ReloadPlugins)) {
                util::log("hotkeys: Reload Plugins (pad)");
                if (!ui::vhReload())
                    util::notify("This ViceHook.dll can't reload on a pad combo: install Kerosene 0.11.0's ViceHook.dll (update.bat)");
            }
            PERF("input::tick", input::tick(now));        // 0.13.5: addons' input and hotkeys (addon API 1.3), after the menu
            PERF("keybinds::tick", keybinds::tick(now));  // Key Bindings (0.11.0): after the menu, which had this frame's keys first
            PERF("search::tick", search::tick(now));        // Search All and Favorites' hotkeys (0.13.0)
            PERF("favorites::tick", favorites::tick(now));
            PERF("bookmarks::tickHotkeys", bookmarks::tickHotkeys());
            PERF("models::validateSome", models::validateSome(40));
            PERF("game::learnRotationUnits", game::learnRotationUnits());
            PERF("game::trackAim", game::trackAim(now));
            PERF("player::tick", player::tick(now));
            PERF("trainingMenu::tick", trainingMenu::tick(now));
            PERF("criminal::tick", criminal::tick(now));
            PERF("relation::tick", relation::tick(now));
            PERF("heat::tick", heat::tick(now));
            PERF("remember::tick", remember::tick(now));
            PERF("updates::tick", updates::tick(now));
            PERF("workshop::tick", workshop::tick(now));  // the Workshop (0.13.5): its downloads' results, its start check
            PERF("weapons::tick", weapons::tick(now));
            PERF("aimassist::tick", aimassist::tick(now));  // Aim Assist (0.12.1, selebate's #29): after the menu read this frame's keys
            PERF("vehicles::tick", vehicles::tick(now));
            PERF("shots::tick", shots::tick(now));  // Take Screenshot (0.15.0)
            PERF("wardrobe::tick", wardrobe::tick(now));
            PERF("teleport::tick", teleport::tick(now));
            PERF("drive::tick", drive::tick(now));
            PERF("speedometer::tick", speedometer::tick(now));
            PERF("visuals::tick", visuals::tick(now));
            PERF("peds::tick", peds::tick(now));
            PERF("wearlook::tick", wearlook::tick(now));  // Wear Their Look: the look put back when the game dresses Jason or Lucia again (0.11.0)
            PERF("failsafe::tick", failsafe::tick(now));  // Restore Character (Failsafe): each lead's restore point, once a session (0.12.0)
            PERF("game::transformTick", game::transformTick(now));
            PERF("npc::tick", npc::tick(now));
            PERF("bodyguards::tick", bodyguards::tick(now));
            PERF("world::tick", world::tick(now));
            PERF("restricted::tick", restricted::tick(now));  // No Restricted Areas
            PERF("sandbox::tick", sandbox::tick(now));  // Sandbox (0.12.0, Gamen0ut's #174)
            PERF("noclip::tick", noclip::tick(now, dt));
            PERF("animals::tick", animals::tick(now));
            PERF("freecam::tick", freecam::tick(now, dt));
            PERF("spooner::tick", spooner::tick(now, dt));
            PERF("vspawn::tickLate", vspawn::tickLate(now));  // 0.13.1: what a create given up on makes is removed  // Spooner (0.12.0, Kyuhl's #106): after the freecam
            PERF("firstperson::tick", firstperson::tick(now));
            PERF("keep::tick", keep::tick(now));
            PERF("tour::tick", tour::tick());
            PERF("selftest::tick", selftest::tick(now));
            PERF("lab::tick", lab::tick(now));
            PERF("bodyshape::tick", bodyshape::tick(now));
            PERF("keroradio::tick", keroradio::tick(now));  // KERO Radio (0.15.0)
            PERF("undo::tick", undo::tick(now));  // 0.15.0: before the addons, so they find what's gone already dropped
            PERF("addons::tick", addons::tick(now, dt));
            PERF("npc::drawHud", npc::drawHud());
            PERF("freecam::drawHud", freecam::drawHud());
            PERF("noclip::drawHud", noclip::drawHud());
            PERF("spooner::drawHud", spooner::drawHud());
            PERF("visuals::draw", visuals::draw());
            PERF("aimassist::draw", aimassist::draw());
            bool tachometer = false;  // #211: Drivetrain & Sound's tachometer takes the speedometer's place while it shows
            PERF("drive::draw", tachometer = drive::draw());
            if (!tachometer) PERF("speedometer::draw", speedometer::draw());
            PERF("vpreview::drawPhone", vpreview::drawPhone(now));  // 0.14.2 (#257): the ScooterBros card
            wine::frame(now, ui::takeDrew());  // Gamescope: the overlay's last picture cleared (#38)
            perf::frameEnd(now);
        } else {
            undo::tick(now);  // 0.15.0: what the unloading couldn't undo at once (a marker the game kept); then it's one check
        }
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return perf::g_on; }
void add(const char* name, double ms) { if (perf::g_on) perf::addMs(name, ms); }
}  // namespace perflog

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        if (!reserved) drive::detach();  // #211: the gearbox back to its own values, the exhaust hooks off (no natives)
        pads::shutdown();         // the game gets every pad button back; the HID reader ends (no natives)
        bodyshape::shutdown(reserved != nullptr);  // our pose callbacks off, once no game thread is inside them (no natives)
        restricted::shutdown(reserved != nullptr);  // No Restricted Areas: its stubs straight through, the game's bytes back (no natives)
        spooner::shutdown();      // the game window's messages stop coming to this DLL (no natives)
        ui::shutdownInput();      // the same for the text boxes' key-message guard (0.13.0)
        weatherfix::shutdown();   // Fix Game Weather's three bytes back as the game has them (0.13.0)
        weather::shutdown();      // the game's own snow cover look and snow level back (0.13.0)
        firstperson::shutdown();  // puts the game's camera call and view request back (no natives)
        fovhook::shutdown();      // puts the game's field of view code back (no natives)
        wmods::shutdown();        // No Spread / No Recoil (Gamen0ut's #242): the game's values back (no natives)
        vpreview::shutdown();     // the vehicle pictures' thread stops (no natives)
        workshop::shutdown();     // the Workshop's download thread is told to stop (no natives)
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        instance::release();      // a copy that waits can take the game over (no natives)
        break;
    }
    return TRUE;
}
