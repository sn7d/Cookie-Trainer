// Cookie Trainer - Search Menu: find any option by name, anywhere in the menu, and jump to it.
//
// The index walks the menu from the main menu through every link, the way you would, building each page's rows the
// way opening it would (its rebuild), but never running a row or a link's own "before" step (a page such a link
// opens is filled from what that step sets, so it isn't walked). Pages flagged noIndex,
// and pages with more than kMaxRows rows (the vehicle, ped, location and wardrobe lists, which have their own
// search), are left out. A result opens its page with the row selected: nothing is switched on by surprise.
#include "cookietrainer.h"

#include <set>

namespace search {
namespace {
constexpr size_t kMaxRows = 120;   // longer pages are model lists with their own search
constexpr size_t kMaxResults = 60;

struct Entry {
    std::string label, lower, desc, crumb;
    std::vector<int> path;  // menu ids, 0 first; the row is on the last one
};
std::vector<Entry> g_index;
bool g_built = false;
int g_results = -1;
std::string g_query;
std::vector<size_t> g_hits;

void walk(int id, std::vector<int>& path, std::vector<std::string>& names, std::set<int>& seen) {
    if (!seen.insert(id).second) return;
    ui::Menu& m = ui::get(id);
    if (m.noIndex || id == g_results) return;
    if (m.rebuild) {
        m.items.clear();
        m.rebuild(m);
    }
    if (m.items.size() > kMaxRows) return;
    path.push_back(id);
    // copy first: building a child page can't touch this page's rows, but keep the walk independent of them
    const std::vector<ui::Item> items = m.items;
    for (const ui::Item& it : items) {
        if (it.label.empty()) continue;
        std::string crumb;
        for (const std::string& n : names) crumb += n + " > ";
        g_index.push_back({it.label, util::lower(it.label), it.desc, crumb + it.label, path});
        // A link with its own "before" step fills its page from what that step sets (a vehicle or ped category, a
        // bookmark): the page isn't the same page from search, so it isn't walked.
        if (it.type == ui::Type::Link && it.target >= 0 && it.badge != ui::Badge::NA && !it.fn) {
            names.push_back(it.label);
            walk(it.target, path, names, seen);
            names.pop_back();
        }
    }
    path.pop_back();
}

void build() {
    g_index.clear();
    std::vector<int> path;
    std::vector<std::string> names;
    std::set<int> seen;
    walk(0, path, names, seen);
    g_built = true;
    util::log("search: %zu options indexed", g_index.size());
}

void find(const std::string& q) {
    g_query = q;
    g_hits.clear();
    const std::string lq = util::lower(util::trim(q));
    if (lq.empty()) return;
    std::vector<size_t> starts, inside, inDesc;
    for (size_t i = 0; i < g_index.size(); ++i) {
        const Entry& e = g_index[i];
        const size_t at = e.lower.find(lq);
        if (at == 0) starts.push_back(i);
        else if (at != std::string::npos) inside.push_back(i);
        else if (util::lower(e.desc).find(lq) != std::string::npos) inDesc.push_back(i);
    }
    for (auto* v : {&starts, &inside, &inDesc})
        for (size_t i : *v)
            if (g_hits.size() < kMaxResults) g_hits.push_back(i);
}
}  // namespace

int buildMenu() {
    g_results = ui::create("Search Results", "main_menu");
    ui::Menu& r = ui::get(g_results);
    r.noIndex = true;
    r.rebuild = [](ui::Menu& m) {
        m.title = "Search: " + g_query;
        if (g_hits.empty()) {
            m.info("Nothing found", "No option has \"" + g_query + "\" in its name or description. Try a shorter word "
                   "(\"god\", \"speed\", \"weather\").").nofav();
            m.action("Search Again...", "Type another word.", [] { prompt(); }).nofav();
            return;
        }
        for (size_t i : g_hits) {
            const Entry& e = g_index[i];
            m.action(e.label, e.crumb + "  |  " + e.desc, [i] {
                 const Entry& hit = g_index[i];
                 ui::goTo(hit.path, hit.label);
             })
                .val([] { return std::string("Go"); })
                .nofav();
        }
    };
    return g_results;
}

void prompt() {
    ui::textInput("Search the menu:", "", [](const std::string& typed) {
        if (util::trim(typed).empty()) return;
        if (!g_built) build();
        find(typed);
        util::log("search \"%s\": %zu results", typed.c_str(), g_hits.size());
        if (ui::currentMenu() == g_results) ui::refresh();
        else ui::push(g_results);
    });
}

void invalidate() { g_built = false; }

}  // namespace search
