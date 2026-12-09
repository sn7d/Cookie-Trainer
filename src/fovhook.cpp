// Cookie Trainer - Custom Field of View without a second camera (Camera & Freecam).
//
// Why: the first version copied the game's camera into a script camera every frame. A script reads the camera's
// position after the game has placed it, so the copy always showed the previous frame: it trailed in fast turns.
// How (game build 1.0.2.1 only), from ChuangHoward902/first-person-native (MIT), which found the spot:
//   every camera frame is copied by one function that stores the frame's FOV (vertical, degrees) with
//   `vmovss [rcx+0x50], xmm0` at RVA 0x53AFAC5. Cookie Trainer points those 5 bytes at a small body in its own page
//   near the game; the body calls filter(fov, frame), stores what it returns and jumps back. The filter widens the FOV
//   the way a lens does (tan(fov/2) * scale), so the game's own zoom (aiming, vehicles, cutscenes) still works, just
//   wider. Nothing trails: the game draws the frame with the new FOV itself.
// What keeps it from hurting anything:
//   - nothing is changed until Custom Field of View is first switched on;
//   - the build stamp, image size and the 5 bytes are checked first; bytes another mod changed are left alone, and
//     Camera & Freecam falls back to the script camera;
//   - the 5 bytes are swapped with one 16-byte compare-exchange, so no game thread sees half of them;
//   - the body calls the filter through a pointer in its own page; Unload puts the 5 bytes back, then clears the
//     pointer, so a game thread still in the body never calls into an unloaded Cookie Trainer. The page is never freed.
#include "cookietrainer.h"

#include <atomic>
#include <climits>
#include <cstring>

namespace fovhook {
namespace {
std::string g_why;
int g_state = 0;  // 0 not tried, 1 installed, -1 can't

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint64_t kStoreRva = 0x053AFAC5;  // vmovss [rcx+0x50], xmm0: the frame copy's FOV store
const uint8_t kStore[5] = {0xC5, 0xFA, 0x11, 0x41, 0x50};

std::atomic<float> g_scale{1.0f};
// FOVs the filter produced lately: a copy of a frame that's already widened is left alone.
constexpr int kRecent = 32;
std::atomic<uint32_t> g_recent[kRecent];
std::atomic<uint32_t> g_recentAt{0};

uint64_t g_base = 0;
uint8_t* g_body = nullptr;  // never freed
constexpr size_t kSlotOff = 0x100;  // the filter pointer inside the body page
uint8_t g_orig[16] = {};    // the 16-byte block around the store, before the patch

float widen(float degrees, float scale) {
    const double half = degrees * 3.14159265358979 / 360.0;
    return static_cast<float>(std::atan(std::tan(half) * scale) * 360.0 / 3.14159265358979);
}

// Runs on whatever game thread copies a camera frame: plain arithmetic and atomics only.
float filter(float fov, const void* /*frame*/) {
    const float s = g_scale.load(std::memory_order_relaxed);
    if (s == 1.0f || !(fov > 1.0f && fov < 170.0f)) return fov;
    uint32_t bits;
    memcpy(&bits, &fov, 4);
    for (const auto& r : g_recent)
        if (r.load(std::memory_order_relaxed) == bits) return fov;  // already widened
    const float out = widen(fov, s);
    if (!(out > 1.0f && out < 170.0f)) return fov;
    memcpy(&bits, &out, 4);
    g_recent[g_recentAt.fetch_add(1, std::memory_order_relaxed) % kRecent].store(bits, std::memory_order_relaxed);
    return out;
}

bool peek(uint64_t p, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t* allocNear(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uint64_t lo = at > 0x7FF00000ull ? at - 0x7FF00000ull : gran, hi = at + 0x7FF00000ull;
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            const uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    }
    return nullptr;
}

// Writes the 16-byte block holding the store in one compare-exchange.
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
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    VirtualProtect(reinterpret_cast<void*>(block), 16, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(block), 16);
    return ok;
}

bool install() {
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != COOKIETRAINER_GAME_BUILD || size != kImageSize) {
        g_why = util::fmt("needs game build 1.0.2.1 (this one is %08X)", stamp);
        return false;
    }
    const uint64_t site = g_base + kStoreRva, block = site & ~15ull;
    if (site + sizeof kStore > block + 16) { g_why = "the game's code isn't laid out as expected"; return false; }
    if (!peek(block, g_orig, 16) || memcmp(g_orig + (site - block), kStore, sizeof kStore) != 0) {
        g_why = "another mod already changed the game's field of view code (a FOV or first-person plugin?)";
        util::log("fovhook: the bytes at RVA %08X don't match: left alone", uint32_t(kStoreRva));
        return false;
    }
    g_body = allocNear(site);
    if (!g_body) { g_why = "no memory near the game for the hook"; return false; }

    // pushfq; push rax rcx rdx r8 r9 r10 r11; push rbp; mov rbp,rsp; and rsp,-16; sub rsp,70h; save xmm1-5;
    // mov rdx,rcx; mov rax,[slot]; test rax,rax; jz +2; call rax (filter: xmm0 fov, rdx frame -> xmm0);
    // restore xmm1-5; mov rsp,rbp; pop rbp; pop r11..rax; popfq; the original store; jmp back.
    uint8_t c[0x100];
    size_t n = 0;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) c[n++] = x; };
    put({0x9C, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});
    put({0x55, 0x48, 0x89, 0xE5, 0x48, 0x83, 0xE4, 0xF0, 0x48, 0x83, 0xEC, 0x70});
    put({0xC5, 0xF8, 0x11, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x11, 0x54, 0x24, 0x30, 0xC5, 0xF8, 0x11, 0x5C, 0x24, 0x40,
         0xC5, 0xF8, 0x11, 0x64, 0x24, 0x50, 0xC5, 0xF8, 0x11, 0x6C, 0x24, 0x60});
    put({0x48, 0x89, 0xCA});        // mov rdx, rcx
    put({0x48, 0x8B, 0x05});        // mov rax, [rip+disp32]
    const int32_t disp = int32_t(kSlotOff - (n + 4));
    memcpy(c + n, &disp, 4);
    n += 4;
    put({0x48, 0x85, 0xC0, 0x74, 0x02, 0xFF, 0xD0});  // test rax,rax; jz +2; call rax
    put({0xC5, 0xF8, 0x10, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x10, 0x54, 0x24, 0x30, 0xC5, 0xF8, 0x10, 0x5C, 0x24, 0x40,
         0xC5, 0xF8, 0x10, 0x64, 0x24, 0x50, 0xC5, 0xF8, 0x10, 0x6C, 0x24, 0x60});
    put({0x48, 0x89, 0xEC, 0x5D, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58, 0x9D});
    put({0xC5, 0xFA, 0x11, 0x41, 0x50});  // the original store
    put({0xFF, 0x25, 0, 0, 0, 0});         // jmp [rip+0] -> back to the game
    const uint64_t back = site + sizeof kStore;
    memcpy(c + n, &back, 8);
    n += 8;
    if (n > kSlotOff) { g_why = "internal: hook body too big"; return false; }
    memcpy(g_body, c, n);
    const uint64_t fn = reinterpret_cast<uint64_t>(&filter);
    memcpy(g_body + kSlotOff, &fn, 8);
    FlushInstructionCache(GetCurrentProcess(), g_body, 0x200);

    const int64_t rel = int64_t(reinterpret_cast<uint64_t>(g_body)) - int64_t(site + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) { g_why = "the hook page is out of reach"; return false; }
    uint8_t want[16];
    memcpy(want, g_orig, 16);
    const size_t at = size_t(site - block);
    want[at] = 0xE9;  // jmp rel32 -> body
    const int32_t rel32 = int32_t(rel);
    memcpy(want + at + 1, &rel32, 4);
    if (!swapBlock(block, want, g_orig)) { g_why = "the game's code couldn't be changed"; return false; }
    util::log("fovhook: installed (image %llX, body %p)", (unsigned long long)g_base, (void*)g_body);
    return true;
}
#endif
}  // namespace

bool available(std::string* why) {
    if (!g_state) {
#if defined(_WIN32) && defined(_MSC_VER)
        g_state = install() ? 1 : -1;
#else
        g_why = "not in this build";  // the simulator: Camera & Freecam uses its script-camera fallback
        g_state = -1;
#endif
        if (g_state < 0) util::log("fovhook: not used: %s", g_why.c_str());
    }
    if (why) *why = g_why;
    return g_state > 0;
}

void setScale(float s) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_state > 0) g_scale.store(s, std::memory_order_relaxed);
#else
    (void)s;
#endif
}

float widenBy(float degrees, float scale) {
    const double half = degrees * 3.14159265358979 / 360.0;
    return float(std::atan(std::tan(half) * scale) * 360.0 / 3.14159265358979);
}

void shutdown() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_state <= 0 || !g_body) return;
    g_scale.store(1.0f);
    const uint64_t site = g_base + kStoreRva, block = site & ~15ull;
    uint8_t now[16];
    if (peek(block, now, 16) && now[site - block] == 0xE9) swapBlock(block, g_orig, now);
    *reinterpret_cast<volatile uint64_t*>(g_body + kSlotOff) = 0;  // a thread still in the body skips the call
    Sleep(20);
    g_state = 0;
#endif
}

}  // namespace fovhook
