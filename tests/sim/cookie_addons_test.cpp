// Cookie Trainer - simulator test for Cookie Addons (addons/cookie-addons), loaded the way an .asi addon is: through
// addons::load with its three exports. Built with sim.cpp by run_sim.sh.
#include "cookietrainer.h"

extern "C" {
int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out);
int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api);
void KEROSENE_CALL kerosene_addon_shutdown(void);
}
namespace cookie_addons {
bool fovOn();
int shopCount();
size_t garageSize();
const char* specialistKind(uint64_t key);
uint64_t keyOf(const char* name);
}

void simTap(int vk);
void simType(const char* s);

void cookieAddonsTest(int& pass, int& fail, void (*frames)(int), const std::vector<std::string>& notes, int (*calls)(const char*)) {
#define CHECK(cond, ...) do { if (cond) { ++pass; printf("  PASS  "); } else { ++fail; printf("  FAIL  "); } printf(__VA_ARGS__); printf("\n"); } while (0)
    auto rowOf = [](int menu, const char* label) -> int {
        auto& it = ui::get(menu).items;
        for (size_t i = 0; i < it.size(); ++i) if (it[i].label == label) return int(i);
        return -1;
    };
    auto noted = [&](const char* text, size_t since) {
        for (size_t i = since; i < notes.size(); ++i) if (notes[i].find(text) != std::string::npos) return true;
        return false;
    };
    auto waitJobs = [&](int maxFrames) { frames(2); for (int i = 0; i < maxFrames && jobs::busy(); ++i) frames(1); frames(2); };

    addons::Module mod{kerosene_addon_info, kerosene_addon_init, kerosene_addon_shutdown, 0x7800, "CookieAddons.asi"};
    CHECK(addons::load(mod), "Cookie Addons loads as an addon");
    frames(3);
    const int addonsPage = ui::get(0).items[rowOf(0, "Addons")].target;
    int depth = 0;
    auto enter = [&](int id) { ui::push(id); ++depth; frames(2); };  // a page is (re)built when it's shown
    enter(addonsPage);
    const int row = rowOf(addonsPage, "Cookie Addons");
    CHECK(row >= 0, "it's listed on the Addons page");
    if (row < 0) return;
    const int root = ui::get(addonsPage).items[row].target;
    enter(root);
    const char* links[] = {"Garage", "Vehicle Extras", "Auto-Drive", "Shops", "Field of View", "About Cookie Addons"};
    int found = 0;
    for (const char* l : links) found += rowOf(root, l) >= 0;
    CHECK(found == 6, "its page links to Garage, Vehicle Extras, Auto-Drive, Shops, Field of View and About (%d of 6)", found);
    // Opens the page a link leads to (one level down from the last one opened).
    auto page = [&](int parent, const char* label) {
        const int r = rowOf(parent, label);
        const int id = r < 0 ? -1 : ui::get(parent).items[size_t(r)].target;
        if (id >= 0) enter(id);
        return id;
    };

    // Which shop suits which vehicle: from the model's category, as in Cookie Trainer.
    using cookie_addons::keyOf;
    using cookie_addons::specialistKind;
    CHECK(std::string(specialistKind(keyOf("akane"))) == "shop-car" && std::string(specialistKind(keyOf("alvinov1"))) == "shop-bike" &&
          std::string(specialistKind(keyOf("airgator"))) == "shop-boat" && std::string(specialistKind(keyOf("dodo"))) == "shop-air" &&
          std::string(specialistKind(keyOf("airmule"))) == "none",
          "a car, a motorbike, a boat, a plane and a trailer get a customs shop, a bike shop, a marina, a hangar and no shop");
    CHECK(keyOf("emerus") == util::modelKey("emerus"), "its model keys are the same as Cookie Trainer's");

    // Shops: two selectors with every shop, split into repair and specialist.
    const int shops = page(root, "Shops");
    {
        auto& it = ui::get(shops).items;
        const int r = rowOf(shops, "Repair Shop"), s = rowOf(shops, "Specialist Shop");
        CHECK(r >= 0 && s >= 0 && int(it[size_t(r)].opts.size() + it[size_t(s)].opts.size()) == cookie_addons::shopCount(),
              "Shops has a repair and a specialist selector, %d shops between them", cookie_addons::shopCount());
        CHECK(r >= 0 && it[size_t(r)].opts[0].find(" - ") != std::string::npos, "each reads \"Name - Town\" (%s)", r >= 0 ? it[size_t(r)].opts[0].c_str() : "");
    }
    {
        const size_t n0 = notes.size();
        ui::get(shops).items[rowOf(shops, "Nearest Repair Shop")].fn();
        waitJobs(1200);
        CHECK(noted("Teleported to", n0), "Nearest Repair Shop teleports you there and lands you");
    }

    // A vehicle to work on.
    const auto& veh = models::list(models::VEHICLES);
    Vehicle car;
    jobs::post("cookie addons test", [&] {
        const Vector3 p = game::coords(game::me());
        if (game::createVehicle(veh[0].key, Vector3{p.x + 3.f, p.y, p.z, 0.f}, 0.f, &car)) PED::SET_PED_INTO_VEHICLE(game::me(), car, -1);
    });
    waitJobs(200);
    CHECK(game::vehicle().valid(), "(in a vehicle for the next checks)");

    // Vehicle Extras > Appearance and Damage.
    const int look = page(page(root, "Vehicle Extras"), "Appearance");
    const int damage = page(page(root, "Vehicle Extras"), "Damage");
    auto flip = [&](int menu, const char* label, bool v) { auto& it = ui::get(menu).items[rowOf(menu, label)]; *it.b = v; it.fn(); frames(2); };
    {
        const int w0 = calls("SET_WHEELIE_ENABLED"), d0 = calls("SET_VEHICLE_DIRT_LEVEL");
        flip(look, "Wheelies", true);
        CHECK(calls("SET_WHEELIE_ENABLED") > w0, "Wheelies is put on the car you're in");
        flip(look, "Keep Clean", true);
        frames(70);
        CHECK(calls("SET_VEHICLE_DIRT_LEVEL") >= d0 + 2, "Keep Clean washes it again and again (%d)", calls("SET_VEHICLE_DIRT_LEVEL") - d0);
        flip(damage, "Wheels Stay On", true);
        CHECK(calls("SET_VEHICLE_WHEELS_CAN_BREAK") > 0, "Wheels Stay On is put on it");
        ui::get(damage).items[rowOf(damage, "Smash Windows")].fn();
        CHECK(calls("REMOVE_VEHICLE_WINDOW") >= 8, "Smash Windows knocks out every window");
        CHECK(ui::get(damage).items[rowOf(damage, "Engine Health")].value().find('%') != std::string::npos, "Engine Health reads a percentage (%s)",
              ui::get(damage).items[rowOf(damage, "Engine Health")].value().c_str());
    }

    // Garage: save the car you're in, then spawn it.
    const int garage = page(root, "Garage");
    {
        const size_t before = cookie_addons::garageSize();
        ui::get(garage).items[rowOf(garage, "Save Current Vehicle")].fn();
        simType("test car"); simTap(VK_RETURN); frames(3);
        CHECK(cookie_addons::garageSize() == before + 1, "Save Current Vehicle adds it to the garage");
        const int sel = rowOf(garage, "Saved Car");
        CHECK(sel >= 0 && ui::get(garage).items[size_t(sel)].opts.back() == "test car", "the garage page lists it by the name you typed");
        frames(30);  // an addon's notifications are at least 0.4 s apart
        const int spawns = calls("<spawnVehicle>");
        const size_t n0 = notes.size();
        ui::get(garage).items[rowOf(garage, "Spawn")].fn();
        waitJobs(300);
        CHECK(calls("<spawnVehicle>") == spawns + 1 && noted("Spawned test car", n0), "Spawn makes it and puts you in it");
        frames(30);
        const size_t n1 = notes.size();
        ui::get(garage).items[rowOf(garage, "Delete")].fn();
        CHECK(cookie_addons::garageSize() == before + 1 && noted("Press Delete again", n1), "Delete asks for a second press");
        ui::get(garage).items[rowOf(garage, "Delete")].fn();
        frames(3);
        CHECK(cookie_addons::garageSize() == before, "a second press deletes it");
    }

    // Auto-Drive: to the waypoint, then stopped by hand.
    const int drive = page(root, "Auto-Drive");
    {
        const int t0 = calls("TASK_VEHICLE_DRIVE_TO_COORD");
        ui::get(drive).items[rowOf(drive, "Drive to Waypoint")].fn();
        frames(2);
        CHECK(calls("TASK_VEHICLE_DRIVE_TO_COORD") == t0 + 1 && ui::get(drive).items[rowOf(drive, "Auto-Drive")].value() == "To waypoint",
              "Drive to Waypoint hands the car to the driving AI");
        ui::get(drive).items[rowOf(drive, "Stop Auto-Drive")].fn();
        frames(2);
        CHECK(ui::get(drive).items[rowOf(drive, "Auto-Drive")].value() == "Off", "Stop Auto-Drive gives the wheel back");
    }

    // Field of View: not in the simulator (no game image to hook), so switching it on says why and stays off.
    const int fov = page(root, "Field of View");
    {
        frames(30);
        const size_t n0 = notes.size();
        flip(fov, "Custom Field of View", true);
        CHECK(!cookie_addons::fovOn() && noted("Field of View:", n0), "Custom Field of View says why it can't run here and stays off");
    }

    // Turn Everything Off reaches the addon.
    {
        addons::event(KEROSENE_EVENT_EFFECTS_OFF);
        frames(2);
        CHECK(!*ui::get(look).items[rowOf(look, "Wheelies")].b && !*ui::get(look).items[rowOf(look, "Keep Clean")].b,
              "Turn Everything Off switches its toggles off");
    }
    // About.
    {
        const int about = page(root, "About Cookie Addons");
        CHECK(ui::get(about).items[rowOf(about, "Version")].value() == COOKIETRAINER_VERSION_STRING, "About shows its version (%s)",
              ui::get(about).items[rowOf(about, "Version")].value().c_str());
    }
    while (depth-- > 0) ui::pop();
    frames(2);
#undef CHECK
}
