// Cookie Trainer - Menu settings, diagnostics, about. Settings live in CookieTrainer\settings.ini.
//
// Translations (Kerosene 0.10.0): Menu Settings > Language, by xuanwoa (github.com/xuanwoa, Kerosene pull request #15).
#include "cookietrainer.h"
#include "drivetrain.h"
#include "surface_grip.h"
#include "vhx.h"
#include "workshop.h"

#include <ctime>

extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }
int g_waiting = -1;  // the hotkey waiting for a key press (Menu Settings > Hotkeys), or -1
int g_languageChoice = 0;

// Read the last maxBytes of a log file without failing if another module has it open for writing.
std::string readLogTail(const std::wstring& filePath, size_t maxBytes, bool* found) {
    if (found) *found = false;
#if defined(_WIN32) && defined(_MSC_VER)
    HANDLE h = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    if (found) *found = true;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0) {
        CloseHandle(h);
        return {};
    }
    const uint64_t total = static_cast<uint64_t>(sz.QuadPart);
    const bool truncated = total > maxBytes;
    const uint64_t toRead = truncated ? maxBytes : total;
    if (truncated) {
        LARGE_INTEGER off{};
        off.QuadPart = static_cast<LONGLONG>(total - toRead);
        SetFilePointerEx(h, off, nullptr, FILE_BEGIN);
    }
    std::string buf(static_cast<size_t>(toRead), '\0');
    DWORD got = 0;
    if (!ReadFile(h, &buf[0], static_cast<DWORD>(toRead), &got, nullptr)) {
        CloseHandle(h);
        return {};
    }
    CloseHandle(h);
    buf.resize(got);
    if (truncated) {
        const size_t nl = buf.find('\n');
        if (nl != std::string::npos && nl + 1 < buf.size()) buf.erase(0, nl + 1);
        return util::fmt("... (truncated: showing last %zu KB of %llu KB)\n", buf.size() / 1024,
                         static_cast<unsigned long long>(total / 1024)) + buf;
    }
    return buf;
#else
    FILE* f = _wfopen(filePath.c_str(), L"rb");
    if (!f) return {};
    if (found) *found = true;
    fseek(f, 0, SEEK_END);
    const long total = ftell(f);
    if (total <= 0) {
        fclose(f);
        return {};
    }
    const bool truncated = static_cast<size_t>(total) > maxBytes;
    const size_t toRead = truncated ? maxBytes : static_cast<size_t>(total);
    if (truncated) fseek(f, total - static_cast<long>(toRead), SEEK_SET);
    else fseek(f, 0, SEEK_SET);
    std::string buf(toRead, '\0');
    buf.resize(fread(&buf[0], 1, toRead, f));
    fclose(f);
    return buf;
#endif
}

// Resolve the active Windows Desktop (via dynamic SHGetKnownFolderPath so we need no static shell32/ole32 link),
// falling back to %USERPROFILE%\Desktop, %OneDrive%\Desktop, or mods\CookieTrainer\.
std::wstring diagnosticExportDir(bool* isDesktop) {
    if (isDesktop) *isDesktop = false;
#if defined(_WIN32) && defined(_MSC_VER)
    auto dirExists = [](const std::wstring& d) {
        const DWORD a = GetFileAttributesW(d.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    };
    struct RawGuid { uint32_t d1; uint16_t d2, d3; uint8_t d4[8]; };
    static const RawGuid kFolderDesktop = {0xB4BFCC3Au, 0xDB2Cu, 0x424Cu, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
    using GetKnownFn = long(WINAPI*)(const RawGuid*, DWORD, HANDLE, wchar_t**);
    using FreeFn = void(WINAPI*)(void*);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    HMODULE ole = LoadLibraryW(L"ole32.dll");
    if (sh && ole) {
        auto getKnown = reinterpret_cast<GetKnownFn>(reinterpret_cast<void*>(GetProcAddress(sh, "SHGetKnownFolderPath")));
        auto freeMem = reinterpret_cast<FreeFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoTaskMemFree")));
        if (getKnown && freeMem) {
            wchar_t* raw = nullptr;
            if (getKnown(&kFolderDesktop, 0, nullptr, &raw) >= 0 && raw && *raw) {
                std::wstring d(raw);
                freeMem(raw);
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                if (dirExists(d)) {
                    FreeLibrary(ole);
                    FreeLibrary(sh);
                    if (isDesktop) *isDesktop = true;
                    return d + L"\\";
                }
            } else if (raw) {
                freeMem(raw);
            }
        }
    }
    if (ole) FreeLibrary(ole);
    if (sh) FreeLibrary(sh);
    wchar_t buf[2048] = {};
    for (const wchar_t* env : {L"USERPROFILE", L"OneDrive"}) {
        const DWORD n = GetEnvironmentVariableW(env, buf, 2047);
        if (n > 0 && n < 2047) {
            std::wstring d(buf, n);
            while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
            d += L"\\Desktop";
            if (dirExists(d)) {
                if (isDesktop) *isDesktop = true;
                return d + L"\\";
            }
        }
    }
#endif
    return util::dataDir();
}

void exportDiagnosticLog() {
    if (!jobs::post("Export Diagnostic Log", [] {
            std::time_t now = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &now);
#else
            localtime_r(&now, &tm);
#endif
            char stamp[32] = {};
            std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
            char iso[32] = {};
            std::strftime(iso, sizeof(iso), "%Y-%m-%d %H:%M:%S", &tm);

            const uint32_t gv = getGameVersion();
            const uint32_t vh = getHookVersion();
            const std::wstring mods = util::moduleDir();
            const std::wstring data = util::dataDir();
            const std::wstring tools = data + L"tools\\";
            for (int i = 0; i < 50 && vpreview::gameFolder().empty() && vpreview::gameFolderLooking(); ++i) WAIT(100);  // at most 5 s
            const std::wstring game = vpreview::gameFolder();

            std::string report;
            report.reserve(32768);
            report += "=== Cookie Trainer Diagnostic Report ===\n";
            report += util::fmt("Generated:    %s\n", iso);
            report += util::fmt("Cookie Trainer:     v%s (Addon API %u.%u)\n", COOKIETRAINER_VERSION_STRING,
                                KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR);
            report += util::fmt("Game Build:   %u (%s)\n", gv, gv == COOKIETRAINER_GAME_BUILD ? COOKIETRAINER_GAME_BUILD_STR " OK" : "untested");
            report += util::fmt("ViceHook:     %u.%u.%u\n", (vh >> 16) & 0xFF, (vh >> 8) & 0xFF, vh & 0xFF);
            report += util::fmt("Layer:        %s\n", ui::layerName());
            report += util::fmt("Wine/Proton:  %s (Gamescope: %s)\n", wine::detected() ? "yes" : "no",
                                wine::gamescope() ? "yes" : "no");
            report += util::fmt("One Copy:     %s\n", instance::status().c_str());
            report += util::fmt("Spawning:     %s\n", vspawn::status().c_str());
            report += "\n=== ViceHook Features ===\n";
            report += vhx::report();
            report += "\n=== Paths ===\n";
            report += "Mods:         " + util::toUtf8(mods) + "\n";
            report += "Data:         " + util::toUtf8(data) + "\n";
            report += "Tools:        " + util::toUtf8(tools) + "\n";
            report += "Game:         " + (game.empty() ? std::string("(not detected)") : util::toUtf8(game)) + "\n";
            report += "\n=== Addons ===\n";
            report += addons::diagnosticSummary();
            report += "\n=== Workshop ===\n";
            report += workshop::diagnosticSummary();

            auto parentOf = [](std::wstring d) {
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                const size_t s = d.find_last_of(L"\\/");
                return s == std::wstring::npos ? std::wstring() : d.substr(0, s + 1);
            };
            const std::wstring parent = parentOf(mods);
            constexpr size_t kTailBytes = 256u * 1024u;
            const std::pair<const char*, std::wstring> logs[] = {
                {"ViceHook.log", mods + L"ViceHook.log"},
                {"ViceHook.log (parent)", parent.empty() ? L"" : parent + L"ViceHook.log"},
                {"vise.log", mods + L"vise.log"},
                {"vise.log (parent)", parent.empty() ? L"" : parent + L"vise.log"},
            };
            bool anyLog = false;
            for (const auto& [label, logPath] : logs) {
                if (logPath.empty()) continue;
                bool found = false;
                std::string tail = readLogTail(logPath, kTailBytes, &found);
                if (!found) continue;
                anyLog = true;
                report += util::fmt("\n=== %s (%s) ===\n", label, util::toUtf8(logPath).c_str());
                report += tail;
                if (!report.empty() && report.back() != '\n') report += '\n';
            }
            if (!anyLog) report += "\n=== Logs ===\n  (no ViceHook.log or vise.log found next to CookieTrainer.asi)\n";

            bool onDesktop = false;
            const std::wstring outDir = diagnosticExportDir(&onDesktop);
            auto tryWriteIn = [&](const std::wstring& dir, std::string* savedName, std::wstring* savedPath) {
                std::string name = util::fmt("Cookie Trainer-Diagnostic-%s.txt", stamp);
                std::wstring p = dir + util::toWide(name);
                for (int seq = 2; util::fileExists(p) && seq < 100; ++seq) {
                    name = util::fmt("Cookie Trainer-Diagnostic-%s-%d.txt", stamp, seq);
                    p = dir + util::toWide(name);
                }
                if (!util::writeFile(p, report)) return false;
                *savedName = std::move(name);
                *savedPath = std::move(p);
                return true;
            };
            std::string fileName;
            std::wstring outPath;
            bool ok = tryWriteIn(outDir, &fileName, &outPath);
            if (!ok && onDesktop) {
                onDesktop = false;
                ok = tryWriteIn(util::dataDir(), &fileName, &outPath);
            }
            if (ok) {
                util::log("diagnostic report exported to %s", util::toUtf8(outPath).c_str());
                util::toast(onDesktop ? "Diagnostic log saved to Desktop: %s" : "Diagnostic log saved to Cookie Trainer folder: %s",
                            fileName.c_str());
            } else {
                util::notify("Couldn't export diagnostic log (ViceHook.log)");
            }
        })) {
        util::notify("Couldn't queue diagnostic log export (worker busy)");
    }
}

// Diagnostics > ViceHook Features (0.15.0): what the newer ViceHook calls (vhx.h) give Cookie Trainer here, what's off first, with
// why. Built when it's opened.
void buildVhxPage(ui::Menu& m) {
    using vhx::Feature;
    using vhx::State;
    std::vector<Feature> order;
    for (State s : {State::OldViceHook, State::NotThisGame, State::Ready})
        for (int i = 0; i < int(Feature::Count); ++i)
            if (vhx::state(Feature(i)) == s) order.push_back(Feature(i));

    // What to do comes first. One update fixes every row an older ViceHook turns off: the newest version any of them needs.
    std::string what = "Everything Cookie Trainer uses from ViceHook is ready.";
    const State worst = vhx::state(order.front());
    if (worst == State::OldViceHook) {
        Feature most = order.front();
        for (Feature f : order)
            if (vhx::state(f) == State::OldViceHook && vhx::needs(f) > vhx::needs(most)) most = f;
        what = i18n::tr("Some features are off.") + " " + vhx::why(most);
    } else if (worst == State::NotThisGame) {
        what = "ViceHook can't do some things in this game version yet. Nothing is wrong with your files.";
    }
    m.info("Ready to Use", what, [] { return util::fmt("%d of %d", vhx::readyCount(), int(Feature::Count)); });
    for (Feature f : order) {
        const State s = vhx::state(f);
        m.info(vhx::name(f), s == State::Ready ? "Your ViceHook.dll has this." : vhx::why(f),
               [s] { return i18n::tr(s == State::Ready ? "ready" : "off"); });
    }
}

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

// settings.ini's name for a hotkey's pad combo: menu_key -> menu_pad.
static std::string padIniKey(ui::Hotkey h) {
    std::string k = ui::hotkeyIniKey(h);
    if (k.size() > 4 && k.compare(k.size() - 4, 4, "_key") == 0) k.resize(k.size() - 4);
    return k + "_pad";
}

// A pad combo picked for h (0.11.0): not one another mod uses, not one another hotkey has (the menu's automatic RB +
// d-pad left included: pick another for the menu first).
static void bindPad(ui::Hotkey h, int combo) {
    std::string who;
    const std::string name = ui::padComboName(combo);
    if (ui::reservedPad(combo, &who)) {
        util::notify("%s is %s: pick another pair", name.c_str(), i18n::tr(who).c_str());
        return ui::refresh();
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
        if (j == int(h) || !ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) continue;
        util::notify("%s is already %s: change that one first", name.c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        return ui::refresh();
    }
    if (keybinds::padUsed(combo, &who)) {  // a key binding's (0.11.0)
        util::notify("%s: change that key binding first", who.c_str());
        return ui::refresh();
    }
    if (input::padUsed(combo, &who)) {  // an addon's hotkey (0.13.5)
        util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
        return ui::refresh();
    }
    ui::settings.pads[int(h)] = combo;
    save();
    if (combo & (0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000)) {
        if (h == ui::Hotkey::Menu)
            util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
        else  // a combo with a button the open menu moves with: it runs with the menu closed
            util::notify("%s: %s on a pad (with the menu closed)", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    } else {
        util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    }
    ui::refresh();
}

// Reload Plugins (0.11.0): its key is ViceHook's own (Insert unless changed; ViceHook.ini), changed through ViceHook 0.3.3's
// setHookKey. Asked for on Discord: OptiScaler's overlay is on Insert too, so opening it reloaded every plugin.
static void rebindReload(int vk) {
    const ui::Hotkey h = ui::Hotkey::ReloadPlugins;
    const int now = ui::vhKey(1);
    if (!ui::vhKeysChangeable()) {
        util::notify("This ViceHook.dll keeps Insert for Reload Plugins: install Kerosene 0.11.0's ViceHook.dll (update.bat)");
        return ui::refresh();
    }
    if (vk == ui::kCaptureClear) vk = 0;  // Esc: no key
    if (vk == now) {
        util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
        return ui::refresh();
    }
    std::string who;
    if (vk) {
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {  // picked: change that one first; automatic: it moves to a spare key
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
        }
        if (keybinds::keyUsed(vk, -1, &who)) {
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
    }
    if (!ui::vhSetKey(1, vk)) {
        util::notify("ViceHook didn't take %s for Reload Plugins", vk ? ui::keyName(vk).c_str() : i18n::tr("no key").c_str());
        return ui::refresh();
    }
    util::log("hotkeys: ViceHook's plugin reload: %s -> %s", now ? ui::keyName(now).c_str() : "none",
              vk ? ui::keyName(vk).c_str() : "none");
    if (vk)
        util::notify("%s: %s (kept in ViceHook.ini)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
    else
        util::notify("%s: no key (the console's reload command and a pad combo still work)", i18n::tr(ui::hotkeyLabel(h)).c_str());
    ui::refresh();
}

// Press a hotkey's row, then the new key, or hold two pad buttons together (0.11.0). Esc: no key (the menu's goes back
// to automatic); Backspace, - or B alone: cancelled. Two hotkeys can't share a key or a combo, nor a hotkey and a key
// binding. Also for the pages of the features a hotkey runs (Vehicle > Auto Drive, Vehicle Jump). From akarakalp's #92
// (0.11.0).
void rebindHotkey(ui::Hotkey h) {
    g_waiting = int(h);
    ui::refresh();
    ui::captureKey([h](int vk) {
        g_waiting = -1;
        if (!vk) {
            util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        if (vk & ui::kPadCaptured) return bindPad(h, vk & 0xFFFF);
        if (h == ui::Hotkey::ReloadPlugins) return rebindReload(vk);
        if (vk == ui::kCaptureClear) {  // Esc: no key; the menu can't be without one, so its goes back to automatic
            ui::settings.keys[int(h)] = h == ui::Hotkey::Menu ? 0 : -1;
            save();
            if (h == ui::Hotkey::Menu)
                util::notify("%s: back to %s (the menu always has a key)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(ui::hotkey(h)).c_str());
            else
                util::notify("%s: no key", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        std::string who;
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        if (keybinds::keyUsed(vk, -1, &who)) {  // a key binding's, with or without Ctrl / Alt / Shift (0.11.0)
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey, with any modifiers (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
        // A key you picked for another hotkey: change that one first. One an automatic hotkey has: that one moves to a
        // spare key.
        int moved = -1;
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
            moved = j;
        }
        ui::settings.keys[int(h)] = vk;
        save();
        if (moved >= 0)
            util::notify("%s: %s (%s moves to %s)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str(),
                         i18n::tr(ui::hotkeyLabel(ui::Hotkey(moved))).c_str(),
                         ui::hotkey(ui::Hotkey(moved)) ? ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str() : i18n::tr("no key").c_str());
        else
            util::notify("%s: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
        ui::refresh();
    });
}

// Its key and its pad combo, short enough for the row: "F11", "F4 (auto) / RB+Left", "- / LB+Down", "-".
std::string hotkeyValue(ui::Hotkey h) {
    if (g_waiting == int(h) && ui::capturingKey())
        return i18n::tr(ui::captureLonePad() ? "Hold one, press another" : "Key or 1-2 pad buttons...");
    const std::string name = ui::keyName(ui::hotkey(h));
    const bool own = ui::settings.keys[int(h)] > 0 || h == ui::Hotkey::ReloadPlugins;  // ViceHook's key isn't "auto"
    std::string out = name.empty() ? std::string("-") : own ? name : util::fmt("%s (auto)", name.c_str());
    const int combo = ui::padCombo(h);
    if (combo) {
        std::string pad = ui::padComboName(combo);
        for (size_t at; (at = pad.find(" + ")) != std::string::npos;) pad.replace(at, 3, "+");
        out += " / " + pad;
    }
    return out;
}

// Right on a hotkey's row: its key back to automatic (none for the hotkeys without one), and no pad combo (the menu's
// back to RB + d-pad left).
void clearHotkey(ui::Hotkey h) {
    if (h == ui::Hotkey::ReloadPlugins && ui::vhKeysChangeable() && ui::vhKey(1) != VK_INSERT) {
        // ViceHook's key back to Insert, unless a hotkey or a key binding has Insert now.
        std::string who;
        bool taken = keybinds::keyUsed(VK_INSERT, -1, &who) || input::keyUsed(VK_INSERT, -1, &who);
        for (int j = 0; j < int(ui::Hotkey::Count) && !taken; ++j)
            if (j != int(h) && ui::hotkey(ui::Hotkey(j)) == VK_INSERT)
                taken = true, who = util::fmt("Insert is the %s hotkey", i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        if (taken)
            util::notify("%s: Reload Plugins keeps its key", who.c_str());
        else
            ui::vhSetKey(1, VK_INSERT);
    }
    ui::settings.keys[int(h)] = 0;
    ui::settings.pads[int(h)] = 0;
    save();
    const std::string v = hotkeyValue(h);
    util::notify("%s cleared: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), v == "-" ? i18n::tr("no key").c_str() : v.c_str());
    ui::refresh();
}

// A key or a pad combo a hotkey has (ViceHook's reload key too, as Reload Plugins): who names it. For Key Bindings
// (0.11.0). ViceHook's console key and the emulator's keys are ui::reservedKey's.
void hotkeyRow(ui::Menu& m, ui::Hotkey h, const char* label) {
    m.action(label, util::fmt(i18n::tr("The %s hotkey. Press this, then a key, or hold one pad button and press "
                                       "another. Esc: no key. Right: back to automatic.").c_str(), i18n::tr(ui::hotkeyLabel(h)).c_str()),
             [h] { rebindHotkey(h); })
        .val([h] { return hotkeyValue(h); })
        .right([h] { clearHotkey(h); }, "Clear Hotkey")
        .setsHotkey(h)
        .noSave();
}

bool hotkeyUses(int vk, std::string* who) {
    if (vk <= 0) return false;
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        // (Add / Remove Favorite works only in the open menu, the Noclip speed keys only while flying: noclip::ownsKey)
        if (j != int(ui::Hotkey::FavoriteRow) && !ui::noclipSpeedKey(ui::Hotkey(j)) && ui::hotkey(ui::Hotkey(j)) == vk) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}
bool hotkeyUsesPad(int combo, std::string* who) {
    std::string w;
    if (ui::reservedPad(combo, &w)) {
        if (who) *who = util::fmt("%s is %s", ui::padComboName(combo).c_str(), i18n::tr(w).c_str());
        return true;
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        if (ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::padComboName(ui::padCombo(ui::Hotkey(j))).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}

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
    // 0.11.1: off by default, for everyone once: it repainted the whole overlay 20 times a second while the menu was open.
    // Kept as snow2, so a settings.ini that saved snow=1 under the old default doesn't turn it back on; switching it on
    // in Menu Settings keeps it on.
    s.snow = ini.geti("snow2", s.snow) != 0;
    s.themeAnimations = ini.geti("theme_animations", s.themeAnimations ? 1 : 0) != 0;  // 0.13.5
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.menuSounds = ini.geti("menu_sounds", s.menuSounds) != 0;
    s.menuSoundVolume = std::max(0, std::min(100, ini.geti("menu_sound_volume", s.menuSoundVolume)));
    s.warnings = ini.geti("warning_notifications", s.warnings) != 0;  // 0.13.1
    s.pictures = ini.geti("picture_previews", s.pictures) != 0;
    s.scooterPreview = ini.geti("scooterbros_preview", s.scooterPreview) != 0;  // 0.14.2 (#257)
    s.padWindow = std::clamp(ini.geti("pad_combo_window", s.padWindow), 0, 400);
    s.pricedown = ini.geti("pricedown_headings", s.pricedown) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    s.remember = ini.geti("remember_toggles", s.remember) != 0;
    s.newTags = ini.geti("new_tags", s.newTags) != 0;
    updates::enabled() = ini.geti("update_check", ini.geti("check_updates", 0)) != 0;  // off by default; check_updates: 1.2.0 and before
    vehicles::setPlate(ini.get("vehicle_plate"));
    keroradio::read(ini);
    ui::setSeenNewList(ini.get("new_seen"));

    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        if (h == ui::Hotkey::ReloadPlugins) continue;  // ViceHook's key, kept in ViceHook.ini
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        if (v == "none" && h != ui::Hotkey::Menu) {  // 0.11.0: no key (Esc on its row); the menu always has one
            s.keys[i] = -1;
            continue;
        }
        s.keys[i] = (v.empty() || v == "auto") ? 0 : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Cookie Trainer can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // pad combos (0.11.0): two buttons, RB+Left, or one (0.15.0); none / auto: 0
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(padIniKey(h).c_str(), "none")));
        s.pads[i] = (v.empty() || v == "none" || v == "auto") ? 0 : ui::padComboFromName(v);
        if (s.pads[i] && ui::reservedPad(s.pads[i], nullptr)) s.pads[i] = 0;
        if (!s.pads[i] && !v.empty() && v != "none" && v != "auto")
            util::log("settings: %s = %s is not two pad buttons Cookie Trainer knows; none", padIniKey(h).c_str(), v.c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)  // two hotkeys on one combo (an edited file): the later one gives way
        for (int j = 0; j < i; ++j)
            if (s.pads[i] && ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), s.pads[i])) {
                util::log("settings: %s = %s is %s's too; none", padIniKey(ui::Hotkey(i)).c_str(),
                          ui::padComboName(s.pads[i], true).c_str(), ui::hotkeyLabel(ui::Hotkey(j)));
                s.pads[i] = 0;
            }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (s.keys[i] <= 0 || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", i18n::tr(ui::hotkeyLabel(h)).c_str(), was.c_str(), i18n::tr(who).c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    addons::readSettings(ini);
    workshop::readSettings(ini);  // 0.13.5
    hud::readSettings(ini);       // 0.13.5: HUD widgets
    input::readSettings(ini);     // 0.13.5: addons' hotkeys
    wardrobe::readSettings(ini);  // 0.15.0 (#407)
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
    ini.seti("snow2", s.snow);
    ini.seti("theme_animations", s.themeAnimations);
    ini.seti("show_hints", s.showHints);
    ini.seti("menu_sounds", s.menuSounds);
    ini.seti("menu_sound_volume", s.menuSoundVolume);
    ini.seti("warning_notifications", s.warnings);
    ini.seti("picture_previews", s.pictures);
    ini.seti("scooterbros_preview", s.scooterPreview);
    ini.seti("pad_combo_window", s.padWindow);
    ini.seti("pricedown_headings", s.pricedown);
    ini.set("language", s.language.empty() ? "en-US" : s.language);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    ini.seti("remember_toggles", s.remember);
    ini.seti("new_tags", s.newTags);
    ini.seti("update_check", updates::enabled());
    ini.set("new_seen", ui::seenNewList());
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        if (i != int(ui::Hotkey::ReloadPlugins))  // ViceHook keeps that key (ViceHook.ini [keys] reload_key)
            ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] > 0 ? ui::keyName(s.keys[i]) : std::string(s.keys[i] < 0 ? "none" : "auto"));
        ini.set(padIniKey(ui::Hotkey(i)).c_str(), s.pads[i] ? ui::padComboName(s.pads[i], true) : std::string(i ? "none" : "auto"));
    }
    ini.set("vehicle_plate", vehicles::plate());  // 0.15.0
    keroradio::write(ini);
    addons::writeSettings(ini);
    workshop::writeSettings(ini);  // 0.13.5
    hud::writeSettings(ini);       // 0.13.5
    input::writeSettings(ini);     // 0.13.5: addons' hotkeys
    ini.saveSoon(path(), "# Cookie Trainer settings (written by the menu; safe to edit while the game is closed)\n"
                         "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key, waypoint_key, undo_teleport_key,\n"
                         "# auto_drive_key, vehicle_jump_key, restore_character_key, spooner_key, search_key, favorites_key,\n"
                         "# favorite_row_key: the open menu's Add / Remove Favorite key, = unless changed; noclip_faster_key and\n"
                         "# noclip_slower_key: . and , unless changed, only while flying in Noclip; screenshot_key):\n"
                         "# F1-F12, B-Z (not W/A/S/D), 0-9, Home, End,\n"
                         "# Page Up, Page Down, Delete, Insert (once ViceHook's plugin reload has another key), Num 9, Num *, Num /,\n"
                         "# Num -, Num +, Num ., Scroll Lock, Pause, ; ' , . / [ ] =, none (no key; not for menu_key),\n"
                         "# or auto (F7/F8/F9/F11/F5; F6/F8/Home/F11/F5 under darner;\n"
                         "# F4/F3/F1/F11/F12 under larp (End for First Person under larp-more-better); F5/F8/Home/F11/F12 under\n"
                         "# Nerr (F11/Page Down/Page Up/End/F12 under Nerr 7); F4/F2/Home/F11/End under MiniXS;\n"
                         "# F4/F3/F2/F11/F12 under Vodka; F4/F3/F2/End/F12 under SHADDER;\n"
                         "# F9/Page Down/Home/F11/End under DarlingLucia). Not the emulator's own keys: darner\n"
                         "# F1-F4/F7/F9/F10/F12, larp F2/F5-F10, Nerr F1-F4/F6/F7/F9/F10, MiniXS F1/F3/F5-F8/F10/F12, Vodka F5-F10,\n"
                         "# SHADDER F5-F11/Insert, DarlingLucia F1/F3-F8/F10/F12/Insert.\n"
                         "# Pad combos (menu_pad, clean_pad, ...: two buttons held together): two of A B X Y LB RB LT RT LS RS\n"
                         "# View Menu Up Down Left Right, as RB+Left, or one alone (not A, B, Menu, LT or RT), as X; none (menu_pad: auto, RB+Left). Not RB+Right (ViceMenu's).\n"
                         "# Reload Plugins: its key is ViceHook's own (ViceHook.ini beside ViceHook.dll: [keys] reload_key=Insert, or\n"
                         "# none); reload_plugins_pad is Cookie Trainer's.\n"
                         "# Key Bindings: keybind.N=<[Ctrl+][Alt+][Shift+]key, or none>|<pad combo, or none>|<when: 0 always, 1 on\n"
                         "# foot, 2 in a vehicle>|<keep from game: 0/1>|<page>|<row> (the page and row by their English names).\n");
}

int buildMenu() {
    // Cookie Trainer keeps one Menu Settings page (Kerosene 0.11.0 split it into Settings, Appearance and Advanced).
    int id = ui::create("Menu Settings", "menu_settings");
    ui::get(id).remember = false;  // saved by settingsm::save itself
    int diag = ui::create("Diagnostics", "diagnostics");
    const int vhxM = ui::create("ViceHook Features", "vicehook_features");
    ui::get(vhxM).rebuild = buildVhxPage;
    ui::get(vhxM).noSearch = true;  // "Radio stations: ready" is nothing to use: Search All finds the page itself
    int about = ui::create("About", "about");
    ui::get(about).noSearch = true;  // 0.13.1: Search All's results were landing people on About's rows
    int keysM = ui::create("Hotkeys", "hotkeys");
    const int profilesM = profiles::buildMenu();
    const int bindM = keybinds::buildMenu();  // Key Bindings (Kerosene 0.11.0: Gamen0ut, Kerosene pull request #109)
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    g_languageChoice = i18n::languageIndex(s.language);
    auto persist = [] { save(); };

    ui::get(id)
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.40f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        .toggle("Picture Previews", &s.pictures, "The selected vehicle's picture from the game in a card beside the menu "
                "(Kerosene 0.13.0). Off: no card, and nothing is read from the game's files.", persist)
        .markNew("1.5.0")
        // Kerosene 0.14.2: the ScooterBros phone app's card, apart from the menu's (Daniel210191's pull request #257).
        .toggle("ScooterBros Preview", &s.scooterPreview, "Shows the vehicle on the left while browsing or requesting it in "
                "ScooterBros. Paint and upgrades may differ.", persist)
        .markNew("1.6.2")
        .real("Menu Size", &s.sizeScale, 0.8f, 1.3f, 0.05f, "x%.2f", "The height of the rows, header and footer, on top of "
              "the theme's own (x1.00). Bigger rows are easier to read from the couch; smaller ones fit more on screen.", persist)
        .real("Text Size", &s.textScale, 0.8f, 1.3f, 0.05f, "x%.2f", "The size of all the menu's text, on top of the "
              "theme's own (x1.00). Smaller text fits long names (shops, vehicles) without cutting them off.", persist)
        .list("Theme", &s.accent, accents, "How the whole menu looks. Cookie Trainer's own: Cookie Box (a bakery box), Receipt (a till "
              "receipt), Tabloid (a gossip magazine), Trainer Facts (a nutrition label), Highway (a road sign) and Case "
              "File (a police file). The classic ones are dark with a neon colour; Christmas (Limited) adds snow. "
              "Your own: drop a .ini file in CookieTrainer\\themes and it's listed here (see themes\\README.txt).", persist)
        .link("Theme Studio", studio::buildMenu(), "Make your own theme, right here: copy the one you're wearing, then "
              "change any color, font, picture, sound, corner or size, and see it at once. Saved as you go, with Undo.")
        .markNew("0.13.5")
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
        .toggle("Theme Animations", &s.themeAnimations, "A theme's particles (snow, rain, sparks, bubbles, stars, confetti) "
                "and its animated pictures (GIFs). Off: none of them move, so the menu stays still.", persist)
        .markNew("0.13.5")
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Pricedown Headings", &s.pricedown, "Page titles in the GTA Pricedown font. Off: the overlay's Segoe UI.", persist)
        .toggle("Warning & Error Notifications", &s.warnings, "Notifications that say why something didn't work or what to "
                "watch out for. Off: only confirmations show, and ViceHook.log keeps every message.", persist)
        .markNew("0.13.1")
        .list("Language", &g_languageChoice, i18n::languages(), "Saved to settings.ini; reload the plugin for the new language to take effect.", [] {
            ui::settings.language = i18n::languageCode(g_languageChoice);
            save();
            util::notify("Language saved: %s. Reload Cookie Trainer to apply it.", ui::settings.language.c_str());
        })
        .real("Text Vertical Nudge", &s.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f", "Raise or lower text inside its rows if it sits off-centre on your setup.", persist)
        .toggle("Menu Sounds", &s.menuSounds, "The sounds of a theme that has them, as you move, select, go back, switch "
                "and open or close the menu. Cookie Trainer's own themes have none.", persist)
        .markNew("0.13.5")
        .integer("Menu Sounds Volume", &s.menuSoundVolume, 0, 100, 5, "%d%%", "How loud a theme's sounds play.", persist)
        .markNew("0.13.5")
        .toggle("Experimental Options", &s.experimental,
                "EXP options are built on natives whose GTA VI arguments aren't confirmed in game yet. Off: they're locked.", persist)
        .toggle("Clean Recording Mode", &s.cleanMode,
                "For OBS: while the menu is closed, Cookie Trainer draws nothing (no marker, freecam bar or notifications). Hotkey: see Hotkeys.")
        .link("Profiles", profilesM, "Save your menu settings, favorites and remembered options under a name, and switch "
              "between them (one for playing, one for filming...).")
        .toggle("Check for Updates", &updates::enabled(), "Off by default. On: a few seconds after the game starts, Cookie "
                "Trainer asks GitHub for its latest release: up to date, the version in the banner turns green; an update is "
                "out, it turns red and a notification says which. Only the release's version number is read; nothing is "
                "downloaded or sent.", [] {
            save();
            if (updates::enabled()) updates::checkNow();
        })
        .action("Latest Release", "The latest Cookie Trainer release, as GitHub said at this start. Press to check again.", [] {
            if (!updates::enabled()) return util::notify("Check for Updates is off");
            updates::checkNow();
            util::notify("Checking for updates...");
        })
        .val([] { return updates::status(); })
        .toggle("NEW Tags", &s.newTags, "A small NEW tag after what's new in this version, until you've seen it (rest on it for a "
                "moment, or use it); a dot on the pages that lead to something new. Each version's tags go by themselves at the "
                "next update.", persist)
        .markNew("1.3.0")
        .action("Mark All as Seen", "Takes every NEW tag of this version away at once.", [] {
            ui::markAllNewSeen();
            save();
            util::notify("Every NEW tag marked as seen");
        })
        .val([] { const int n = ui::unseenNewCount(); return n ? util::fmt("%d", n) : std::string(); })
        .action("Show Tour Again", "The Quick Tour from your first start: opening the menu, moving around, "
                "favorites, search, and picking a theme.", [] { tour::show(); })
        .link("Hotkeys", keysM, "The keys and pad combos for the menu, clean recording, Ghost Observer, Noclip, First Person, "
              "the teleports, Vehicle Jump and ViceHook's Reload Plugins. Press one, then the new key or two pad buttons.")
        .link("HUD Widgets", hud::menu(), "What addons draw on the screen (speedometers, minimaps, custom HUDs): show or "
              "hide each one, move it, resize it, fade it, or hide them all.")
        .markNew("0.13.5")
        .link("Key Bindings", bindM, "Any key, a combination such as Alt+E, or two pad buttons run any row of the menu with "
              "the menu closed: Speed Boost, God Mode, a list's next option, a page to open. Add Binding, go to the row, "
              "press Enter, then the key.")
        .markNew("1.3.0")
        .link("Addon Settings", addons::settingsMenu(), "Switch addons on and off, rescan for new ones, their limits.")
        .link("Workshop", workshop::settingsMenu(), "Themes and addons from kerosene.gg: on or off, automatic updates, "
              "the picture cache.")
        .markNew("0.13.5")
        .link("Diagnostics", diag, "What this game build supports, checked live.")
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the CookieTrainer folder.", [] {
            models::load();
            bookmarks::load();
            search::invalidate();
            locations::load();
            util::notify("Data files reloaded");
            addons::event(KEROSENE_EVENT_DATA_RELOADED);
        })
        .action("Turn Everything Off", "Switch off every Cookie Trainer effect: player, world, visuals, NPC, freecam, noclip, Spooner Mode, the Sandbox's toys.", [] {
            remember::beforeOff();
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: nothing left indestructible or boosted (#275, #320)
            vtuner::save();     // Kerosene 0.15.0: the Handling Tuner stays off at the next start too
            keroradio::switchOff();
            save();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            util::notify("All Cookie Trainer effects off");
            addons::effectsOff();  // Kerosene 0.15.0: what addons changed goes back, then they're told
        })
        .action("Reset UI", "Default position, size and colours.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // Hotkeys has its own reset: keys and pad combos stay
                ui::settings.keys[i] = keep.keys[i];
                ui::settings.pads[i] = keep.pads[i];
            }
            ui::settings.newTags = keep.newTags;
            ui::settings.remember = keep.remember;
            save();
            util::notify("Menu UI reset");
        })
        .action("Unload Cookie Trainer", "Turns everything off and ignores the menu key until the game restarts (or ViceHook's Insert reload).", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: Indestructible, Auto Repair (#266, #275), Engine Power and Top Speed Boost (#320)
            shots::stop();
            keroradio::off();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            bodyshape::off();
            addons::shutdown();
            studio::flush();
            ui::close();
            g_unloaded = true;
            util::notify("Cookie Trainer unloaded");
        })
        .link("Reset Cookie Trainer", resetkero::buildMenu(), "Every Cookie Trainer setting back to its default, and Jason and Lucia back as "
              "they were before Cookie Trainer, together or on their own. Your old settings are backed up first; saved outfits, NPCs, "
              "vehicles and places stay.")
        .markNew("1.4.0")

        .link("About", about, "Version, credits and licences.");

    // Hotkeys: press a row, then the new key (Esc: no key; Backspace cancels). Two hotkeys can't share a key.
    // 0.12.1 (Maksim1235678901's #172): built once, here, instead of each time it opens. Its NEW dot (on Menu Settings > Hotkeys)
    // then comes from its rows and what you've seen of them; it used to come from a version stamped on the page while it
    // wasn't built yet ("0.11.0"), so the dot came back at every start once you had seen every row (0.11.x), and showed
    // nothing for the 0.12.0 row (Spooner Mode). Nothing on it needs rebuilding: every value is read when it's drawn.
    {
        ui::Menu& m = ui::get(keysM);
        // 0.13.0: in the order they're used: the menu and its own keys, the modes, the teleports and the rest, ViceHook's
        // reload last. Each says what it does first.
        using H = ui::Hotkey;
        static const std::pair<H, const char*> kOrder[] = {
            {H::Menu, "Opens and closes the menu."},
            {H::Search, "Opens the menu on Search All, typing."},
            {H::Favorites, "Opens the menu on Favorites (again: closes it)."},
            {H::FavoriteRow, "With the menu open: adds the selected row to Favorites or removes it (Shift: the page "
                             "you're on). = by default; a pad combo works too."},
            {H::Noclip, "Noclip on and off."},
            {H::NoclipFaster, "While flying in Noclip: faster. Num + works too."},
            {H::NoclipSlower, "While flying in Noclip: slower. Num - works too."},
            {H::FirstPerson, "First Person on and off."},
            {H::Spooner, "Spooner Mode on and off."},
            {H::Ghost, "Ghost Observer on and off."},
            {H::CleanMode, "Clean Recording Mode on and off: nothing Cookie Trainer draws shows while the menu is closed."},
            {H::Waypoint, "Teleports you to the waypoint."},
            {H::UndoTeleport, "Takes you back to where you were before the last teleport."},
            {H::AutoDrive, "Auto Drive to the waypoint, on and off."},
            {H::VehicleJump, "Your vehicle hops."},
            {H::RestoreCharacter, "Back to Jason or Lucia as they were (Restore Original Character)."},
            {H::Screenshot, "Saves the game's picture as a PNG, without the menu. A key works in Photo Mode too, a pad combo doesn't."},
            {H::ReloadPlugins, ""},
        };
        static_assert(std::size(kOrder) == size_t(H::Count), "every hotkey on the page");
        for (const auto& [h, what] : kOrder) {
            if (h == ui::Hotkey::ReloadPlugins) {  // ViceHook's own key (0.11.0)
                m.action(ui::hotkeyLabel(h),
                         "ViceHook's key that reloads every plugin (Insert by default). Press this, then the new "
                         "key; Esc: no key (for OptiScaler, which uses Insert). Right: back to Insert.",
                         [h] { rebindHotkey(h); })
                    .val([h] { return hotkeyValue(h); })
                    .right([h] { clearHotkey(h); }, "Back to Insert")
                    .setsHotkey(h)
                    .markNew("0.11.0");
                continue;
            }
            m.action(ui::hotkeyLabel(h),
                     i18n::tr(what) + " " + i18n::tr("Press this, then a key (Esc: none), or hold one pad button and press another."),
                     [h] { rebindHotkey(h); })
                .val([h] { return hotkeyValue(h); })
                .right([h] { clearHotkey(h); }, "Clear Hotkey")
                .setsHotkey(h);
            if (h == ui::Hotkey::Waypoint || h == ui::Hotkey::UndoTeleport || h == ui::Hotkey::AutoDrive ||
                h == ui::Hotkey::VehicleJump || h == ui::Hotkey::RestoreCharacter)
                m.markNew("0.11.0");
            if (ui::noclipSpeedKey(h) || h == ui::Hotkey::Screenshot) m.markNew("0.15.0");
            if (h == ui::Hotkey::Spooner) m.markNew("0.12.0");  // Kyuhl's #106
            if (h == ui::Hotkey::Search || h == ui::Hotkey::Favorites || h == ui::Hotkey::FavoriteRow) m.markNew("0.13.0");
        }
        // 0.13.5: addons' own hotkeys (addon API 1.3, register_hotkey), on a page of their own: they come and go with
        // their addons
        m.link("Addon Hotkeys", input::menu(), "Hotkeys your addons add: change, clear or reset each one here (or on "
               "the addon's own page, if it shows one). Two can't share a key or a pad combo, nor one with Cookie Trainer's "
               "hotkeys or Key Bindings.")
            .markNew("0.13.5");
        m.integer("Pad Combo Window", &ui::settings.padWindow, 0, 400, 10, "%d ms",
                  "How close together a pad combo's two buttons must be pressed. Until then neither reaches the "
                  "game, so RB + Left won't take cover. 0: the game gets every button at once.", [] { save(); })
            .noSave()
            .markNew("0.13.0");
        m.action("Reset Hotkeys", "Back to the automatic keys for your emulator (menu, clean recording, Ghost "
                 "Observer, Noclip, First Person, Spooner). Other hotkeys and pad combos are cleared, except the "
                 "menu's.", [] {
                for (int& k : ui::settings.keys) k = 0;
                for (int& k : ui::settings.pads) k = 0;
                save();
                util::notify("Hotkeys reset: %s / %s / %s / %s / %s / %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::CleanMode)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::FirstPerson)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Spooner)).c_str());
                ui::refresh();
            })
            .info("Pad", "Any hotkey can be a pad combo: on its row, hold one button and press another (Xbox, "
                  "PlayStation and Switch pads). The menu's is RB + d-pad left.",
                  [] { return ui::padComboName(ui::padCombo(ui::Hotkey::Menu)); })
            .markNew("0.11.0")
            .info("Emulator", "Sets the automatic keys. Keys an emulator uses itself can't be hotkeys: picking one says whose it is.",
                  [] { return std::string(ui::layerName()); });
    }

    ui::get(diag).rebuild = [vhxM](ui::Menu& m) {
        m.action("Export Diagnostic Log", "Save Cookie Trainer version, paths, loaded addons, Workshop state and the recent ViceHook/VISE log to a single text file on your Desktop (or Cookie Trainer folder) for support. It names folders on your PC, so look through it before you share it.",
                 [] { exportDiagnosticLog(); })
            .info("Cookie Trainer", "Plugin version.", [] { return std::string("v" COOKIETRAINER_VERSION_STRING); })
            .info("Game Build", "Cookie Trainer was built and checked against " COOKIETRAINER_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == COOKIETRAINER_GAME_BUILD ? std::string(COOKIETRAINER_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .link("ViceHook Features", vhxM, "What Cookie Trainer can use from your ViceHook.dll, and why anything is off.")
            .val([] { return util::fmt("%d of %d", vhx::readyCount(), int(vhx::Feature::Count)); })
            .markNew("1.7.0")
            .info("One Copy Check", "Only one copy of Cookie Trainer runs a game: any other copy in the mods folder waits (or, if it's Kerosene or "
                  "a copy older than Kerosene 0.9.1, is stopped and named in a notification), so nothing happens twice.", [] { return instance::status(); })
            .info("Spawning", "Whether the game script Cookie Trainer runs in can create vehicles, peds and objects: yes, lent (a "
                  "script program it imports lends its own for each create, 0.13.1) or NO (spawning and model changes fail here).", [] {
                static double at = -10;
                static std::string text;
                if (util::now() - at > 5) { at = util::now(); text = vspawn::status(); }
                return text;
            })
            .info("Vehicle Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this "
                  "game build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this game "
                  "build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return i18n::tr(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? i18n::tr(jobs::current()) : i18n::tr("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the "
                  "game itself uses (build 1.0.2.1).", [] {
                std::string why;
                return carry::supported(&why) ? i18n::tr("read from the game") : util::fmt("by weapon group (%s)", i18n::tr(why).c_str());
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", i18n::tr(c.feature).c_str(), c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return i18n::tr(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    // 0.13.1: what powers Cookie Trainer (libraries, data, research), not who helped: contributors and issue reporters are in
    // docs/CREDITS.md and the changelog.
    ui::get(about)
        .info("Cookie Trainer", "A story-mode menu for GTA VI, built on the ViceHook SDK.", [] { return std::string("v" COOKIETRAINER_VERSION_STRING); })
        .info("Based On", "Based on Kerosene by ACDevkit (MIT): github.com/ACDevkit/Kerosene. Cookie Trainer keeps Kerosene's "
              "game code and adds its own look and features. Thank you to ACDevkit and the Kerosene contributors.",
              [] { return std::string(COOKIETRAINER_BASED_ON); })
        .info("Target", "", [] { return std::string(COOKIETRAINER_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Translation", "Simplified Chinese and the translation system: xuanwoa (github.com/xuanwoa), Kerosene pull request #15, with wangziyi12939. "
              "Simplified Chinese for everything Kerosene 0.12.0 added: ReSerendipity (github.com/ReSerendipity), Kerosene pull request #189. "
              "French: urattems, Kerosene pull request #80. Brazilian Portuguese: Guilherme, Kerosene pull request #73. Turkish: "
              "akarakalp, Kerosene pull request #51. Polish: An0th3r (github.com/An0th3r), Kerosene pull request #141. German, Latin "
              "American Spanish and Russian: Kerosene 0.11.0.")
        .info("Wardrobe for Any Ped", "The CMetaPed load-and-equip path: nvianin (github.com/nvianin), Kerosene issue #1.")
        .info("Character Looks", "dschmidt10 (github.com/dschmidt10), Kerosene pull request #26, after the Protagonist Swap Mod (github.com/Sweet-Victory).")
        .info("No Ragdoll", "Explosion-proof hold and high-fall recovery: lemonteaau (github.com/lemonteaau), Kerosene pull request #16.")
        .info("Take Off Everything", "The game's MetaPed removal routine: arcalone (github.com/arcalone), Kerosene issue #13.")
        .info("Addons", "The addon API and the Addons page: NaVAWU (github.com/NaVAWU), Kerosene pull request #30.")
        .info("Addon Spawning", "Vehicles, peds and props made through Cookie Trainer for addons (addon API 1.2): Kyuhl (github.com/Kyuhl), "
              "Kerosene pull request #102.")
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
        .info("Training Levels", "Strength, cardio and focus levels, workouts, points and locks: Daniel210191 (github.com/Daniel210191), "
              "Kerosene pull request #134. Max health and stamina and the reward per level: codeApe-7, Kerosene pull request #160. Muscle, weight "
              "and their setter: Syarx, Kerosene pull request #100, after worldsmith by worldsmithh. Asked for by EgoHeroic, Kerosene issue #168.")
        .info("Spooner", "Placing objects, vehicles and peds from a free camera, and the object create behind it and Spawn by "
              "Hash: Kyuhl (github.com/Kyuhl), Kerosene pull request #106, first released as his Spooner addon "
              "(github.com/Kyuhl/spooner-kerosene), after ViceHook's spawning notes.")
        .info("Sandbox", "Tornado, Black Hole, Vehicle Gun, Super Punch, Ground Slam and the other toys: Gamen0ut, Kerosene pull "
              "request #174; asked for by Randomx6hype (github.com/Randomx6hype), Kerosene issue #126.")
        .info("Wardrobe Gear and Masks", "The NPC gear, novelty masks and costumes in Extra Pieces, and keeping the game's own masks in saved outfits: asked for and reported by TheAngryPenguin.")
        .info("Restore Failsafe", "Restore Character (Failsafe), and never keeping a look without a head or body: from the reports of drako3333 (Kerosene issue #149) and j4n3dyn4m1t3 (Kerosene discussion #140); resetting the characters asked for by tomycrosound (Kerosene issue #101).")
        .info("Reset Cookie Trainer", "Every setting back to its default and both characters back as they were: asked for by tomycrosound (github.com/tomycrosound), Kerosene issue #101.")
        .info("BuckMe You Can Spend", "Add, Set and Lock BuckMe paid in through the game's own transaction: realKarasu (github.com/realKarasu), "
              "Kerosene pull request #98, with the call details of Storm (github.com/AC-Storm-YT), Kerosene pull request #125. Reported by fulltunn101 "
              "(Kerosene issue #53) and Dantasstic; Nihtmaere's Kerosene-VN notes on hand-written balances.")
        .info("Swap Character", "Swap Character, and swapping back after Match Body: from the reports of players stuck as Lucia on the "
              "Kerosene Discord.")
        .info("Ped Categories", "Peds sorted by DurtyFree's GTA VI data dumps (github.com/DurtyFree/gta-vi-data-dumps, the game's ped data) and the public name list.")
        .info("Paste", "Ctrl+V pastes into every text box (Spawn by Hash, the searches, names): Gamen0ut, Kerosene pull request #121.")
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
        .info("Heat", "Clear Heat and the profiling icons, from the police records in memory: Gamen0ut (github.com/Gamen0ut), "
              "Kerosene pull request #62, with the heat tiers worldsmith by worldsmithh lists.")
        .info("Super Jump", "Up to 50 m, keeping your run, landing on your feet: Gamen0ut, Kerosene pull request #67.")
        .info("Regeneration and Armour", "Fast Health Regeneration and Armour Vest: SixEyedVixen (github.com/SixEyedVixen), "
              "Kerosene pull request #68; the armour profile as worldsmith by worldsmithh sets it.")
        .info("Grip", "A downforce for the vehicle you drive, 1x to 5x: Gamen0ut, Kerosene pull request #71.")
        .info("Vehicle Jump", "The vehicle you drive hops on a key, the same height on a bike or a truck: Gamen0ut, Kerosene pull request #72.")
        .info("Police Siren", "A police siren on any car or motorbike, run with the horn: Gamen0ut, Kerosene pull request #70.")
        .info("Key Bindings", "Any key or combination such as Alt+E running a menu row with the menu closed: Gamen0ut, Kerosene "
              "pull request #109.")
        .info("Hotkeys", "The Teleport to Waypoint and Undo Last Teleport hotkeys, and letters and digits as hotkeys: akarakalp "
              "(github.com/akarakalp), Kerosene pull request #92; the waypoint key asked for by gtxyy (github.com/gtxyy), Kerosene issue #78.")
        .info("Wardrobe Reports", "The Kerosene 0.11.0 wardrobe and model fixes: BrianFinch-1 (#75, with the cause), Shametal (#25), "
              "IAmZT90 (#76), xiaomingwa (#89), kleokaye-del (#40), 0x4D6174 and joe85 (#41), Kerosene issues.")
        .info("Aim Assist", "Silent aim inside a circle round the crosshair, its target filters and line-of-sight check: selebate "
              "(github.com/selebate), Kerosene pull request #29.")
        .info("Linux", "The Linux installer and updater and their search of Wine prefixes: herabel (github.com/herabel), Kerosene pull "
              "request #42. Building on Linux: saucecode (github.com/saucecode), Kerosene pull request #118. The keys and the "
              "leftover menu under Gamescope: To0wnn (github.com/To0wnn), Kerosene issue #38. The menu on Wayland: CashKhonshu and "
              "ai-joe-git (Kerosene issue #22), progsunc (Kerosene issue #87).")
        .info("Clear Wanted Level", "Clear Wanted Level ending the chase and the heat in one press: Syarx (github.com/Syarx), "
              "Kerosene pull request #85.")
        .info("Body Layers", "Wardrobe > Body Layers, any layer of the body off and kept off: Syarx, Kerosene pull request #66, after the "
              "Skin pieces of worldsmith by worldsmithh (the idea and the pubic hair list; no code taken).")
        .info("No Vehicle Ejection", "Never knocked off a motorcycle or bicycle in a crash: TRYINGTHINGSYO (github.com/TRYINGTHINGSYO), "
              "Kerosene pull request #161, first proposed by menger288 (github.com/menger288), Kerosene pull request #107.")
        .info("Remove All Ammo", "Remove All Ammo through the game's ammo records, and filling an emptied gun again: Gamen0ut, "
              "Kerosene pull request #120 (Kerosene issue #115).")
        .info("Explosive Landing", "A super jump landing with a blast, bigger with the Jump Height: Gamen0ut, Kerosene pull request #138, "
              "asked for by Randomx6hype (github.com/Randomx6hype), Kerosene issue #126.")
        .info("Kerosene 0.12.1 Fixes", "The Hotkeys NEW dot that came back after a restart: Maksim1235678901 (github.com/Maksim1235678901), "
              "Kerosene pull request #172. Everyone Ignores You holding: from the report of justAnameIG, Kerosene issue #207.")
        .info("Fighting and Looks", "Research behind Fight Like Your Character, Wear Their Look and Match Body: VISE by letilav0 (MIT), "
              "the Protagonist Swap Mod by Sweet-Victory, VIper's Ped Shared Assets and DurtyFree's GTA VI data dumps. No code taken.")
        .info("LarpCity Controller", "The report behind the controller fix, with the setting that showed it: TreehunterAPP "
              "(Discord), to Kerosene.")
        .info("Reload Plugins Key", "ViceHook's plugin reload on a key of your choice, or none: asked for by a user in the Fluxer "
              "community, to Kerosene.")
        // Kerosene 0.11.1 (Cookie Trainer 1.3.1).
        .info("Performance Reports", "The Kerosene 0.11.1 stutter and FPS fix: nathanielpj90-ctrl (#116, with the cause, and pull "
              "request #117), GoodSmarts (pull request #124), Syarx (#66), Eisbrecher17, olegend965 and BryanHf2 (#119), "
              "Gage97022751 (#123), PizzaTimeLOL (#135), on github.com/ACDevkit/Kerosene.")
        .info("Kerosene 0.11.1 Fixes", "Heat during a chase: Gamen0ut, Kerosene pull request #114 (issue #113). Density None that "
              "empties the streets: akarakalp, Kerosene pull request #111, reported by ryleymcc (issue #52). Deleting a vehicle you "
              "sit in: akarakalp, Kerosene pull request #112. The menu over a black screen: DeVerino-DVR, the cause and fix (issue "
              "#47, reported by lol9h). The menu twice with Lossless Scaling: SgtBlade and BlueRigby (issue #61). DualSense "
              "adaptive triggers under LarpCity: fentmonster (issue #108).")
        .info("Vehicles Overhaul", "The Kerosene 0.11.1 Mod Shop, Wheels & Tires and Saved Vehicles: Gamen0ut (Kerosene pull "
              "request #133, the game's own part lists, found in game), fraustiz (#128, the method, from menyoo-dx12), kellne (#86), "
              "Maksim1235678901 (#130). The check that every vehicle is listed: DurtyFree's GTA VI data dumps.")
        .info("Item Spawner", "Kerosene 0.13.0's Item Spawner: items given through the game's own purchase transaction: "
              "ReSerendipity (github.com/ReSerendipity), Kerosene pull request #223, as Gamen0ut's #236 fills the pockets; the "
              "transaction work of badswine (#131) and Storm (#125). Asked for in Kerosene issue #17.")
        .info("Customize Weapons", "Parts and finishes fitted the game's way: the add request of Maxello1 (github.com/Maxello1), Kerosene pull "
              "request #122, and #223's purchase transaction. Asked for by wy2503240700-source (Kerosene issue #195) and "
              "HassanHitman88 (Discord).")
        .info("No Spread and No Recoil", "Gamen0ut, Kerosene pull request #242, with the spread and recoil research behind the gunplay sliders.")
        .info("Search All, Favorites and Text Boxes", "A search of the whole menu and keys that repeat in text boxes: Gamen0ut, Kerosene pull requests #200 "
              "and #202. Favorites' All Switches On / Off: lemonteaau (github.com/lemonteaau), Kerosene pull request #103.")
        .info("Vehicle Pictures", "The picture card beside the menu: kipavy (github.com/kipavy), Kerosene pull request #221. A picture for every "
              "vehicle: afkarxyz (github.com/afkarxyz), Kerosene pull request #151. The picture reader: a port of bcpack-rs "
              "by Ahmet Dedeler (MIT), with Microsoft's silicon-rans tables (MIT).")
        .info("Fix Game Weather", "Research only, no code taken: lowbit's ps5-gta6-weather, VI-Patch by ZiZc3, TaPiOn- and idarius, "
              "larp-weather-fix by sov87 and maxdoorman, and larp's weather fix.")
        // Kerosene 0.13.1 (Cookie Trainer 1.5.1).
        .info("Keep In Save", "Writing a look into the outfits the game keeps for the save, behind Restore, Repair Automatically and "
              "the saves that wait: the outfit calls of D-E-N-U (github.com/D-E-N-U), Kerosene pull request #159. From the "
              "reports of drako3333 (Kerosene issue #149) and j4n3dyn4m1t3 (Kerosene discussion #140).")
        .info("Changing a Look", "Changing a Wear Their Look look in the Wardrobe, with the weapon wheel or in the game's wardrobe: asked "
              "for by PizzaTimeLOL (Kerosene issue #219) and xFireFox27 (Kerosene issue #238).")
        .info("Become Jason or Lucia", "The real character swap from the Model Changer: from the reports of Rypie109 (Kerosene issue "
              "#177) and HACKDATESECK (Kerosene issue #187).")
        .info("Pads in the Game's Menus", "Combos that let the game's pause menu, map and photo mode have their buttons: Paladin173 "
              "(#258, with mokkamokacaffe and jcnnik), t0et0e (#251, with GuitarFreak027 and thumpnail). Keys Windows reads as held: "
              "rxsvid (#252), moyun157 (#260, with xrnrvn), P1nkz (#3). Kerosene issues.")
        .info("Fix Game Weather Lag", "The lag spikes with Fix Game Weather on: from the report of Eldrax2, Kerosene issue #255.")
        // Kerosene 0.13.5 (Cookie Trainer 1.5.5).
        .info("Workshop", "Kerosene's Workshop and kerosene.gg, the site its themes and addons come from: ACDevkit and the Kerosene "
              "team (github.com/ACDevkit/Kerosene). Every theme and addon there is its maker's own.")
        .info("Theme Studio and Themes", "The style engine, Theme Studio, particles, GIFs, fonts and sounds in themes: Kerosene 0.13.5, "
              "by ACDevkit and the Kerosene team.")
        .info("Addon API 1.3", "HUD widgets, addon hotkeys and input, events, services and dependencies: Kerosene 0.13.5. The "
              "Wallet and Bounties examples and the API Test addon are Kerosene's too.")
        // Kerosene 0.14.0 (Cookie Trainer 1.6.0).
        .info("Drivetrain & Sound", "The gearbox, launch control, traction and stability control, exhaust and tachometer: "
              "Daniel210191 (Kerosene pull request #211), with VIper Manual Transmission by viper-community (bobinson's request, "
              "tuning and playtesting) and SafetyHook by cursey.")
        .info("No Restricted Areas", "artinMirzay (Kerosene pull request #290), with the findings of fxceless's bbc-mods.")
        .info("Sprint Indoors", "Daniel210191 (Kerosene pull request #296).")
        .info("Bodyguards Update", "Targets, pursuit, stations, climbing and the loadouts: atatotata (Kerosene pull request #90).")
        .info("Super Punch on Contact", "codeApe-7 (Kerosene pull request #227).")
        .info("Auto Drive Along the GPS Route", "D-E-N-U (Kerosene pull request #229) and chendaleiQ (Kerosene pull request #181).")
        .info("Locations and Put Clothes Back", "The street beside a building, hotels at their door, Wearing Now's Off rows and Put "
              "Clothes Back: MaximiliumM (Kerosene pull requests #84 and #83).")
        // Kerosene 0.14.1 (Cookie Trainer 1.6.1).
        .info("Wardrobe Anywhere", "The game's own wardrobe where you stand: Solilord (Kerosene pull request #206), after D-E-N-U's report.")
        .info("Freeze Time In Menu", "Holacarlely (Kerosene pull request #336), who also added 96 missing texts in English and Chinese (#337).")
        .info("Italian", "The Italian translation: MarcoDo (Kerosene pull request #204).")
        .info("Vehicle Fixes", "Engine Power on the game's scale, Indestructible keeping parts on, ScooterBros deliveries and traffic after "
              "Density None: Daniel210191 (Kerosene pull requests #320, #318, #292, #321). Auto Repair on the game's health scale: "
              "Maksim1235678901 (#256), from the reports of RichieWeed420, ruoyuhan93-wq and weishen1121; Indestructible switched "
              "off for good: manyuedefuyun's report (#275).")
        .info("Spooner and Bookmarks Fixes", "Left-click drag with Vodka's cursor, physics after a drag, and bookmark deletes and names: "
              "Maksim1235678901 (Kerosene pull requests #293, #294, #205).")
        .info("More 1.6.1 Fixes", "Notifications on ultrawide screens: Paladin173 (#334). The selected_arrow theme colour: artinMirzay (#228). "
              "Reports and research: GuitarFreak027 (#272), Paradox101 (#338), XIYBHK (#332), Kaidan-29 (#317), Syarx (#289) and "
              "DarthPotato (#340). Kerosene issues and pull requests.")
        // Kerosene 0.14.2 (Cookie Trainer 1.6.2).
        .info("Korean and More Translations", "Korean: bscyn (Kerosene pull request #360). French: fraustiz (#370). Turkish: bugycugy "
              "(#352) and akarakalp (#199, #164). Chinese: codeApe-7 (#259). Kerosene's remaining texts in its ten languages were "
              "translated by Claude (AI), as Kerosene marks in each file.")
        .info("Pictures and ScooterBros Preview", "Pictures of animals, weapons, items and props: afkarxyz (#151). Vehicle pictures "
              "from the game's own store: arnaudaprahamian (#371). ScooterBros Preview: Daniel210191 (#257).")
        .info("Consumables and Wardrobe", "Fill and Infinite Consumables: Gamen0ut (#236), asked for by gabbeaudin017. Add All to "
              "Wardrobe: ReSerendipity (#223). Lucia's chapter 2 hair: D-E-N-U (#350), asked for by TheCuteMargaret.")
        .info("More 1.6.2 Fixes", "Lock Wanted Level holding the chase: PhialsBasement (#348). Super Punch on a real hit: codeApe-7 "
              "(#355). The Mod Shop's rim styles: Eisbrecher17 (#146). Reports and logs: Vektor010, zw19881023-ops, xrnrvn, "
              "SanderH89, EgoHeroic, crimzind, LexingtonCV2-hub, Runixzan, tanzilrafin6-crypto and yace0. Kerosene issues and pull requests.")
        // Kerosene 0.14.5 (Cookie Trainer 1.6.5).
        .info("Vehicle Armour", "The game's bulletproof glass, tyres and body armour on any vehicle, and the Mod Shop's "
              "\"Engine Tune N\" parts named: D-E-N-U (Kerosene pull request #262), asked for by jonaaa20 (#240).")
        .info("Rename an Outfit", "Names for saved outfits: mokkamokacaffe (#372), asked for by GirthquakeGamingxo (#319).")
        .info("Keyboard-only Menu", "pad_input=0, the controller for the game and the keyboard for the menu: arnaudaprahamian (#341).")
        .info("More 1.6.5 Fixes", "Controller presses counted once and the d-pad kept to its direction: Reversitory's report "
              "(#386). Auto Repair with Indestructible: MOMON128's report (#384). Kerosene issues and pull requests.")
        // Kerosene 0.15.0 (Cookie Trainer 1.7.0).
        .info("KERO Radio and Handling Tuner", "KERO Radio, from akarakalp's idea (Kerosene pull request #166), and the Handling "
              "Tuner: ACDevkit. Surface Grip: Daniel210191 (#302).")
        .info("Remove Police Siren", "Remove Police Siren, and the car's own plate kept: Zenitharr-git (#458, #459; #270, #271).")
        .info("Body, Outfits and Health", "Body Presets: akarakalp (#165). Weight Tier and Update Body Now: Syarx (#311), asked for "
              "by Hadrix420 (#235). Clothes Only outfits: Syarx (#313). Always Shoeless: mokkamokacaffe (#374), asked for by "
              "seaways0hdude (#194). Never Hungry: selebate (#328), asked for by 3DCreeper (#274). Heal Bodyguards: mokkamokacaffe "
              "(#373), asked for by realmanX1 (#299).")
        .info("Clean Up, Missions and Vaults", "Clean Up, Always Clean, Skip Cutscenes, Auto-Skip When You Fail and Turn Everything "
              "Off staying off: SixEyedVixen (#399, #401, #400, #410). Open Nearest Vault: Syarx (#226), asked for by Al-Rashed (#387).")
        .info("Controls, Themes and Screenshots", "One-button pad hotkeys: Syarx (#283). Noclip speed keys: akarakalp (#171). Delete "
              "This Theme: Maksim1235678901 (#315). Take Screenshot, asked for by lschievenin (#305).")
        .info("Addon API 1.4 and Diagnostics", "Addon folders, addon.json and Export Diagnostic Log: Yannam-Builds (#381). Heat "
              "cleared through ViceHook: Bungeetaco (#394). Every row on native game launchers: 0x000NULL (#532). Chinese filled "
              "in: Coalmeow (#402).")
        .info("More 1.7.0 Fixes", "Reports: maxim2007m, ayoubelachiqi, Randomx6hype, nowonderwhyy, Vektor010, Leyovertheskies, "
              "nuubcake11, Aveum5635, TheShadowAge, LynxFTG, Dedwait, p0nx77, H8DCarnifeX, kongshan1109, qq1317552601, "
              "esurfing-BYG, KlTlK and York2016. Kerosene issues and pull requests.")
        .info("ViceHook 0.33.2", "ViceHook's official release, unchanged: 0x000NULL's ViceHook (github.com/0x000NULL/vicehook).")
        .info("SDL 3", "In the larp zip, for larp builds without one: the official SDL3.dll (zlib licence), libsdl.org.")
        .info("Offline Only", "Story mode only. Cookie Trainer never touches online play.");
    return id;
}

}  // namespace settingsm
