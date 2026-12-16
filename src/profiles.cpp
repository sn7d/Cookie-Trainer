// Cookie Trainer - Profiles (Menu Settings > Profiles): named copies of your settings and favorites.
// Each profile is a folder, CookieTrainer\profiles\<name>\, holding its settings.ini (menu look, hotkeys and the
// remembered options) and favorites.txt. profiles.txt lists them in order. Loading one copies both back and reads
// them again, so the theme, the favorites and the remembered options switch at once.
#include "cookietrainer.h"

namespace profiles {
namespace {
const char* const kFiles[] = {"settings.ini", "favorites.txt"};
const char* const kLastUsed = "Last Used";
std::vector<std::string> g_names;
int g_sel = -1, g_profileMenu = -1;
double g_deleteArmed = 0, g_overwriteArmed = 0;
bool g_loaded = false, g_savedLastUsed = false;

std::wstring root() { return util::dataDir() + L"profiles\\"; }
std::wstring folder(const std::string& name) { return root() + util::toWide(name) + L"\\"; }
std::wstring listPath() { return util::dataDir() + L"profiles.txt"; }

// Letters, digits, spaces, - and _ only, so the name is always a valid folder name.
std::string clean(const std::string& in) {
    std::string out;
    for (unsigned char c : in)
        if (isalnum(c) || c == ' ' || c == '-' || c == '_') out += char(c);
    out = util::trim(out);
    return out.substr(0, 32);
}
int find(const std::string& name) {
    for (size_t i = 0; i < g_names.size(); ++i)
        if (util::lower(g_names[i]) == util::lower(name)) return int(i);
    return -1;
}
void loadList() {
    g_loaded = true;
    g_names.clear();
    for (const std::string& line : util::readLines(listPath())) {
        const std::string n = clean(line);
        if (!n.empty() && line[0] != '#' && find(n) < 0) g_names.push_back(n);
    }
}
void saveList() {
    std::string out = "# Cookie Trainer profiles, one name per line (each is a folder in profiles\\)\n";
    for (const std::string& n : g_names) out += n + "\n";
    util::writeFile(listPath(), out);
}

// Copies your current settings and favorites into the profile. Returns false if it couldn't write them.
bool store(const std::string name) {  // by value: it may be an entry of g_names, which this can grow
    settingsm::save();
    keep::save();
    CreateDirectoryW(root().c_str(), nullptr);
    CreateDirectoryW(folder(name).c_str(), nullptr);
    bool ok = true;
    for (const char* f : kFiles) {
        const std::wstring from = util::dataDir() + util::toWide(f), to = folder(name) + util::toWide(f);
        if (!util::fileExists(from)) { DeleteFileW(to.c_str()); continue; }  // no favorites yet: none in the profile
        ok = CopyFileW(from.c_str(), to.c_str(), FALSE) && ok;
    }
    if (find(name) < 0) { g_names.push_back(name); saveList(); }
    util::log("profiles: saved \"%s\"%s", name.c_str(), ok ? "" : " (a file couldn't be copied)");
    return ok;
}

void load(const std::string name) {  // by value, as store()
    if (!util::fileExists(folder(name) + L"settings.ini")) return util::notify("Profile \"%s\" has no saved settings", name.c_str());
    // The first load of a session keeps what you had, so you can go back to it.
    if (!g_savedLastUsed && util::lower(name) != util::lower(kLastUsed)) { store(kLastUsed); g_savedLastUsed = true; }
    for (const char* f : kFiles) {
        const std::wstring from = folder(name) + util::toWide(f), to = util::dataDir() + util::toWide(f);
        if (util::fileExists(from)) CopyFileW(from.c_str(), to.c_str(), FALSE);
        else DeleteFileW(to.c_str());
    }
    settingsm::load();
    favorites::reload();
    const int changed = ui::settings.remember ? keep::apply() : 0;
    util::log("profiles: loaded \"%s\" (%d remembered options changed)", name.c_str(), changed);
    util::notify("Profile \"%s\" loaded", name.c_str());
}

void askName(const std::string& initial, std::function<void(const std::string&)> done) {
    ui::textInput("Profile name:", initial, [done](const std::string& typed) {
        const std::string n = clean(typed);
        if (n.empty()) return util::notify("Use letters, numbers, spaces, - or _ in the name");
        done(n);
    });
}
}  // namespace

int buildMenu() {
    const int id = ui::create("Profiles", "menu_settings");
    g_profileMenu = ui::create("Profile", "menu_settings");
    ui::get(id).rebuild = [](ui::Menu& m) {
        if (!g_loaded) loadList();
        m.action("Save Current as Profile...", "Keep your menu settings (theme, position, hotkeys), your favorites and, "
                 "with Remember Toggles on, your remembered options under a name, to switch back to any time.", [] {
             askName("", [](const std::string& n) {
                 if (find(n) >= 0) return util::notify("There's already a profile called \"%s\": open it and Overwrite", n.c_str());
                 if (store(n)) util::notify("Saved profile \"%s\"", n.c_str());
                 else util::notify("Couldn't write profile \"%s\"", n.c_str());
                 ui::refresh();
             });
         }).nofav();
        if (g_names.empty()) {
            m.info("No profiles yet", "Set the menu up the way you like and press Save Current as Profile.").nofav();
            return;
        }
        for (size_t i = 0; i < g_names.size(); ++i) {
            const int idx = int(i);
            m.link(g_names[i], g_profileMenu, g_names[i] == kLastUsed ? "What you had before you first loaded a profile this session." : "",
                   [idx] { g_sel = idx; })
                .val([] { return std::string(">"); })
                .nofav();
        }
    };
    ui::get(g_profileMenu).noIndex = true;
    ui::get(g_profileMenu).rebuild = [](ui::Menu& m) {
        if (g_sel < 0 || g_sel >= int(g_names.size())) return;
        m.title = g_names[size_t(g_sel)];
        m.action("Load", "Switch to this profile: its theme, menu position, hotkeys, favorites and remembered options. The "
                 "first time you load one in a session, what you had is kept as \"Last Used\".", [] {
             load(g_names[size_t(g_sel)]);
         }).nofav()
            .action("Overwrite With Current", "Press twice to replace this profile with your settings as they are now.", [] {
                const double t = util::now();
                if (t > g_overwriteArmed) { g_overwriteArmed = t + 3.0; return util::notify("Press Overwrite again to confirm"); }
                g_overwriteArmed = 0;
                if (store(g_names[size_t(g_sel)])) util::notify("Updated profile \"%s\"", g_names[size_t(g_sel)].c_str());
            }).nofav()
            .action("Rename...", "Give it a new name.", [] {
                askName(g_names[size_t(g_sel)], [](const std::string& n) {
                    const std::string old = g_names[size_t(g_sel)];
                    if (n == old) return;
                    const int other = find(n);
                    if (other >= 0 && other != g_sel) return util::notify("There's already a profile called \"%s\"", n.c_str());
                    // A rename that only changes capitals is a move onto the same folder on Windows: go through a temporary name.
                    const std::wstring tmp = root() + L"~rename";
                    const std::wstring from = folder(old), to = folder(n);
                    if (!MoveFileW(from.substr(0, from.size() - 1).c_str(), tmp.c_str()) ||
                        !MoveFileW(tmp.c_str(), to.substr(0, to.size() - 1).c_str()))
                        return util::notify("Couldn't rename the profile folder");
                    g_names[size_t(g_sel)] = n;
                    saveList();
                    ui::refresh();
                });
            }).nofav()
            .action("Delete", "Press twice to delete this profile (your current settings stay as they are).", [] {
                const double t = util::now();
                if (t > g_deleteArmed) { g_deleteArmed = t + 3.0; return util::notify("Press Delete again to confirm"); }
                g_deleteArmed = 0;
                const std::string n = g_names[size_t(g_sel)];
                for (const char* f : kFiles) DeleteFileW((folder(n) + util::toWide(f)).c_str());
                RemoveDirectoryW(folder(n).substr(0, folder(n).size() - 1).c_str());
                g_names.erase(g_names.begin() + g_sel);
                g_sel = -1;
                saveList();
                util::notify("Deleted profile \"%s\"", n.c_str());
                ui::pop();
            }).nofav();
    };
    return id;
}
}  // namespace profiles
