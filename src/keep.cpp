// Cookie Trainer - Remember Toggles: your switches, sliders and choices come back after a restart (opt in, Menu Settings).
//
// Which: every toggle, number and list on the pages you reach from the main menu, found the way Search Menu finds them
// (pages a link's own "before" step fills, like a vehicle category, are left out). Each is saved in settings.ini as
// keep.<page>><label>=value. Never brought back (they change the world, the clock or the story, or could trap you):
// the pages and rows in kSkipPages / kSkipRows below.
// When: values are written within 2 s of a change, only while Remember Toggles is on. They're put back once per game
// start, 5 s after your character exists, through the row's own change handler, exactly as if you had pressed it.
// Experimental rows are only put back while Experimental Options is on.
#include "cookietrainer.h"

#include <iterator>
#include <map>
#include <set>

namespace keep {
namespace {
const char* const kSkipPages[] = {"Menu Settings", "Hotkeys", "Diagnostics", "About", "World", "Time & Weather",
                                  "Mission Weather", "Story & Mission", "Cash / BuckMe", "Wardrobe", "Wearing Now",
                                  "Outfits", "Animations", "Build a Loadout", "Search Results", "Favorites",
                                  "Report a Problem", "Shops", "Quick Tour", "Addons"};  // Addons: addons keep their own values
const char* const kSkipRows[] = {"Freeze Player", "Noclip", "Ghost Observer Mode", "Detached Freecam", "First Person",
                                 "First Person In Vehicles", "Stars", "Lock Tasks", "Riot Mode", "Riot Includes You",
                                 "Freeze Traffic & Peds", "Keep Area Clear", "Stay Undressed", "Gravity",
                                 "Show Rejected Models"};

struct Slot {
    std::string key, page, label;
    ui::Item item;  // a copy: type, pointer, limits, change handler, badge
};
std::vector<Slot> g_slots;
bool g_found = false;
std::map<std::string, std::string> g_written;
double g_nextSave = 0, g_since = -1;
bool g_applied = false;

bool skipped(const char* const* list, size_t n, const std::string& s) {
    for (size_t i = 0; i < n; ++i)
        if (s == list[i]) return true;
    return false;
}

void walk(int id, std::set<int>& seen) {
    if (!seen.insert(id).second) return;
    ui::Menu& m = ui::get(id);
    if (m.noIndex || skipped(kSkipPages, std::size(kSkipPages), m.title)) return;
    if (m.rebuild) {
        m.items.clear();
        m.rebuild(m);
    }
    if (m.items.size() > 120) return;
    const std::vector<ui::Item> items = m.items;
    for (const ui::Item& it : items) {
        if (it.type == ui::Type::Link) {
            if (it.target >= 0 && !it.fn && it.badge != ui::Badge::NA) walk(it.target, seen);
            continue;
        }
        if (!it.adjustable() || it.badge == ui::Badge::NA || skipped(kSkipRows, std::size(kSkipRows), it.label)) continue;
        if ((it.type == ui::Type::Toggle && !it.b) || ((it.type == ui::Type::Int || it.type == ui::Type::List) && !it.i) ||
            (it.type == ui::Type::Float && !it.f))
            continue;
        g_slots.push_back({"keep." + m.title + ">" + it.label, m.title, it.label, it});
    }
}

void find() {
    if (g_found) return;
    g_found = true;
    std::set<int> seen;
    walk(0, seen);
    util::log("keep: %zu options can be remembered", g_slots.size());
}

std::string valueOf(const ui::Item& it) {
    switch (it.type) {
    case ui::Type::Toggle: return *it.b ? "1" : "0";
    case ui::Type::Int: case ui::Type::List: return std::to_string(*it.i);
    case ui::Type::Float: return util::fmt("%g", *it.f);
    default: return std::string();
    }
}

// Sets the value (clamped to the row's range) and runs the row's own change handler. True if it changed.
bool put(const ui::Item& it, const std::string& v) {
    if (v == valueOf(it)) return false;
    switch (it.type) {
    case ui::Type::Toggle: *it.b = v == "1"; break;
    case ui::Type::Int: *it.i = std::max(it.imin, std::min(it.imax, atoi(v.c_str()))); break;
    case ui::Type::List:
        if (it.opts.empty()) return false;
        *it.i = std::max(0, std::min(int(it.opts.size()) - 1, atoi(v.c_str())));
        break;
    case ui::Type::Float: *it.f = std::max(it.fmin, std::min(it.fmax, float(atof(v.c_str())))); break;
    default: return false;
    }
    if (it.fn) it.fn();
    return true;
}
}  // namespace

void save() {
    if (!ui::settings.remember) return;
    find();
    std::map<std::string, std::string> now;
    for (const Slot& s : g_slots) now[s.key] = valueOf(s.item);
    if (now == g_written) return;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    for (const auto& [k, v] : now) ini.set(k, v);
    ini.seti("remember_toggles", 1);
    ini.save(util::dataDir() + L"settings.ini", "# Cookie Trainer settings (written by the menu; safe to edit while the game is closed)\n");
    g_written = now;
}

int apply() {
    find();
    util::Ini ini;
    if (!ini.load(util::dataDir() + L"settings.ini")) return 0;
    int changed = 0;
    for (const Slot& s : g_slots) {
        const std::string v = ini.get(s.key, "\x01");
        if (v == "\x01") continue;
        if (s.item.badge == ui::Badge::Exp && !ui::settings.experimental) continue;
        if (put(s.item, v)) {
            ++changed;
            util::log("keep: %s > %s = %s", s.page.c_str(), s.label.c_str(), v.c_str());
        }
    }
    for (const Slot& s : g_slots) g_written[s.key] = valueOf(s.item);
    return changed;
}

void tick(double now) {
    if (!g_applied) {
        if (!game::me().valid()) { g_since = -1; return; }
        if (g_since < 0) g_since = now;
        if (now - g_since < 5.0) return;
        g_applied = true;
        if (ui::settings.remember) {
            const int n = apply();
            if (n) util::notify("Remember Toggles: %d option%s back as you left them", n, n == 1 ? "" : "s");
        }
        return;
    }
    if (now < g_nextSave) return;
    g_nextSave = now + 2.0;
    save();
}

int count() {
    find();
    return int(g_slots.size());
}

}  // namespace keep
