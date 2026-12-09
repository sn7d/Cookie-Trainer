// Cookie Addons: Cookie Trainer's own features as an addon, for anyone who plays with Kerosene (or another menu that
// loads Kerosene addons). Inside Cookie Trainer you don't need it: everything here is built in.
//
// What it adds, on its page under Addons:
//   Garage           your saved cars (garage.txt in this addon's folder): save the one you're in, spawn it, rename it
//   Vehicle Extras   Appearance (dirt, keep clean, headlights, indicators, interior light, neons, siren, doors, windows,
//                    wheelies) and Damage (health readouts, no dents, wheels / lights / parts stay on, fuel tank
//                    protected, and the Break It rows)
//   Auto-Drive       your character drives you to the waypoint, or wanders, with the game's own driving AI (EXP)
//   Shops            repair and specialist shops (customs, motorcycles, marinas, hangars), nearest first or by town;
//                    Shop for This Vehicle picks the right kind for the vehicle you're in
//   Field of View    a wider (or narrower) camera, done inside the game's own camera so it never lags (build 1.0.2.1)
//   About            version, an opt-in update check, and where to report a problem
//
// Everything runs on the menu's UI fiber except the teleports and spawns, which are jobs (post_job) because they wait.
// Uses ViceHook's natives (and spawnVehicle for the Garage). Build with build.bat; see README.md.
//
// By Cookiecodes (github.com/sn7d), from Cookie Trainer. Custom Field of View: the spot in the game's camera code was
// found by ChuangHoward902 (github.com/ChuangHoward902/first-person-native, MIT). The teleport landing follows
// Kerosene's (ACDevkit and the Kerosene contributors, MIT). MIT License, like Cookie Trainer.
#define NOMINMAX
#include "kerosene_addon.h"

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "natives.h"  // ViceHook SDK (and main.h: spawnVehicle, getGameBase, WAIT, showNotification)
#include "version.h"  // Cookie Trainer's: Cookie Addons carries the same version

#if defined(_WIN32) && defined(_MSC_VER)
#define COOKIE_ADDONS_WINDOWS 1
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif

#define COOKIE_ADDONS_VERSION COOKIETRAINER_VERSION_STRING

namespace cookie_addons {
namespace {

struct VehicleRow { const char* category; const char* name; uint64_t key; };
struct ShopRow { const char* id; float x, y, z; const char* town; const char* kinds; const char* name; };
#include "cookie_addons_data.inc"
constexpr int kShopCount = int(sizeof(kShops) / sizeof(kShops[0]));

const KeroseneApiV1* g_api = nullptr;
void* g_ctx = nullptr;
double g_now = 0;  // seconds, from the tick's dt
bool g_inCookieTrainer = false;
std::string g_dataDir;

// ---- small helpers ------------------------------------------------------------------------------------
std::string fmt(const char* f, ...) {
    char buf[512];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return buf;
}
void notify(const std::string& s) { if (g_api) g_api->notify(g_ctx, s.c_str()); }
void logInfo(const std::string& s) { if (g_api) g_api->log(g_ctx, KEROSENE_LOG_INFO, s.c_str()); }
void putText(char* out, uint32_t cap, const std::string& s) { if (cap) snprintf(out, cap, "%s", s.c_str()); }

Ped me() { return PLAYER::PLAYER_PED_ID(); }
Vehicle myVehicle() { return PED::GET_VEHICLE_PED_IS_USING(me(), FALSE); }
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0.f}; }
Vector3 coords(const Entity& e) { return ENTITY::GET_ENTITY_COORDS(e, FALSE); }
void place(const Entity& e, Vector3 p) { ENTITY::SET_ENTITY_COORDS(e, p, FALSE, FALSE, FALSE, FALSE, -1.0f); }
// GET_ENTITY_MODEL gives the game's 64-bit model key (the SDK declares it with a 32-bit Hash).
uint64_t modelOf(const Entity& e) { return e.valid() ? vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e) : 0; }
Vehicle needVehicle() {
    const Vehicle v = myVehicle();
    if (!v.valid()) notify("Get in a vehicle first");
    return v;
}
bool driverOf(const Vehicle& v) { return v.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me(); }

// The game's model key: the low 64 bits of MurmurHash3 x64 128 (seed 0) of the lower-case name, as Cookie Trainer.
uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t fmix64(uint64_t k) {
    k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ULL; k ^= k >> 33;
    return k;
}
uint64_t modelKey(const char* name) {
    std::string s(name);
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    const uint8_t* data = reinterpret_cast<const uint8_t*>(s.data());
    const size_t len = s.size(), nblocks = len / 16;
    uint64_t h1 = 0, h2 = 0;
    const uint64_t c1 = 0x87c37b91114253d5ULL, c2 = 0x4cf5ad432745937fULL;
    for (size_t i = 0; i < nblocks; ++i) {
        uint64_t k1, k2;
        memcpy(&k1, data + i * 16, 8);
        memcpy(&k2, data + i * 16 + 8, 8);
        k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729;
        k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5;
    }
    const uint8_t* tail = data + nblocks * 16;
    uint64_t k1 = 0, k2 = 0;
    const size_t rest = len & 15;
    for (size_t i = rest; i > 8; --i) k2 ^= uint64_t(tail[i - 1]) << ((i - 9) * 8);
    if (rest > 8) { k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; }
    for (size_t i = std::min<size_t>(rest, 8); i > 0; --i) k1 ^= uint64_t(tail[i - 1]) << ((i - 1) * 8);
    if (rest) { k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1; }
    h1 ^= len; h2 ^= len;
    h1 += h2; h2 += h1;
    h1 = fmix64(h1); h2 = fmix64(h2);
    h1 += h2;
    return h1;
}
std::string prettyName(const std::string& name) {
    std::string out;
    bool cap = true;
    for (char c : name) {
        if (c == '_') { out += ' '; cap = true; continue; }
        out += cap && c >= 'a' && c <= 'z' ? char(c - 32) : c;
        cap = false;
    }
    return out;
}

// key -> row of kVehicles
std::unordered_map<uint64_t, int> g_vehicleByKey;
void indexVehicles() {
    if (!g_vehicleByKey.empty()) return;
    const int n = int(sizeof(kVehicles) / sizeof(kVehicles[0]));
    for (int i = 0; i < n; ++i) {
        const uint64_t k = kVehicles[i].key ? kVehicles[i].key : modelKey(kVehicles[i].name);
        g_vehicleByKey.emplace(k, i);
        g_vehicleByKey.emplace(modelKey(kVehicles[i].name), i);
    }
}
const VehicleRow* vehicleRow(uint64_t key) {
    indexVehicles();
    const auto it = g_vehicleByKey.find(key);
    return it == g_vehicleByKey.end() ? nullptr : &kVehicles[it->second];
}
std::string modelName(uint64_t key) {
    const VehicleRow* r = vehicleRow(key);
    return r ? prettyName(r->name) : fmt("0x%016llX", (unsigned long long)key);
}

// Files in this addon's folder (UTF-8 path from get_data_dir).
FILE* openData(const char* file, const char* mode) {
    const std::string path = g_dataDir + file;
#ifdef COOKIE_ADDONS_WINDOWS
    wchar_t wpath[1024], wmode[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 1024)) return nullptr;
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8);
    return _wfopen(wpath, wmode);
#else
    return fopen(path.c_str(), mode);
#endif
}

// ---- Teleport landing (a job: it waits) -----------------------------------------------------------------
// As Kerosene's: held low over the spot while the ground's collision streams in (40 m, then higher and lower), probed
// from 1,000 m down, put on the water where the game reports water above the ground, and taken back to where you
// started if the ground never comes.
bool groundZ(float x, float y, float* z) {
    alignas(16) float found[4] = {};
    alignas(16) float normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(vec(x, y, 1000.f), reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)))
        return false;
    *z = found[0];
    return std::isfinite(*z);
}
bool waterAt(float x, float y, float ground, float* out) {
    const float refs[] = {ground + 3.f, std::max(ground, 0.f) + 40.f};
    for (float ref : refs) {
        alignas(16) float h[4] = {};
        if (!WATER::GET_WATER_HEIGHT_NO_WAVES(vec(x, y, ref), reinterpret_cast<Any>(h))) continue;
        const float w = h[0];
        if (std::isfinite(w) && w > ground + 0.3f && w < ground + 80.f && w > -20.f && w < 300.f) { *out = w; return true; }
    }
    return false;
}

struct Landing { bool ok = false, water = false; float z = 0.f; };
Landing findGround(const Entity& e, float x, float y, float lift) {
    struct Step { float h; double secs; };
    static const Step kSteps[] = {{40.f, 1.4}, {140.f, 0.7}, {8.f, 0.7}, {280.f, 0.6}, {450.f, 0.6}, {650.f, 0.6}, {850.f, 0.6}};
    Landing L;
    const double start = g_now;
    float cand = 0.f;
    bool have = false;
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    while (!have && g_now - start < 10.0) {
        for (const Step& s : kSteps) {
            const double stepStart = g_now;
            for (;;) {
                if (!exists(e)) return L;
                STREAMING::REQUEST_COLLISION_AT_COORD(vec(x, y, s.h));
                place(e, vec(x, y, s.h));
                if (groundZ(x, y, &cand)) { have = true; break; }
                if (g_now - stepStart >= s.secs || g_now - start >= 10.0) break;
                WAIT(0);
            }
            if (have || g_now - start >= 10.0) break;
        }
    }
    if (!have) {
        float w;
        if (waterAt(x, y, -30.f, &w)) { L.ok = L.water = true; L.z = w; }
        return L;
    }
    // Held just above it until the answer stays the same and the game says the collision around it has loaded.
    double same = g_now;
    const double settle = g_now;
    for (;;) {
        if (!exists(e)) return L;
        place(e, vec(x, y, cand + lift));
        STREAMING::REQUEST_COLLISION_AT_COORD(vec(x, y, cand));
        float again;
        if (groundZ(x, y, &again) && std::fabs(again - cand) > 0.3f) { cand = again; same = g_now; }
        const bool loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
        if (g_now - same >= 0.2 && (loaded || g_now - settle >= 0.6)) break;
        if (g_now - settle >= 1.5) break;
        WAIT(0);
    }
    L.ok = true;
    L.z = cand;
    float w;
    if (waterAt(x, y, cand, &w)) { L.water = true; L.z = w; }
    else if (cand < -0.5f) { L.water = true; L.z = 0.f; }  // the sea bed: the surface is sea level
    return L;
}

struct TeleportJob { float x, y; std::string label; };
bool g_teleporting = false;
void KEROSENE_CALL teleportJob(void* user) {
    TeleportJob* t = static_cast<TeleportJob*>(user);
    const Vehicle v = myVehicle();
    const Entity e = driverOf(v) ? Entity(v) : Entity(me());
    const bool inCar = e == Entity(v);
    const Vector3 home = coords(e);
    const float homeHeading = ENTITY::GET_ENTITY_HEADING(e);
    const float lift = inCar ? 1.5f : 1.0f;
    const Landing L = findGround(e, t->x, t->y, lift);
    if (exists(e)) {
        if (L.ok) {
            place(e, vec(t->x, t->y, L.z + lift));
            if (inCar && !L.water) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
            notify(fmt("Teleported to %s", t->label.c_str()));
        } else {
            place(e, home);
            ENTITY::SET_ENTITY_HEADING(e, homeHeading);
            notify(fmt("%s: the ground there didn't load, so you're back where you were", t->label.c_str()));
        }
        ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(e, vec(0.f, 0.f, 0.f));
    }
    logInfo(fmt("teleport to %s (%.0f, %.0f): %s", t->label.c_str(), t->x, t->y, L.ok ? (L.water ? "water" : "ground") : "back home"));
    delete t;
    g_teleporting = false;
}
void teleportTo(float x, float y, const std::string& label) {
    if (g_teleporting) return notify("Already on the way");
    TeleportJob* t = new TeleportJob{x, y, label};
    g_teleporting = true;
    if (g_api->post_job(g_ctx, "teleport", teleportJob, t) != KEROSENE_OK) {
        delete t;
        g_teleporting = false;
        notify("Busy: try again in a moment");
    }
}

// ---- Vehicle Extras: Appearance and Damage --------------------------------------------------------------
int g_dirt = 0, g_lights = 0, g_indicators = 0;
bool g_keepClean = false, g_interiorLight = false, g_hideNeons = false, g_mutedSiren = false, g_wheelie = false;
bool g_noDents = false, g_wheelsStay = false, g_lightsStay = false, g_partsStay = false, g_tankSafe = false;
bool g_dirtTouched = false;  // Dirt was changed here: put it on every car you get into
Vehicle g_lastVehicle;
double g_nextClean = 0;

// `all` (you changed a setting): every setting, so one turned back off gives the game its own behaviour back.
// Otherwise (you got into another vehicle): only the ones you changed, so a car you take keeps its own dirt and lights.
void applyLook(Vehicle v, bool all) {
    if (!v.valid()) return;
    if (all || g_lights) VEHICLE::SET_VEHICLE_LIGHTS(v, g_lights);
    if (g_keepClean) VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
    else if (all || g_dirtTouched) VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, float(g_dirt));
    if (all || g_indicators) {
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, TRUE, g_indicators == 1 || g_indicators == 3);   // left
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, g_indicators == 2 || g_indicators == 3);  // right
    }
    if (all || g_interiorLight) VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, g_interiorLight);
    if (all || g_hideNeons) VEHICLE::SUPPRESS_NEONS_ON_VEHICLE(v, g_hideNeons);
    if (all || g_mutedSiren) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, g_mutedSiren);
    if (all || g_wheelie) VEHICLE::SET_WHEELIE_ENABLED(v, g_wheelie);
    if (all || g_wheelsStay) VEHICLE::SET_VEHICLE_WHEELS_CAN_BREAK(v, !g_wheelsStay);
    if (all || g_lightsStay) VEHICLE::SET_VEHICLE_HAS_UNBREAKABLE_LIGHTS(v, g_lightsStay);
    if (all || g_partsStay) VEHICLE::SET_VEHICLE_CAN_BREAK(v, !g_partsStay);
    if (all || g_tankSafe) VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(v, g_tankSafe);
    if (all || g_noDents) VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, !g_noDents);
}
void lookChanged() { applyLook(myVehicle(), true); }

void KEROSENE_CALL setBool(void* user, int32_t v) { *static_cast<bool*>(user) = v != 0; lookChanged(); }
void KEROSENE_CALL setLights(void*, int32_t v) { g_lights = std::max(0, std::min(2, v)); lookChanged(); }
void KEROSENE_CALL setIndicators(void*, int32_t v) { g_indicators = std::max(0, std::min(3, v)); lookChanged(); }
void KEROSENE_CALL setDirt(void*, int32_t v) { g_dirt = std::max(0, std::min(15, v)); g_dirtTouched = true; lookChanged(); }

std::string healthText(float h) {  // 1000 is new; the engine goes below 0 when it's on fire
    const int pct = int(h / 10.f + 0.5f);
    return fmt("%d%%", pct < 0 ? 0 : pct > 100 ? 100 : pct);
}
void KEROSENE_CALL engineHealth(void*, char* out, uint32_t cap) {
    const Vehicle v = myVehicle();
    putText(out, cap, v.valid() ? healthText(VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v)) : "-");
}
void KEROSENE_CALL bodyHealth(void*, char* out, uint32_t cap) {
    const Vehicle v = myVehicle();
    putText(out, cap, v.valid() ? healthText(VEHICLE::GET_VEHICLE_BODY_HEALTH(v)) : "-");
}
void KEROSENE_CALL tankHealth(void*, char* out, uint32_t cap) {
    const Vehicle v = myVehicle();
    putText(out, cap, v.valid() ? healthText(VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(v)) : "-");
}

// ---- Auto-Drive (EXP) -------------------------------------------------------------------------------------
// TASK_VEHICLE_DRIVE_TO_COORD / TASK_VEHICLE_DRIVE_WANDER, with GTA V's driving-style flags.
enum DriveMode { DRIVE_OFF, DRIVE_WAYPOINT, DRIVE_WANDER };
DriveMode g_drive = DRIVE_OFF;
int g_driveKmh = 80;
int g_driveStyle = 1;
const char* const kDriveStyleNames[] = {"Careful", "Normal", "Rushed", "Ignore Lights"};
const int kDriveStyles[] = {786468, 786603, 1074528293, 2883621};
Vector3 g_driveTo{};
double g_driveSince = 0, g_driveNext = 0;
Vehicle g_driveCar;

bool pedalsTouched() {
#ifdef COOKIE_ADDONS_WINDOWS
    if ((GetAsyncKeyState('W') & 0x8000) || (GetAsyncKeyState('S') & 0x8000)) return true;
    typedef BOOL (*PadFn)(VhPad*);
    static PadFn pad = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) pad = reinterpret_cast<PadFn>(GetProcAddress(vh, "getPadState"));
    }
    VhPad p{};
    if (pad && pad(&p) && (p.leftTrigger > 60 || p.rightTrigger > 60)) return true;
#endif
    return false;
}
void driveIssue(Vehicle v) {
    const float mps = g_driveKmh / 3.6f;
    const int style = kDriveStyles[std::max(0, std::min(3, g_driveStyle))];
    if (g_drive == DRIVE_WAYPOINT) TASK::TASK_VEHICLE_DRIVE_TO_COORD(me(), v, g_driveTo, mps, style, 0, 0, 15.f, 0.f);
    else TASK::TASK_VEHICLE_DRIVE_WANDER(me(), v, mps, Hash(uint32_t(style)), FALSE);
}
void driveStop(const char* why) {
    if (g_drive == DRIVE_OFF) return;
    g_drive = DRIVE_OFF;
    TASK::CLEAR_PED_TASKS(me(), FALSE, FALSE);
    if (why) notify(fmt("Auto-Drive: %s", why));
}
void driveStart(DriveMode mode) {
    const Vehicle v = needVehicle();
    if (!v.valid()) return;
    if (!driverOf(v)) return notify("Auto-Drive: sit in the driver's seat");
    if (mode == DRIVE_WAYPOINT) {
        if (!HUD::IS_WAYPOINT_ACTIVE()) return notify("Set a waypoint on the map first");
        g_driveTo = MAP::_GET_WAYPOINT_COORDS();
    }
    g_drive = mode;
    g_driveCar = v;
    g_driveSince = g_now;
    driveIssue(v);
    logInfo(fmt("autodrive: %s at %d km/h, %s", mode == DRIVE_WAYPOINT ? "to the waypoint" : "wander", g_driveKmh, kDriveStyleNames[g_driveStyle]));
    notify(mode == DRIVE_WAYPOINT ? "Auto-Drive: on the way to your waypoint" : "Auto-Drive: cruising around");
}
void driveTick() {
    if (g_drive == DRIVE_OFF || g_now < g_driveNext) return;
    g_driveNext = g_now + 0.25;
    const Vehicle v = myVehicle();
    if (!v.valid() || v != g_driveCar) return driveStop("stopped, you left the car");
    if (g_now - g_driveSince > 1.0 && pedalsTouched()) return driveStop("you took the wheel");
    if (g_drive != DRIVE_WAYPOINT) return;
    if (!HUD::IS_WAYPOINT_ACTIVE()) return driveStop("stopped, the waypoint is gone");
    const Vector3 w = MAP::_GET_WAYPOINT_COORDS();
    const Vector3 at = coords(v);
    if (std::hypot(at.x - g_driveTo.x, at.y - g_driveTo.y) < 15.f) return driveStop("you've arrived");
    if (std::hypot(w.x - g_driveTo.x, w.y - g_driveTo.y) > 30.f) {  // the waypoint moved: head for the new one
        g_driveTo = w;
        driveIssue(v);
    }
}
void KEROSENE_CALL driveStatus(void*, char* out, uint32_t cap) {
    putText(out, cap, g_drive == DRIVE_OFF ? "Off" : g_drive == DRIVE_WAYPOINT ? "To waypoint" : "Wandering");
}

// ---- Shops ------------------------------------------------------------------------------------------------
// Two selectors (Left / Right to choose) and a Go row each: repair shops (body shops, auto repair) and specialist
// shops (customs, motorcycles, marinas, hangars). Each reads "Name - Town", nearest first or by town.
KeroMenu g_shopsMenu = 0;
int g_shopSort = 0, g_repairSel = 0, g_specialSel = 0;
std::vector<int> g_repairShops, g_specialShops;
std::vector<std::string> g_repairLabels, g_specialLabels;
bool g_shopsDirty = true;

bool shopHas(int i, const char* kind) { return strstr(kShops[i].kinds, kind) != nullptr; }
float shopDistance(int i) {
    const Vector3 p = coords(me());
    return std::hypot(p.x - kShops[i].x, p.y - kShops[i].y);
}
std::string lowerStr(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
std::vector<int> sortedShops(std::vector<int> v) {
    if (g_shopSort == 0) {
        std::vector<std::pair<float, int>> d;
        for (int i : v) d.push_back({shopDistance(i), i});
        std::stable_sort(d.begin(), d.end(), [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first < b.first; });
        for (size_t k = 0; k < d.size(); ++k) v[k] = d[k].second;
    } else {
        std::stable_sort(v.begin(), v.end(), [](int a, int b) {
            const std::string da = lowerStr(kShops[a].town), db = lowerStr(kShops[b].town);
            return da != db ? da < db : lowerStr(kShops[a].name) < lowerStr(kShops[b].name);
        });
    }
    return v;
}
std::string shopLabel(int i) { return std::string(kShops[i].name) + " - " + kShops[i].town; }
void goShop(int i) { if (i >= 0 && i < kShopCount) teleportTo(kShops[i].x, kShops[i].y, shopLabel(i)); }

// Which kind of shop suits the vehicle you're in, from its model's category (as Cookie Trainer's Vehicle Options).
const char* specialistFor(const Vehicle& v, const char** what) {
    const VehicleRow* r = vehicleRow(modelOf(v));
    const std::string c = r ? r->category : "";
    if (c == "Motorcycles & Bicycles") { *what = "motorcycle shop"; return "shop-bike"; }
    if (c == "Boats") { *what = "marina"; return "shop-boat"; }
    if (c == "Planes" || c == "Helicopters") { *what = "hangar"; return "shop-air"; }
    if (c == "Trailers & Trains") { *what = "shop"; return nullptr; }
    *what = "customs shop";
    return "shop-car";
}
int nearestShop(const char* kind) {
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < kShopCount; ++i)
        if (shopHas(i, kind)) { const float d = shopDistance(i); if (d < bestD) { bestD = d; best = i; } }
    return best;
}

void KEROSENE_CALL shopSort(void*, int32_t v) { g_shopSort = v ? 1 : 0; g_shopsDirty = true; }
void KEROSENE_CALL repairPick(void*, int32_t v) { g_repairSel = v; }
void KEROSENE_CALL specialPick(void*, int32_t v) { g_specialSel = v; }
void KEROSENE_CALL goRepair(void*) {
    if (g_repairSel >= 0 && g_repairSel < int(g_repairShops.size())) goShop(g_repairShops[size_t(g_repairSel)]);
}
void KEROSENE_CALL goSpecial(void*) {
    if (g_specialSel >= 0 && g_specialSel < int(g_specialShops.size())) goShop(g_specialShops[size_t(g_specialSel)]);
}
void KEROSENE_CALL shopForVehicle(void*) {
    const Vehicle v = needVehicle();
    if (!v.valid()) return;
    const char* what = "";
    const char* kind = specialistFor(v, &what);
    if (!kind) return notify("There's no shop for this vehicle");
    const int i = nearestShop(kind);
    if (i < 0) return notify(fmt("No %s known", what));
    goShop(i);
}
void KEROSENE_CALL nearestRepair(void*) {
    const int i = nearestShop("shop-repair");
    if (i >= 0) goShop(i);
}

void buildShops() {
    g_shopsDirty = false;
    g_api->menu_clear(g_ctx, g_shopsMenu);
    std::vector<int> repair, special;
    for (int i = 0; i < kShopCount; ++i) (shopHas(i, "shop-repair") ? repair : special).push_back(i);
    g_repairShops = sortedShops(repair);
    g_specialShops = sortedShops(special);
    g_repairLabels.clear();
    g_specialLabels.clear();
    for (int i : g_repairShops) g_repairLabels.push_back(shopLabel(i));
    for (int i : g_specialShops) g_specialLabels.push_back(shopLabel(i));
    std::vector<const char*> r, s;
    for (const std::string& l : g_repairLabels) r.push_back(l.c_str());
    for (const std::string& l : g_specialLabels) s.push_back(l.c_str());
    g_repairSel = 0;
    g_specialSel = 0;

    static const char* const sorts[] = {"Nearest", "Town (A-Z)"};
    g_api->add_action(g_ctx, g_shopsMenu, "Shop for This Vehicle", "Takes you (and the vehicle you're in) to the nearest shop "
                      "for it: a customs shop for a car, a motorcycle shop for a bike, a marina for a boat, a hangar for a "
                      "plane or helicopter.", shopForVehicle, nullptr);
    g_api->add_action(g_ctx, g_shopsMenu, "Nearest Repair Shop", "Takes you to the closest body shop or auto repair, to fix "
                      "or respray your vehicle.", nearestRepair, nullptr);
    g_api->add_list(g_ctx, g_shopsMenu, "Sort Shops", "Nearest: the closest first (it updates each time you open this page). "
                    "Town (A-Z): by town, then by name.", sorts, 2, g_shopSort, shopSort, nullptr);
    g_api->add_header(g_ctx, g_shopsMenu, "Repair");
    g_api->add_list(g_ctx, g_shopsMenu, "Repair Shop", "Body shops and auto repair. Left / Right to choose, then Go.",
                    r.data(), uint32_t(r.size()), 0, repairPick, nullptr);
    g_api->add_action(g_ctx, g_shopsMenu, "Go to Repair Shop", "Teleports you (and the vehicle you're in) to the repair shop "
                      "chosen above.", goRepair, nullptr);
    g_api->add_header(g_ctx, g_shopsMenu, "Specialist");
    g_api->add_list(g_ctx, g_shopsMenu, "Specialist Shop", "Customs shops, motorcycle shops, marinas and hangars. Left / "
                    "Right to choose, then Go.", s.data(), uint32_t(s.size()), 0, specialPick, nullptr);
    g_api->add_action(g_ctx, g_shopsMenu, "Go to Specialist Shop", "Teleports you (and the vehicle you're in) to the shop "
                      "chosen above.", goSpecial, nullptr);
}

// ---- Garage -----------------------------------------------------------------------------------------------
// garage.txt in this addon's folder: name|0xKEY (Cookie Trainer's own garage.txt has more columns after these, which
// are read past, so a file copied from Cookie Trainer works here).
struct GarageCar { std::string name; uint64_t key = 0; };
std::vector<GarageCar> g_garage;
KeroMenu g_garageMenu = 0;
int g_carSel = -1;
double g_deleteArmed = 0;
bool g_garageDirty = true, g_spawning = false;

std::string cleanName(std::string n) {
    for (char& c : n) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    while (!n.empty() && n.back() == ' ') n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(0, 1);
    return n.empty() ? std::string("My Car") : n.substr(0, 48);
}
void garageLoad() {
    g_garage.clear();
    FILE* f = openData("garage.txt", "rb");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        std::string s(line);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.empty() || s[0] == '#') continue;
        const size_t bar = s.find('|');
        if (bar == std::string::npos) continue;
        std::string k = s.substr(bar + 1);
        k = k.substr(0, k.find('|'));
        GarageCar c;
        c.name = cleanName(s.substr(0, bar));
        c.key = strtoull(k.c_str() + (k.rfind("0x", 0) == 0 ? 2 : 0), nullptr, 16);
        if (c.key) g_garage.push_back(c);
    }
    fclose(f);
}
void garageSave() {
    FILE* f = openData("garage.txt", "wb");
    if (!f) return notify("Couldn't write garage.txt");
    fputs("# Cookie Addons garage: name|model key\n", f);
    for (const GarageCar& c : g_garage) fprintf(f, "%s|0x%016llX\n", c.name.c_str(), (unsigned long long)c.key);
    fclose(f);
}

struct SpawnJob { uint64_t key; std::string name; };
void KEROSENE_CALL spawnJob(void* user) {
    SpawnJob* j = static_cast<SpawnJob*>(user);
    const Ped p = me();
    const Vehicle old = myVehicle();
    // In a vehicle: beside it (a car's width and a bit). On foot: a few metres in front of you.
    const Vector3 at = old.valid() ? ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(old, vec(4.5f, 0.f, 0.5f))
                                   : ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0.f, 5.f, 0.5f));
    const float heading = ENTITY::GET_ENTITY_HEADING(old.valid() ? Entity(old) : Entity(p));
    Vehicle v;
    if (spawnVehicle(j->key, at, heading, &v) && v.valid()) {
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
        PED::SET_PED_INTO_VEHICLE(p, v, -1);
        applyLook(v, false);
        notify(fmt("Spawned %s", j->name.c_str()));
    } else {
        notify(fmt("The game wouldn't make %s (see ViceHook.log)", j->name.c_str()));
    }
    delete j;
    g_spawning = false;
}
void garageSpawn(const GarageCar& c) {
    if (g_spawning) return notify("Already spawning");
    SpawnJob* j = new SpawnJob{c.key, c.name};
    g_spawning = true;
    if (g_api->post_job(g_ctx, "garage spawn", spawnJob, j) != KEROSENE_OK) {
        delete j;
        g_spawning = false;
        notify("Busy: try again in a moment");
    }
}

void KEROSENE_CALL saveCurrent(void*, const char* typed) {
    const Vehicle v = myVehicle();
    if (!v.valid()) return notify("Get in the car you want to save first");
    GarageCar c;
    c.key = modelOf(v);
    c.name = cleanName(typed && *typed ? typed : modelName(c.key));
    g_garage.push_back(c);
    g_carSel = int(g_garage.size()) - 1;
    garageSave();
    g_garageDirty = true;
    notify(fmt("Saved \"%s\" in your garage", c.name.c_str()));
}
bool carOk() { return g_carSel >= 0 && g_carSel < int(g_garage.size()); }
void KEROSENE_CALL carPick(void*, int32_t v) { g_carSel = v; }
void KEROSENE_CALL carSpawn(void*) { if (carOk()) garageSpawn(g_garage[size_t(g_carSel)]); }
void KEROSENE_CALL carRename(void*, const char* typed) {
    if (!carOk()) return;
    g_garage[size_t(g_carSel)].name = cleanName(typed ? typed : "");
    garageSave();
    g_garageDirty = true;
}
void KEROSENE_CALL carOverwrite(void*) {
    if (!carOk()) return;
    const Vehicle v = myVehicle();
    if (!v.valid()) return notify("Get in a car first");
    g_garage[size_t(g_carSel)].key = modelOf(v);
    garageSave();
    g_garageDirty = true;
    notify(fmt("\"%s\" is now this %s", g_garage[size_t(g_carSel)].name.c_str(), modelName(modelOf(v)).c_str()));
}
void KEROSENE_CALL carDelete(void*) {
    if (!carOk()) return;
    if (g_now > g_deleteArmed) { g_deleteArmed = g_now + 3.0; return notify("Press Delete again to confirm"); }
    g_deleteArmed = 0;
    const std::string n = g_garage[size_t(g_carSel)].name;
    g_garage.erase(g_garage.begin() + g_carSel);
    garageSave();
    g_garageDirty = true;
    notify(fmt("Deleted \"%s\"", n.c_str()));
}
void KEROSENE_CALL carModel(void*, char* out, uint32_t cap) { putText(out, cap, carOk() ? modelName(g_garage[size_t(g_carSel)].key) : "-"); }

// Save Current Vehicle, then one selector of your cars (Left / Right) and what to do with the one shown. Rebuilt (on the
// next tick) whenever the list changes; the selection stays on the same row where it can.
void buildGarage() {
    g_garageDirty = false;
    g_api->menu_clear(g_ctx, g_garageMenu);
    g_api->add_text_input(g_ctx, g_garageMenu, "Save Current Vehicle", "Saves the car you're in under a name you give it, "
                          "in garage.txt in this addon's folder.", "Name it:", "", saveCurrent, nullptr);
    if (g_garage.empty()) {
        g_carSel = -1;
        g_api->add_header(g_ctx, g_garageMenu, "No saved cars yet");
        return;
    }
    const size_t n = std::min<size_t>(g_garage.size(), KEROSENE_MAX_OPTIONS);
    g_carSel = std::max(0, std::min(int(n) - 1, g_carSel));
    std::vector<const char*> names;
    for (size_t i = 0; i < n; ++i) names.push_back(g_garage[i].name.c_str());
    g_api->add_list(g_ctx, g_garageMenu, "Saved Car", "Your saved cars: Left / Right to choose one, then a row below.",
                    names.data(), uint32_t(n), g_carSel, carPick, nullptr);
    g_api->add_info(g_ctx, g_garageMenu, "Model", "The vehicle saved under this name.", carModel, nullptr);
    g_api->add_action(g_ctx, g_garageMenu, "Spawn", "Spawns it next to you and puts you in the driver's seat.", carSpawn, nullptr);
    g_api->add_text_input(g_ctx, g_garageMenu, "Rename", "A new name for the car shown above.", "New name:", "", carRename, nullptr);
    g_api->add_action(g_ctx, g_garageMenu, "Overwrite with Current Vehicle", "Replaces the car shown above with the one you're "
                      "in, under the same name.", carOverwrite, nullptr);
    g_api->add_action(g_ctx, g_garageMenu, "Delete", "Press twice to delete the car shown above from your garage.", carDelete, nullptr);
}

// ---- Field of View (game build 1.0.2.1, Windows) -------------------------------------------------------------
// Cookie Trainer's fovhook.cpp: every camera frame is copied by one function that stores the frame's FOV with
// `vmovss [rcx+0x50], xmm0` at RVA 0x53AFAC5 (found by ChuangHoward902/first-person-native, MIT). Those 5 bytes jump to
// a small body in a page near the game, which calls filter(fov) through a pointer in that page and jumps back. The
// filter widens like a lens (tan(fov/2) * scale), so the game's own zoom still works. Nothing changes until the toggle
// is first switched on; the build stamp, image size and the 5 bytes are checked first (another mod's change is left
// alone); the 5 bytes are swapped with one 16-byte compare-exchange; shutdown puts them back and clears the pointer,
// so a game thread still in the body never calls into an unloaded addon. The page is never freed.
bool g_fovOn = false;
int g_fovPct = 120;
int g_fovState = 0;  // 0 not tried, 1 installed, -1 can't
std::string g_fovWhy;
KeroItem g_fovToggle = 0;

#ifdef COOKIE_ADDONS_WINDOWS
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint64_t kStoreRva = 0x053AFAC5;
const uint8_t kStore[5] = {0xC5, 0xFA, 0x11, 0x41, 0x50};
std::atomic<float> g_scale{1.0f};
constexpr int kRecent = 32;
std::atomic<uint32_t> g_recent[kRecent];
std::atomic<uint32_t> g_recentAt{0};
uint64_t g_base = 0;
uint8_t* g_body = nullptr;
constexpr size_t kSlotOff = 0x100;
uint8_t g_orig[16] = {};

float widen(float degrees, float scale) {
    const double half = degrees * 3.14159265358979 / 360.0;
    return static_cast<float>(std::atan(std::tan(half) * scale) * 360.0 / 3.14159265358979);
}
float filter(float fov, const void*) {
    const float s = g_scale.load(std::memory_order_relaxed);
    if (s == 1.0f || !(fov > 1.0f && fov < 170.0f)) return fov;
    uint32_t bits;
    memcpy(&bits, &fov, 4);
    for (const auto& r : g_recent) if (r.load(std::memory_order_relaxed) == bits) return fov;  // already widened
    const float out = widen(fov, s);
    if (!(out > 1.0f && out < 170.0f)) return fov;
    memcpy(&bits, &out, 4);
    g_recent[g_recentAt.fetch_add(1, std::memory_order_relaxed) % kRecent].store(bits, std::memory_order_relaxed);
    return out;
}
bool peek(uint64_t p, void* out, size_t n) {
    __try { memcpy(out, reinterpret_cast<const void*>(p), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uint8_t* allocNear(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uint64_t lo = at > 0x7FF00000ull ? at - 0x7FF00000ull : gran, hi = at + 0x7FF00000ull;
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran)
        for (int sgn = 0; sgn < 2; ++sgn) {
            const uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    return nullptr;
}
bool swapBlock(uint64_t block, const uint8_t* want, const uint8_t* expect) {
    DWORD old;
    if (!VirtualProtect(reinterpret_cast<void*>(block), 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    __try {
        alignas(16) LONG64 cmp[2];
        memcpy(cmp, expect, 16);
        LONG64 lo, hi;
        memcpy(&lo, want, 8);
        memcpy(&hi, want + 8, 8);
        ok = InterlockedCompareExchange128(reinterpret_cast<LONG64*>(block), hi, lo, cmp) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    VirtualProtect(reinterpret_cast<void*>(block), 16, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(block), 16);
    return ok;
}
bool fovInstall() {
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) { g_fovWhy = "the game image can't be read"; return false; }
    if (stamp != COOKIETRAINER_GAME_BUILD || size != kImageSize) { g_fovWhy = fmt("needs game build 1.0.2.1 (this one is %08X)", stamp); return false; }
    const uint64_t site = g_base + kStoreRva, block = site & ~15ull;
    if (site + sizeof kStore > block + 16) { g_fovWhy = "the game's code isn't laid out as expected"; return false; }
    if (!peek(block, g_orig, 16) || memcmp(g_orig + (site - block), kStore, sizeof kStore) != 0) {
        g_fovWhy = "another mod already changes the game's field of view (Cookie Trainer's own, a FOV or first-person plugin?)";
        return false;
    }
    g_body = allocNear(site);
    if (!g_body) { g_fovWhy = "no memory near the game for the hook"; return false; }
    uint8_t c[0x100];
    size_t n = 0;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) c[n++] = x; };
    put({0x9C, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});
    put({0x55, 0x48, 0x89, 0xE5, 0x48, 0x83, 0xE4, 0xF0, 0x48, 0x83, 0xEC, 0x70});
    put({0xC5, 0xF8, 0x11, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x11, 0x54, 0x24, 0x30, 0xC5, 0xF8, 0x11, 0x5C, 0x24, 0x40,
         0xC5, 0xF8, 0x11, 0x64, 0x24, 0x50, 0xC5, 0xF8, 0x11, 0x6C, 0x24, 0x60});
    put({0x48, 0x89, 0xCA});
    put({0x48, 0x8B, 0x05});
    const int32_t disp = int32_t(kSlotOff - (n + 4));
    memcpy(c + n, &disp, 4);
    n += 4;
    put({0x48, 0x85, 0xC0, 0x74, 0x02, 0xFF, 0xD0});
    put({0xC5, 0xF8, 0x10, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x10, 0x54, 0x24, 0x30, 0xC5, 0xF8, 0x10, 0x5C, 0x24, 0x40,
         0xC5, 0xF8, 0x10, 0x64, 0x24, 0x50, 0xC5, 0xF8, 0x10, 0x6C, 0x24, 0x60});
    put({0x48, 0x89, 0xEC, 0x5D, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58, 0x9D});
    put({0xC5, 0xFA, 0x11, 0x41, 0x50});
    put({0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = site + sizeof kStore;
    memcpy(c + n, &back, 8);
    n += 8;
    if (n > kSlotOff) { g_fovWhy = "internal: hook body too big"; return false; }
    memcpy(g_body, c, n);
    const uint64_t fn = reinterpret_cast<uint64_t>(&filter);
    memcpy(g_body + kSlotOff, &fn, 8);
    FlushInstructionCache(GetCurrentProcess(), g_body, 0x200);
    const int64_t rel = int64_t(reinterpret_cast<uint64_t>(g_body)) - int64_t(site + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) { g_fovWhy = "the hook page is out of reach"; return false; }
    uint8_t want[16];
    memcpy(want, g_orig, 16);
    const size_t at = size_t(site - block);
    want[at] = 0xE9;
    const int32_t rel32 = int32_t(rel);
    memcpy(want + at + 1, &rel32, 4);
    if (!swapBlock(block, want, g_orig)) { g_fovWhy = "the game's code couldn't be changed"; return false; }
    logInfo(fmt("field of view: installed (body %p)", (void*)g_body));
    return true;
}
#endif

bool fovAvailable() {
    if (!g_fovState) {
#ifdef COOKIE_ADDONS_WINDOWS
        g_fovState = fovInstall() ? 1 : -1;
#else
        g_fovWhy = "only in the Windows build";
        g_fovState = -1;
#endif
        if (g_fovState < 0) logInfo("field of view: not used: " + g_fovWhy);
    }
    return g_fovState > 0;
}
void fovApply() {
#ifdef COOKIE_ADDONS_WINDOWS
    if (g_fovState > 0) g_scale.store(g_fovOn ? g_fovPct / 100.f : 1.0f, std::memory_order_relaxed);
#endif
}
void fovShutdown() {
#ifdef COOKIE_ADDONS_WINDOWS
    if (g_fovState <= 0 || !g_body) return;
    g_scale.store(1.0f);
    const uint64_t site = g_base + kStoreRva, block = site & ~15ull;
    uint8_t now[16];
    if (peek(block, now, 16) && now[site - block] == 0xE9) swapBlock(block, g_orig, now);
    *reinterpret_cast<volatile uint64_t*>(g_body + kSlotOff) = 0;  // a thread still in the body skips the call
    Sleep(20);
#endif
    g_fovState = 0;
}
void KEROSENE_CALL fovToggle(void*, int32_t v) {
    g_fovOn = v != 0;
    if (g_fovOn && !fovAvailable()) {
        g_fovOn = false;
        if (g_fovToggle) g_api->item_set_toggle(g_ctx, g_fovToggle, 0);
        return notify("Field of View: " + g_fovWhy);
    }
    fovApply();
}
void KEROSENE_CALL fovPct(void*, int32_t v) { g_fovPct = std::max(50, std::min(200, v)); fovApply(); }
void KEROSENE_CALL fovGame(void*, char* out, uint32_t cap) { putText(out, cap, fmt("%.0f\xC2\xB0", CAM::GET_GAMEPLAY_CAM_FOV())); }

// ---- About & Updates ----------------------------------------------------------------------------------------
// Check for Updates: one HTTPS GET to api.github.com for the latest Cookie Trainer release (Cookie Addons ships with it),
// on its own thread, 5 s timeouts, nothing about you or your game sent. The notice is shown from the tick.
std::atomic<bool> g_checkStarted{false}, g_checkDone{false};
std::mutex g_checkLock;
std::string g_latest;
bool g_checkTold = true, g_checkAtStart = false, g_checkedAtStart = false;

struct Ver { int n[3] = {0, 0, 0}; int rank = 3; int rc = 0; };
Ver parseVer(std::string s) {
    Ver v;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(0, 1);
    const size_t dash = s.find('-');
    const std::string tag = dash == std::string::npos ? std::string() : lowerStr(s.substr(dash + 1));
    sscanf(s.substr(0, dash).c_str(), "%d.%d.%d", &v.n[0], &v.n[1], &v.n[2]);
    if (tag.rfind("alpha", 0) == 0) v.rank = 0;
    else if (tag.rfind("beta", 0) == 0) v.rank = 1;
    else if (tag.rfind("rc", 0) == 0) { v.rank = 2; v.rc = atoi(tag.c_str() + 2); }
    return v;
}
bool newer(const std::string& latest, const std::string& current) {
    const Ver a = parseVer(latest), b = parseVer(current);
    for (int i = 0; i < 3; ++i) if (a.n[i] != b.n[i]) return a.n[i] > b.n[i];
    if (a.rank != b.rank) return a.rank > b.rank;
    return a.rank == 2 && a.rc > b.rc;
}
std::string fetchLatestTag() {
    std::string tag;
#ifdef COOKIE_ADDONS_WINDOWS
    std::string body;
    HINTERNET s = WinHttpOpen(L"CookieAddons-UpdateCheck", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return tag;
    WinHttpSetTimeouts(s, 5000, 5000, 5000, 5000);
    HINTERNET c = WinHttpConnect(s, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/repos/sn7d/Cookie-Trainer/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(r, nullptr)) {
        DWORD status = 0, len = sizeof status;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
        DWORD avail = 0;
        while (status == 200 && body.size() < 256 * 1024 && WinHttpQueryDataAvailable(r, &avail) && avail) {
            std::string chunk(avail, '\0');
            DWORD got = 0;
            if (!WinHttpReadData(r, &chunk[0], avail, &got) || !got) break;
            body.append(chunk, 0, got);
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    const size_t k = body.find("\"tag_name\"");
    if (k == std::string::npos) return tag;
    const size_t q1 = body.find('"', body.find(':', k) + 1), q2 = q1 == std::string::npos ? q1 : body.find('"', q1 + 1);
    if (q2 != std::string::npos) tag = body.substr(q1 + 1, q2 - q1 - 1);
    if (tag.size() > 32) tag.clear();
#endif
    return tag;
}
void startCheck() {
    if (g_checkStarted.exchange(true)) return;
    g_checkTold = false;
    std::thread([] {
        const std::string tag = fetchLatestTag();
        { std::lock_guard<std::mutex> l(g_checkLock); g_latest = tag; }
        g_checkDone = true;
    }).detach();
}
void checkTick() {
    if (g_checkAtStart && !g_checkedAtStart) { g_checkedAtStart = true; startCheck(); }
    if (!g_checkDone || g_checkTold) return;
    g_checkTold = true;
    std::string tag;
    { std::lock_guard<std::mutex> l(g_checkLock); tag = g_latest; }
    g_checkStarted = false;
    g_checkDone = false;
    if (tag.empty()) return notify("Cookie Addons: couldn't reach GitHub");
    if (!newer(tag, COOKIE_ADDONS_VERSION)) return notify(fmt("Cookie Addons %s is the latest", COOKIE_ADDONS_VERSION));
    notify(fmt("Cookie Addons %s is out (you have %s): github.com/sn7d/Cookie-Trainer/releases", tag.c_str(), COOKIE_ADDONS_VERSION));
}
void KEROSENE_CALL checkNow(void*) { notify("Checking GitHub..."); startCheck(); }
void KEROSENE_CALL checkAtStart(void*, int32_t v) {
    g_checkAtStart = v != 0;
}
void KEROSENE_CALL versionText(void*, char* out, uint32_t cap) { putText(out, cap, COOKIE_ADDONS_VERSION); }
void KEROSENE_CALL hostText(void*, char* out, uint32_t cap) {
    putText(out, cap, g_inCookieTrainer ? "Cookie Trainer" : fmt("Kerosene %s", g_api && g_api->kerosene_version ? g_api->kerosene_version : "?"));
}

// ---- Turn Everything Off, menu events -----------------------------------------------------------------------
struct SavedItem { KeroItem item; bool* b; };
std::vector<SavedItem> g_toggles;
KeroItem g_lightsItem = 0, g_indicatorsItem = 0;

void allOff() {
    for (const SavedItem& s : g_toggles) { *s.b = false; g_api->item_set_toggle(g_ctx, s.item, 0); }
    g_lights = g_indicators = 0;
    g_api->item_set_list(g_ctx, g_lightsItem, 0);
    g_api->item_set_list(g_ctx, g_indicatorsItem, 0);
    lookChanged();
    driveStop(nullptr);
    g_fovOn = false;
    if (g_fovToggle) g_api->item_set_toggle(g_ctx, g_fovToggle, 0);
    fovApply();
}
void KEROSENE_CALL onEvent(void*, const KeroEventV1* e) {
    if (e->type == KEROSENE_EVENT_EFFECTS_OFF) allOff();
    else if (e->type == KEROSENE_EVENT_MENU_OPENED && g_shopSort == 0) g_shopsDirty = true;  // nearest first, from here
}

void KEROSENE_CALL tick(void*, double dt) {
    g_now += dt;
    if (g_shopsDirty) buildShops();
    if (g_garageDirty) buildGarage();
    const Vehicle v = myVehicle();
    if (v != g_lastVehicle) {  // got into another vehicle
        g_lastVehicle = v;
        applyLook(v, false);
    }
    if (g_keepClean && v.valid() && g_now >= g_nextClean) {
        g_nextClean = g_now + 0.5;
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
    }
    driveTick();
    checkTick();
}

// ---- Pages --------------------------------------------------------------------------------------------------
KeroItem savedToggle(KeroMenu m, const char* label, const char* desc, bool* b, bool exp = false) {
    const KeroItem it = g_api->add_toggle(g_ctx, m, label, desc, *b, setBool, b);
    g_api->item_set_saved(g_ctx, it, 1);
    if (exp) g_api->item_set_badge(g_ctx, it, KEROSENE_BADGE_EXP);
    g_toggles.push_back({it, b});
    return it;
}
void action(KeroMenu m, const char* label, const char* desc, KeroActionFn fn, bool exp = false) {
    const KeroItem it = g_api->add_action(g_ctx, m, label, desc, fn, nullptr);
    if (exp) g_api->item_set_badge(g_ctx, it, KEROSENE_BADGE_EXP);
}

void buildPages() {
    void* c = g_ctx;
    const KeroMenu root = g_api->menu_create(c, "Cookie Addons");
    g_garageMenu = g_api->menu_create(c, "Garage");
    const KeroMenu extras = g_api->menu_create(c, "Vehicle Extras");
    const KeroMenu look = g_api->menu_create(c, "Appearance");
    const KeroMenu damage = g_api->menu_create(c, "Damage");
    const KeroMenu drive = g_api->menu_create(c, "Auto-Drive");
    g_shopsMenu = g_api->menu_create(c, "Shops");
    const KeroMenu fov = g_api->menu_create(c, "Field of View");
    const KeroMenu about = g_api->menu_create(c, "About Cookie Addons");

    if (g_inCookieTrainer)
        g_api->add_header(c, root, "Cookie Trainer has all of these built in");
    g_api->add_link(c, root, "Garage", "Your saved cars: save the one you're in, then spawn it any time.", g_garageMenu);
    g_api->add_link(c, root, "Vehicle Extras", "Appearance (dirt, lights, indicators, doors, windows, wheelies) and damage "
                    "options for the vehicle you're in.", extras);
    g_api->add_link(c, root, "Auto-Drive", "Your character drives you to the waypoint, or around the city.", drive);
    g_api->add_link(c, root, "Shops", "Repair shops, customs shops, motorcycle shops, marinas and hangars: teleport there, "
                    "with your vehicle.", g_shopsMenu);
    g_api->add_link(c, root, "Field of View", "A wider or narrower camera, on foot and in vehicles, with no lag.", fov);
    g_api->add_link(c, root, "About Cookie Addons", "Version, updates, credits and where to report a problem.", about);

    // Vehicle Extras
    g_api->add_link(c, extras, "Appearance", "Dirt, headlights, indicators, interior light, neons, siren, doors, windows, wheelies.", look);
    g_api->add_link(c, extras, "Damage", "Health readouts, damage switches, and ways to break it.", damage);

    // Appearance
    {
        g_api->add_int(c, look, "Dirt", "How dirty the body looks: 0 just washed, 15 caked in mud. Set on "
                                          "the car you're in and each one you get into; it gets dirty again as you drive.",
                                          0, 0, 15, 1, "%d", setDirt, nullptr);
        savedToggle(look, "Keep Clean", "Washes the car you're in every half second, so it never gets dirty.", &g_keepClean);
        static const char* const lights[] = {"Game's", "Always Off", "Always On"};
        g_lightsItem = g_api->add_list(c, look, "Headlights", "Game's: on at night and in the rain as usual. Always Off: dark, "
                                       "even at night. Always On: on, even at noon.", lights, 3, 0, setLights, nullptr);
        g_api->item_set_saved(c, g_lightsItem, 1);
        static const char* const ind[] = {"Off", "Left", "Right", "Hazards"};
        g_indicatorsItem = g_api->add_list(c, look, "Indicators", "Turn signals that blink until you change this: left, right, "
                                           "or both (hazard lights).", ind, 4, 0, setIndicators, nullptr);
        g_api->item_set_badge(c, g_indicatorsItem, KEROSENE_BADGE_EXP);
        savedToggle(look, "Interior Light", "Turns on the light inside the car.", &g_interiorLight, true);
        savedToggle(look, "Hide Neons", "Switches off the underglow on a car that has neons.", &g_hideNeons, true);
        savedToggle(look, "Silent Siren", "Police and emergency vehicles: the lights flash but the siren makes no sound.", &g_mutedSiren, true);
        savedToggle(look, "Wheelies", "Lets a car lift its front wheels when you floor it from a stop, like a muscle car with "
                    "a wheelie bar.", &g_wheelie, true);
        action(look, "Open All Doors", "Opens every door, the bonnet and the boot of the car you're in.", [](void*) {
            const Vehicle v = needVehicle();
            if (v.valid()) for (int d = 0; d < 6; ++d) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
        });
        action(look, "Close All Doors", "Shuts every door, the bonnet and the boot.", [](void*) {
            const Vehicle v = needVehicle();
            if (v.valid()) VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);
        });
        action(look, "Roll Down Windows", "Lowers every side window.", [](void*) {
            const Vehicle v = needVehicle();
            if (v.valid()) VEHICLE::ROLL_DOWN_WINDOWS(v);
        }, true);
        action(look, "Roll Up Windows", "Raises every side window.", [](void*) {
            const Vehicle v = needVehicle();
            if (v.valid()) for (int w = 0; w < 4; ++w) VEHICLE::ROLL_UP_WINDOW(v, w);
        }, true);
    }

    // Damage
    g_api->add_info(c, damage, "Engine Health", "The engine of the car you're in: 100% is new; it smokes under about 40% and "
                    "catches fire at 0%.", engineHealth, nullptr);
    g_api->add_info(c, damage, "Body Health", "How damaged the body is: 100% is new.", bodyHealth, nullptr);
    g_api->add_info(c, damage, "Fuel Tank Health", "The fuel tank: under 0% it leaks and can blow up.", tankHealth, nullptr);
    savedToggle(damage, "No Dents", "The car still takes damage but the body never shows it: no dents or scratches.", &g_noDents);
    savedToggle(damage, "Wheels Stay On", "The wheels can't be knocked or blown off.", &g_wheelsStay);
    savedToggle(damage, "Unbreakable Lights", "Headlights and tail lights can't be smashed.", &g_lightsStay);
    savedToggle(damage, "Parts Stay On", "Doors, bonnet and bumpers can't come off in a crash.", &g_partsStay);
    savedToggle(damage, "Fuel Tank Protected", "Shooting the fuel tank does nothing: no leak, no fire.", &g_tankSafe);
    g_api->add_header(c, damage, "Break It");
    action(damage, "Burst All Tyres", "Pops every tyre of the car you're in, down to the rims.", [](void*) {
        const Vehicle v = needVehicle();
        if (v.valid()) for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_BURST(v, t, TRUE, 1000.f);
    }, true);
    action(damage, "Smash Windows", "Knocks out every window.", [](void*) {
        const Vehicle v = needVehicle();
        if (v.valid()) for (int w = 0; w < 8; ++w) VEHICLE::REMOVE_VEHICLE_WINDOW(v, w);
    });
    action(damage, "Break Off Doors", "Every door, the bonnet and the boot fall off.", [](void*) {
        const Vehicle v = needVehicle();
        if (v.valid()) for (int d = 0; d < 6; ++d) VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, d, FALSE);
    });
    action(damage, "Engine Smoking", "Damages the engine until it smokes (25% health).", [](void*) {
        const Vehicle v = needVehicle();
        if (v.valid()) VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 250.f);
    });
    action(damage, "Explode Vehicle", "Blows up the vehicle you're in. You're put out of it first, but you're standing right "
           "beside it: turn on God Mode in your menu before you press this.", [](void*) {
        const Vehicle v = needVehicle();
        if (!v.valid()) return;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
        VEHICLE::EXPLODE_VEHICLE(v, TRUE, FALSE, Entity());
    });

    // Auto-Drive
    action(drive, "Drive to Waypoint", "Your character drives you to the waypoint on your map with the game's own driving "
           "AI, following the roads. Sit in the driver's seat first. It stops when you arrive, when you press accelerate or "
           "brake (W / S, or a trigger), when you leave the car or when you remove the waypoint.",
           [](void*) { driveStart(DRIVE_WAYPOINT); }, true);
    action(drive, "Wander", "Your character drives around the city on their own, until you press accelerate or brake.",
           [](void*) { driveStart(DRIVE_WANDER); }, true);
    action(drive, "Stop Auto-Drive", "Gives you the wheel back.", [](void*) { driveStop("stopped"); });
    g_api->add_info(c, drive, "Auto-Drive", "What Auto-Drive is doing now.", driveStatus, nullptr);
    {
        const KeroItem sp = g_api->add_int(c, drive, "Auto-Drive Speed", "The fastest it drives. It still slows for corners "
                                           "and traffic unless the driving style says otherwise.", g_driveKmh, 20, 200, 10, "%d km/h",
                                           [](void*, int32_t v) { g_driveKmh = v; if (g_drive != DRIVE_OFF && g_driveCar.valid()) driveIssue(g_driveCar); },
                                           nullptr);
        g_api->item_set_saved(c, sp, 1);
        const KeroItem st = g_api->add_list(c, drive, "Driving Style", "Careful: keeps its distance and goes around traffic. "
                                            "Normal: like a normal driver, stops at red lights. Rushed: overtakes and weaves. "
                                            "Ignore Lights: like Normal but runs red lights.", kDriveStyleNames, 4, g_driveStyle,
                                            [](void*, int32_t v) { g_driveStyle = std::max(0, std::min(3, v)); if (g_drive != DRIVE_OFF && g_driveCar.valid()) driveIssue(g_driveCar); },
                                            nullptr);
        g_api->item_set_saved(c, st, 1);
    }

    // Field of View
    g_fovToggle = g_api->add_toggle(c, fov, "Custom Field of View", "Zooms your normal camera out (wider, see more around you) "
                                    "or in, on foot and in vehicles, by the Field of View below. It's done inside the game's own "
                                    "camera, so it never lags behind, and the game's own zoom (aiming, cars, cutscenes) still "
                                    "works, just wider. Game build 1.0.2.1 only.", 0, fovToggle, nullptr);
    g_api->item_set_badge(c, g_fovToggle, KEROSENE_BADGE_EXP);
    {
        const KeroItem p = g_api->add_int(c, fov, "Field of View", "How wide the camera sees with Custom Field of View on: 100% "
                                          "is the game's own, 150% is half as wide again, under 100% zooms in.", g_fovPct, 50, 200, 5,
                                          "%d%%", fovPct, nullptr);
        g_api->item_set_saved(c, p, 1);
    }
    g_api->add_info(c, fov, "Game's Own Field of View", "What the game's camera uses right now, to compare (while Custom Field "
                    "of View is on, the game still reports its own).", fovGame, nullptr);

    // About
    g_api->add_info(c, about, "Version", "Cookie Addons comes with each Cookie Trainer release.", versionText, nullptr);
    g_api->add_info(c, about, "Running In", "The menu that loaded this addon.", hostText, nullptr);
    action(about, "Check for Updates", "Asks GitHub once for the latest Cookie Trainer release (Cookie Addons ships with it) "
           "and says whether there's a newer one. Nothing about you or your game is sent.", checkNow);
    {
        const KeroItem t = g_api->add_toggle(c, about, "Check for Updates at Start", "Checks once each time the game starts, "
                                             "and tells you only when there's a newer version.", 0, checkAtStart, nullptr);
        g_api->item_set_saved(c, t, 1);
    }
    g_api->add_header(c, about, "Report a Problem");
    action(about, "github.com/sn7d/Cookie-Trainer/issues", "Open an issue there and say it's about Cookie Addons, with your "
           "ViceHook.log (in the game folder).", [](void*) { notify("github.com/sn7d/Cookie-Trainer/issues"); });
    g_api->add_header(c, about, "Credits");
    action(about, "Cookiecodes", "Cookie Trainer and Cookie Addons (github.com/sn7d).", nullptr);
    action(about, "ChuangHoward902", "Found the game's camera code that Custom Field of View hooks (first-person-native, MIT).", nullptr);
    action(about, "ACDevkit and the Kerosene contributors", "Kerosene, the addon API and the teleport landing this follows (MIT).", nullptr);
}

}  // namespace

int32_t info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
    snprintf(out->id, sizeof out->id, "io.github.sn7d.cookie-addons");
    snprintf(out->name, sizeof out->name, "Cookie Addons");
    snprintf(out->version, sizeof out->version, "%s", COOKIE_ADDONS_VERSION);
    return KEROSENE_OK;
}

int32_t init(const KeroseneApiV1* api) {
    // Needs ABI 1.1: events, page clearing, headers, text input and saved values.
    if (!KEROSENE_API_HAS(api, item_set_saved)) {
        api->log(api->context, KEROSENE_LOG_ERROR, "Cookie Addons needs Kerosene 0.10.0 or later (addon API 1.1)");
        return KEROSENE_ERROR;
    }
    g_api = api;
    g_ctx = api->context;
    g_toggles.clear();
    g_lastVehicle = Vehicle();
#ifdef COOKIE_ADDONS_WINDOWS
    g_inCookieTrainer = GetModuleHandleW(L"CookieTrainer.asi") != nullptr;
#endif
    char dir[1024] = "";
    if (api->get_data_dir(g_ctx, dir, sizeof dir) == KEROSENE_OK) g_dataDir = dir;
    garageLoad();
    g_shopsDirty = g_garageDirty = true;
    buildPages();
    api->register_tick(g_ctx, tick, nullptr);
    api->subscribe(g_ctx, KEROSENE_EVENT_EFFECTS_OFF, onEvent, nullptr);
    api->subscribe(g_ctx, KEROSENE_EVENT_MENU_OPENED, onEvent, nullptr);
    // The vehicles' categories are hashed once, here, rather than on the first Shop for This Vehicle.
    indexVehicles();
    logInfo(fmt("Cookie Addons %s started (%zu saved cars, %d shops)", COOKIE_ADDONS_VERSION, g_garage.size(), kShopCount));
    return KEROSENE_OK;
}

void shutdown() {
    if (!g_api) return;
    driveStop(nullptr);
    fovShutdown();
    g_fovOn = false;
    g_api = nullptr;
}

// Tests (the simulator) read these.
bool fovOn() { return g_fovOn; }
int shopCount() { return kShopCount; }
size_t garageSize() { return g_garage.size(); }
const char* specialistKind(uint64_t key) {
    indexVehicles();
    const VehicleRow* r = vehicleRow(key);
    if (!r) return "unknown";
    const std::string c = r->category;
    if (c == "Motorcycles & Bicycles") return "shop-bike";
    if (c == "Boats") return "shop-boat";
    if (c == "Planes" || c == "Helicopters") return "shop-air";
    if (c == "Trailers & Trains") return "none";
    return "shop-car";
}
uint64_t keyOf(const char* name) { return modelKey(name); }
}  // namespace cookie_addons

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) { return cookie_addons::info(out); }
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) { return cookie_addons::init(api); }
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { cookie_addons::shutdown(); }
}
