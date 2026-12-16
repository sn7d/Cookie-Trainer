// Cookie Trainer - the first-start tour: four short pages shown the first time the menu opens, then the theme.
// Select goes to the next page, Back closes it. The last page picks the theme live: the screen dims around the
// menu and arrows beside the row show that Left / Right changes it; Select keeps it. Done once (tour_done=1 in settings.ini); Menu Settings > Show Tour Again.
#include "cookietrainer.h"

namespace tour {
namespace {
struct Step { const char* title; const char* row; const char* text; };
int g_menu = -1, g_step = 0;
bool g_checked = false;

std::string openKeys() { return ui::keyName(ui::hotkey(ui::Hotkey::Menu)) + " (controller: RB + d-pad Left)"; }

void markDone() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    if (ini.geti("tour_done", 0)) return;
    ini.seti("tour_done", 1);
    ini.save(util::dataDir() + L"settings.ini", "# Cookie Trainer settings (written by the menu; safe to edit while the game is closed)\n");
}
}  // namespace

void show() {
    g_step = 0;
    markDone();
    if (!ui::isOpen()) ui::open();  // the main menu under it, so Back lands there
    ui::push(g_menu);
}

int buildMenu() {
    g_menu = ui::create("Quick Tour", "main_menu");
    ui::get(g_menu).noIndex = true;
    ui::get(g_menu).rebuild = [](ui::Menu& m) {
        const std::string open = openKeys();
        const Step steps[] = {
            {"Welcome", "Welcome to Cookie Trainer",
             "A quick look around: five pages, the last one picks your theme. Select (Enter / A) for the next one, Back (Backspace / B) to skip the tour."},
            {"Moving Around", "Getting around the menu",
             "Up/Down picks a row, Left/Right changes a value, Select opens a page or switches a toggle, Back goes up a "
             "page. The menu opens and closes with OPENKEY."},
            {"Favorites", "Star what you use most",
             "Press Space or = (controller: X) on any row to add it. They're on the Favorites page, the second row of "
             "the main menu."},
            {"Search", "Find anything",
             "Search All on the main menu (or / on any page) finds any option by name (\"god\", \"speed\", \"rain\") and takes you to it. "
             "Menu Settings has Remember Toggles, Profiles, the menu's size and this tour again. Last: pick your theme."},
        };
        const int n = int(std::size(steps)) + 1;  // + the theme
        g_step = std::max(0, std::min(n - 1, g_step));
        ui::spotlight(g_step == n - 1);
        if (g_step == n - 1) {
            m.title = util::fmt("Quick Tour %d/%d: Your Look", n, n);
            m.list("Theme", &ui::settings.accent, ui::themeNames(), "Pick how the menu looks: Left/Right tries each theme "
                   "on the spot, Select keeps it and ends the tour. You can change it any time in Menu Settings > Theme.",
                   [] { settingsm::save(); })
                .onPress([] { settingsm::save(); ui::spotlight(false); ui::pop(); })
                .nofav();
            return;
        }
        const Step& s = steps[g_step];  // g_step < n - 1 here
        std::string text = s.text;
        if (const size_t at = text.find("OPENKEY"); at != std::string::npos) text.replace(at, 7, open);
        m.title = util::fmt("Quick Tour %d/%d: %s", g_step + 1, n, s.title);
        m.action(s.row, text, [] {
             ++g_step;
             ui::refresh();
         })
            .val([] { return std::string("Next >"); })
            .nofav();
    };
    return g_menu;
}

// Shows the tour the first time the menu is opened (no tour_done in settings.ini).
void tick() {
    if (g_menu < 0) return;
    if (!ui::isOpen() || ui::currentMenu() != g_menu) ui::spotlight(false);  // left the tour (Back, closed the menu)
    if (g_checked || !ui::isOpen()) return;
    g_checked = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    if (ini.geti("tour_done", 0)) return;
    util::log("tour: first start, showing the Quick Tour");
    show();
}
}  // namespace tour
