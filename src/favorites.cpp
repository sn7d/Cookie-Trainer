// Favorites: any menu row starred with Space (pad X), listed on the main menu's Favorites page.
//
// A row is known by its key: the page title and the row's label ("row:Player>God Mode"), or, for the rows a page
// builds on the fly (a vehicle, a ped, a location), a key of its own that a resolver turns back into the row
// ("veh:...", "ped:...", "loc:..."). favorites.txt keeps "label|page|key" per star, so the page lists them in
// the order they were starred, across restarts.
//
// The Favorites page shows copies of the real rows: a toggle there is the same setting, an action does the same
// thing, a link opens the same page. Where the row comes from:
//   1. a copy kept this session (taken when it was starred, or whenever a starred row is drawn),
//   2. its module's resolver (vehicles, peds, locations),
//   3. the menus built at start (every page that isn't rebuilt on the fly),
//   otherwise a "not found yet" line, until its page has been opened once.
#include "cookietrainer.h"

#include <map>

namespace favorites {
namespace {
std::vector<Entry> g_list;
std::map<std::string, ui::Item> g_live;
std::map<std::string, std::function<bool(const std::string&, ui::Menu&)>> g_resolvers;
int g_menu = -1;

std::wstring path() { return util::dataDir() + L"favorites.txt"; }

std::string clean(std::string s) {
    for (char& c : s) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    return util::trim(s);
}

void save() {
    std::string out = "# Cookie Trainer favorites: label|page|key, in the order they were starred. Star or unstar rows in the menu\n"
                      "# with Space (pad X). The key is the last field and may itself hold '|'.\n";
    for (const Entry& e : g_list) out += clean(e.label) + "|" + clean(e.menu) + "|" + e.key + "\n";
    if (!util::writeFile(path(), out)) util::notify("Couldn't save favorites.txt");
}

ui::Item copyFor(const ui::Item& src, const Entry& e) {
    ui::Item it = src;
    it.favKey = e.key;
    it.icon.clear();
    it.noFav = false;
    if (!e.menu.empty() && it.desc.rfind(e.menu + ": ", 0) != 0) it.desc = e.menu + ": " + it.desc;
    return it;
}

// A row on a page built at start (or as last built) with this key.
const ui::Item* findBuilt(const std::string& key, std::string* menuTitle) {
    for (int id = 0; id < ui::menuCount(); ++id) {
        if (id == g_menu) continue;
        const ui::Menu& m = ui::get(id);
        for (const ui::Item& it : m.items)
            if (keyOf(m, it) == key) {
                if (menuTitle) *menuTitle = m.title;
                return &it;
            }
    }
    return nullptr;
}

void rebuild(ui::Menu& page) {
    if (g_list.empty()) {
        page.info("No favorites yet",
                  "Press Space (X on a pad) on any option in the menu to star it: it shows up here, and stays here after a "
                  "restart. Press it again to take the star off.")
            .nofav();
        return;
    }
    for (const Entry& e : g_list) {
        auto live = g_live.find(e.key);
        if (live != g_live.end()) { page.items.push_back(copyFor(live->second, e)); continue; }
        const std::string prefix = e.key.substr(0, e.key.find(':'));
        auto r = g_resolvers.find(prefix);
        ui::Menu tmp;
        if (r != g_resolvers.end() && r->second(e.key.substr(prefix.size() + 1), tmp) && !tmp.items.empty()) {
            tmp.items.back().favKey = e.key;
            page.items.push_back(copyFor(tmp.items.back(), e));
            continue;
        }
        const ui::Item* it = findBuilt(e.key, nullptr);
        if (!it && !e.menu.empty()) {  // on a page that builds its rows when opened: build it now, the way opening would
            for (int id = 0; id < ui::menuCount() && !it; ++id) {
                ui::Menu& m = ui::get(id);
                if (id == g_menu || !m.rebuild || !m.items.empty() || m.title != e.menu) continue;
                m.rebuild(m);
                it = findBuilt(e.key, nullptr);
            }
        }
        if (it) { page.items.push_back(copyFor(*it, e)); continue; }
        page.info(e.label, "Not found yet: it's on the " + (e.menu.empty() ? std::string("page you starred it on") : "\"" + e.menu + "\" page") +
                               ", which builds its rows when you open it. Open that page once and it works from here again. "
                               "Space (pad X) removes it.",
                  [] { return std::string("not found yet"); })
            .fav(e.key);
    }
}
}  // namespace

std::string keyOf(const ui::Menu& m, const ui::Item& it) {
    if (!it.favKey.empty()) return it.favKey;
    return "row:" + m.title + ">" + it.label;
}

bool has(const std::string& key) {
    for (const Entry& e : g_list) if (e.key == key) return true;
    return false;
}

bool toggle(const ui::Menu& m, const ui::Item& it) {
    const std::string key = keyOf(m, it);
    for (size_t i = 0; i < g_list.size(); ++i)
        if (g_list[i].key == key) {
            g_list.erase(g_list.begin() + long(i));
            g_live.erase(key);
            save();
            return false;
        }
    // Starred from the Favorites page itself can't happen (every row there is starred), so the page is m.
    g_list.push_back({key, it.label, g_menu >= 0 && &m == &ui::get(g_menu) ? std::string() : m.title});
    if (!(g_menu >= 0 && &m == &ui::get(g_menu))) g_live[key] = it;
    save();
    return true;
}

void remember(const ui::Menu& m, const ui::Item& it) {
    if (g_menu >= 0 && &m == &ui::get(g_menu)) return;  // copies of copies would stack the "Page: " prefix
    g_live.emplace(keyOf(m, it), it);  // drawn every frame: the first copy is kept
}

const std::vector<Entry>& list() { return g_list; }
int count() { return int(g_list.size()); }

void load() {
    g_list.clear();
    for (const std::string& raw : util::readLines(path())) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1);
        if (b == std::string::npos) continue;
        Entry e{l.substr(b + 1), util::trim(l.substr(0, a)), util::trim(l.substr(a + 1, b - a - 1))};
        if (e.key.empty() || has(e.key)) continue;
        if (e.label.empty()) e.label = e.key;
        g_list.push_back(e);
    }
    util::log("favorites: %zu loaded", g_list.size());
}

void addResolver(const std::string& prefix, std::function<bool(const std::string&, ui::Menu&)> fn) {
    g_resolvers[prefix] = std::move(fn);
}

int buildMenu() {
    if (g_menu >= 0) return g_menu;
    g_menu = ui::create("Favorites", "favorites");
    ui::get(g_menu).rebuild = rebuild;
    return g_menu;
}
int menuId() { return g_menu; }
}  // namespace favorites
