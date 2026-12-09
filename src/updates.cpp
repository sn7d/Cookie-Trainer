// Cookie Trainer - the opt-in update notice (Menu Settings > Check for Updates at Start, off by default).
// Once per start, on its own thread, asks GitHub for the latest release of sn7d/Cookie-Trainer (a single HTTPS GET to
// api.github.com, 5 s timeout, nothing about you or your game is sent) and, if it's newer than this build, says so
// once. The UI fiber shows the notification: game and menu calls stay off the thread. The thread is detached and
// touches only its own WinHTTP handles and g_latest; every WinHTTP wait is capped at 5 s.
#include "cookietrainer.h"
#include "version.h"

#include <atomic>
#include <mutex>
#include <thread>

#if defined(_WIN32) && defined(_MSC_VER)
#include <winhttp.h>
#endif

namespace updates {
namespace {
std::atomic<bool> g_started{false}, g_done{false};
std::mutex g_lock;
std::string g_latest;  // the tag GitHub named, set by the thread before g_done
bool g_told = false;

struct Ver { int n[3] = {0, 0, 0}; int rank = 3; int rc = 0; };  // rank: alpha 0, beta 1, rc 2, release 3

Ver parse(std::string s) {
    Ver v;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(0, 1);
    const size_t dash = s.find('-');
    const std::string nums = s.substr(0, dash), tag = dash == std::string::npos ? std::string() : util::lower(s.substr(dash + 1));
    sscanf(nums.c_str(), "%d.%d.%d", &v.n[0], &v.n[1], &v.n[2]);
    if (tag.rfind("alpha", 0) == 0) v.rank = 0;
    else if (tag.rfind("beta", 0) == 0) v.rank = 1;
    else if (tag.rfind("rc", 0) == 0) { v.rank = 2; v.rc = atoi(tag.c_str() + 2); }
    return v;
}

#if defined(_WIN32) && defined(_MSC_VER)
// GET https://api.github.com/repos/sn7d/Cookie-Trainer/releases/latest; returns its tag_name, or "" on any failure.
std::string fetchLatestTag() {
    std::string body, tag;
    HINTERNET s = WinHttpOpen(L"CookieTrainer-UpdateCheck", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return tag;
    WinHttpSetTimeouts(s, 5000, 5000, 5000, 5000);
    HINTERNET c = WinHttpConnect(s, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/repos/sn7d/Cookie-Trainer/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                    : nullptr;
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(r, nullptr)) {
        DWORD status = 0, len = sizeof status;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len,
                            WINHTTP_NO_HEADER_INDEX);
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
    return tag.size() <= 32 ? tag : std::string();
}
#else
std::string fetchLatestTag() { return std::string(); }  // the simulator has no network
#endif
}  // namespace

bool newer(const std::string& latest, const std::string& current) {
    const Ver a = parse(latest), b = parse(current);
    for (int i = 0; i < 3; ++i)
        if (a.n[i] != b.n[i]) return a.n[i] > b.n[i];
    if (a.rank != b.rank) return a.rank > b.rank;
    return a.rank == 2 && a.rc > b.rc;
}

// Starts the check once, if Check for Updates at Start is on; shows the notice once it's back.
void tick() {
    if (!g_started && ui::settings.checkUpdates) {
        g_started = true;
        util::log("updates: checking GitHub for a newer release");
        std::thread([] {
            const std::string tag = fetchLatestTag();
            { std::lock_guard<std::mutex> l(g_lock); g_latest = tag; }
            g_done = true;
        }).detach();
    }
    if (!g_done || g_told) return;
    g_told = true;
    std::string tag;
    { std::lock_guard<std::mutex> l(g_lock); tag = g_latest; }
    if (tag.empty()) return util::log("updates: couldn't reach GitHub (no notice)");
    if (!newer(tag, COOKIETRAINER_VERSION_STRING)) return util::log("updates: %s is the latest (this is %s)", tag.c_str(), COOKIETRAINER_VERSION_STRING);
    util::log("updates: %s is out (this is %s)", tag.c_str(), COOKIETRAINER_VERSION_STRING);
    util::notify("Cookie Trainer %s is out (you have %s): Report a Problem > Open the GitHub Page", tag.c_str(), COOKIETRAINER_VERSION_STRING);
}
}  // namespace updates
