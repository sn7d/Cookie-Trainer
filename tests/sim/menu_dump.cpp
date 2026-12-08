// Prints the whole menu tree (COOKIETRAINER_SIM_DUMP=1): every page reachable from the main menu through links, with
// each row's type, label, badge and description. Dynamic pages are rebuilt the way opening them would.
#include "core.h"
#include <set>

namespace {
const char* typeName(ui::Type t) {
    switch (t) {
    case ui::Type::Action: return "action";
    case ui::Type::Toggle: return "toggle";
    case ui::Type::Int: return "int";
    case ui::Type::Float: return "float";
    case ui::Type::List: return "list";
    case ui::Type::Link: return "link";
    case ui::Type::Info: return "info";
    }
    return "?";
}
void walk(int id, int depth, std::set<int>& seen, FILE* out) {
    ui::Menu& m = ui::get(id);
    if (m.rebuild) { m.items.clear(); m.rebuild(m); }
    std::vector<ui::Item> items = m.items;  // a rebuild below may change them
    for (const ui::Item& it : items) {
        fprintf(out, "%*s- [%s%s] %s :: %s\n", depth * 2, "", typeName(it.type),
                it.badge == ui::Badge::Exp ? " EXP" : it.badge == ui::Badge::NA ? " N/A" : "", it.label.c_str(), it.desc.c_str());
        if (it.type == ui::Type::Link && it.target >= 0 && !seen.count(it.target) && depth < 4 && items.size() < 120) {
            seen.insert(it.target);
            fprintf(out, "%*s  >> page \"%s\" (id %d)\n", depth * 2, "", ui::get(it.target).title.c_str(), it.target);
            walk(it.target, depth + 1, seen, out);
        }
    }
}
}  // namespace

void dumpMenus(const char* path) {
    FILE* out = fopen(path, "w");
    std::set<int> seen{0};
    walk(0, 0, seen, out);
    fclose(out);
}
