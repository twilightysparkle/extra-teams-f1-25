// twilight.extra-teams-2025 native part (0.9.0, split from twilight.extra-teams 0.8.39 on 2026-11-30; built with
// native/build_2025.sh from this file, the shared extra_teams.cpp belongs to the 2026 addon).
// 0.9.0 adds, for option team_2025 = both (detected from the DB: stock list f1_2025 = entrant_list_15 holds 24 rows):
//  - the 2025 Driver Career wizard stays stock (0.9.1: 0.9.0's start_in_f1 also removed Start in F2; user: F2 adds no
//    F1 teams). In the 11th-team step pick None (team_icon_none): an icon pick would add Konnersport/APXGP twice;
//  - ownership gate (user 2026-11-30: "just warn and disable the functionality"): without the F1 2026 season pack
//    (content::owned("f1_2026") == not_owned, or last session's swofty/entitlements.json says false while the game has
//    no answer yet, or env XT_FORCE_NO_2026=1 for a test) a popup warns once, Konnersport + APXGP are dropped from
//    every session at StateLoadSession;
//  - a log of every non-GP session grid ("session grid:") to see what a career really runs.
//
// Original header (0.8.13): keep the story team (Konnersport / APXGP) out of a Grand Prix when the
// player drives for My Team.
//
// User 2026-11-25: "Konner ... should not get included if my team is picked, like how my team isn't included if not
// picked". A 2026 Grand Prix always runs list f1_custom_team_2026 = 22 stock + 2 My Team seats + 2 Konnersport (26).
// The game drops the empty My Team seats itself (remove_team_without_players) when the player is not My Team -> 24.
// With My Team picked all 26 stay, more than the 24 garages/pit boxes of the world (Daytona: My Team could not pit).
//
// At StateLoadSession Entering (flow.state event) the session's entrants are final and no car is built yet
// (participants fill between Updating and Exiting; swofty-src core/era_logic.hpp session trace). The entrants live in
// the entrants manager: g_Game_Manager -> GameManager+0xc0 mode context -> +0x88 holder -> +0x260 manager;
// manager+0x2e0..+0x2e8 = vector of 0x88-byte EntrantRecords, team stat id u16 at +0x5a; holder+0x278 = mode name.
// When the list holds a My Team car (team stat 104 = f1_custom_team, 488 = f1_custom_team_26) and a story-team car
// (129 Konnersport, 130 konnersport_26, 154 APXGP zenith_25), the story-team records are moved behind the others (stable partition, every
// record's bytes kept, so nothing is freed twice) and the vector's end pulled in. Grand Prix modes only.
// SWOFTY: log prefix [extra-teams].
#include <swofty_api.h>
#include <swofty/events.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>
#include <swofty/db.hpp>
#include <swofty/career.hpp>
#include <swofty/systems/content.hpp>
#include <swofty/popup.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef XT_YEAR
#define XT_TAG "2025+2026"
#elif XT_YEAR == 2025
#define XT_TAG "2025"
#else
#define XT_TAG "2026"
#endif

namespace {

namespace mem = swofty::mem;

constexpr size_t GM_MODE_CONTEXT = 0xc0;
constexpr size_t MODE_SETUP = 0x88;
constexpr size_t MODE_NAME = 0x278;
constexpr size_t SETUP_MODES = 0x260;
constexpr size_t SESSION_BEGIN = 0x2e0;
constexpr size_t SESSION_END = 0x2e8;
constexpr size_t RECORD = 0x88;
constexpr size_t TEAM = 0x5a;
constexpr size_t MAX_ENTRANTS = 64;

constexpr uint16_t MY_TEAM[] = {104, 488};
// split 2026-11-30: one source, XT_YEAR=2025 (twilight.extra-teams-2025: Konnersport 129 / APXGP 154, filter only) or
// XT_YEAR=2026 (twilight.extra-teams-2026: konnersport_26 130, filter + menu-car livery). Each DLL moves only its own
// teams, so both addons can run together. No XT_YEAR = the old combined twilight.extra-teams (+ diagnostic hooks).
#if XT_YEAR == 2025
constexpr uint16_t STORY[] = {129, 154};
#elif XT_YEAR == 2026
constexpr uint16_t STORY[] = {130};
#else
constexpr uint16_t STORY[] = {129, 130, 154};  // 130 = konnersport_26 (0.8.16)
#endif

bool in(const uint16_t *b, size_t n, uint16_t v)
{
    for (size_t i = 0; i < n; i++)
        if (b[i] == v)
            return true;
    return false;
}

std::string teams_text(const std::vector<uint16_t> &t)
{
    std::string s;
    for (size_t i = 0; i < t.size(); i++)
        s += (i ? "," : "") + std::to_string(t[i]);
    return s;
}

std::string mode_name(uintptr_t holder)
{
    uintptr_t p = 0;
    char buf[48] = {};
    if (!mem::read(holder + MODE_NAME, p) || !p || !mem::read(p, buf))
        return "?";
    buf[sizeof buf - 1] = 0;
    return buf;
}

uint32_t logged;

// 0.9.0: log the session grid of every non-GP session (career A/B: did the f1_2025 rows reach the career?).
uint32_t career_logged;
void career_grid_log(const std::string &mode, uintptr_t begin, uintptr_t end)
{
    if (career_logged >= 16 || !begin || end < begin || (end - begin) % RECORD || (end - begin) / RECORD > MAX_ENTRANTS)
        return;
    size_t n = (end - begin) / RECORD;
    if (!mem::readable(begin, n * RECORD))
        return;
    std::vector<uint16_t> teams(n);
    for (size_t i = 0; i < n; i++)
        std::memcpy(&teams[i], reinterpret_cast<const void *>(begin + i * RECORD + TEAM), 2);
    career_logged++;
    swofty::log("[extra-teams] session grid: %s, %zu entrants (teams %s)", mode.c_str(), n, teams_text(teams).c_str());
}

bool gate_off();

void filter()
{
    uintptr_t slot = swofty::api ? swofty::api->resolve("g_Game_Manager") : 0, gm = 0, ctx = 0, holder = 0, mgr = 0,
              begin = 0, end = 0;
    if (!slot || !mem::read(slot, gm) || !gm || !mem::read(gm + GM_MODE_CONTEXT, ctx) || !ctx ||
        !mem::read(ctx + MODE_SETUP, holder) || !holder || !mem::read(holder + SETUP_MODES, mgr) || !mgr ||
        !mem::read(mgr + SESSION_BEGIN, begin) || !mem::read(mgr + SESSION_END, end))
        return;
    std::string mode = mode_name(holder);
    bool off = gate_off();   // Both without the 2026 pack: the story teams leave every session
    if (mode.rfind("grand_prix", 0) != 0 && !off) {
        career_grid_log(mode, begin, end);   // 0.9.0 diagnostic: which grid a 2025 career session really got
        return;
    }
    if (!begin || end < begin || (end - begin) % RECORD || (end - begin) / RECORD > MAX_ENTRANTS) {
        swofty::log("[extra-teams] My Team filter: %s session entrants unreadable (begin %p end %p), left alone", mode.c_str(),
                    (void *)begin, (void *)end);
        return;
    }
    size_t n = (end - begin) / RECORD;
    if (!mem::readable(begin, n * RECORD))
        return;
    std::vector<uint16_t> teams(n);
    bool my_team = false, story = false;
    for (size_t i = 0; i < n; i++) {
        std::memcpy(&teams[i], reinterpret_cast<const void *>(begin + i * RECORD + TEAM), 2);
        my_team |= in(MY_TEAM, std::size(MY_TEAM), teams[i]);
        story |= in(STORY, std::size(STORY), teams[i]);
    }
    if (!(off && story) && (!my_team || !story)) {
        if (logged++ < 8)
            swofty::log("[extra-teams] My Team filter: %s, %zu entrants (teams %s): %s", mode.c_str(), n, teams_text(teams).c_str(),
                        my_team ? "no story team, nothing to drop" : "player is not My Team, story team stays");
        return;
    }
    std::vector<uint8_t> buf(n * RECORD);
    std::vector<uint16_t> kept;
    size_t k = 0;
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < n; i++) {
            bool drop = in(STORY, std::size(STORY), teams[i]);
            if (drop != (pass == 1))
                continue;
            std::memcpy(buf.data() + k * RECORD, reinterpret_cast<const void *>(begin + i * RECORD), RECORD);
            if (!pass)
                kept.push_back(teams[i]);
            k++;
        }
    std::memcpy(reinterpret_cast<void *>(begin), buf.data(), buf.size());
    *reinterpret_cast<uintptr_t *>(mgr + SESSION_END) = begin + kept.size() * RECORD;
    swofty::log("[extra-teams] %s: %s, %zu story-team car(s) dropped, %zu -> %zu entrants (teams %s)",
                off ? "2026 pack gate (Both off)" : "My Team filter, player drives for My Team", mode.c_str(), n - kept.size(), n, kept.size(), teams_text(kept).c_str());
}

void on_flow(const SwoftyEvent *e, void *)
{
    auto *f = e ? static_cast<const SwoftyFlowState *>(e->data) : nullptr;
    if (!f || e->a != 1 || std::strncmp(f->name, "StateLoadSession", sizeof f->name))
        return;
    filter();
}

// ------------------------------------------------------------------ 0.9.0: 2025 Driver Career with both story teams
constexpr char F1_2025_COUNT[] = "entrants.entrant_lists.entrant_list_15._entrant_instancecount_";

int both = -1;            // -1 not known yet, 0 single team, 1 both (24 rows in f1_2025)
int file_owned = -1;      // swofty/entitlements.json of the last session: -1 none, 0 not owned, 1 owned
bool warned, force_no_2026, was_off, reported;
uint32_t frames;

// Both needs the F1 2026 season pack (12 teams run on the 2026 My Team tracks). Without it the Both part is off.
bool gate_off()
{
    if (both != 1)
        return false;
    if (force_no_2026)
        return true;
    auto own = swofty::content::owned("f1_2026");
    if (own == swofty::content::Ownership::owned)
        return false;
    if (own == swofty::content::Ownership::not_owned)
        return true;
    return file_owned == 0;   // game has no answer yet: last session's answer
}

void read_entitlements_file()
{
    wchar_t exe[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return;
    std::wstring path(exe);
    path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"swofty\\entitlements.json";
    FILE *f = _wfopen(path.c_str(), L"rb");
    if (!f)
        return;
    char buf[512] = {};
    size_t got = std::fread(buf, 1, sizeof buf - 1, f);
    std::fclose(f);
    std::string t(buf, got);
    size_t k = t.find("\"f1_2026\"");
    if (k == std::string::npos)
        return;
    size_t v = t.find_first_not_of(" \t\r\n:", k + 9);
    if (v != std::string::npos)
        file_owned = t.compare(v, 4, "true") == 0 ? 1 : t.compare(v, 5, "false") == 0 ? 0 : -1;
}

void check_both()
{
    if (both >= 0 || !swofty::db::available())
        return;
    int64_t n = 0;
    if (swofty::db::int_at(F1_2025_COUNT, &n) != swofty::db::Result::ok) {
        if (frames > 60 * 120) {   // db never answered: stay out of the way
            both = 0;
            swofty::log("[extra-teams] career: f1_2025 row count unreadable, career changes off");
        }
        return;
    }
    both = n >= 24;
    swofty::log("[extra-teams] career: stock list f1_2025 has %lld rows -> %s (last session's 2026 pack answer: %s)",
                (long long)n, both ? "both story teams on the 2025 grid (12 teams)" : "single story team, 2025 career stays stock",
                file_owned == 1 ? "owned" : file_owned == 0 ? "not owned" : "none");
}

void tick(double, void *)
{
    frames++;
    check_both();
    if (both != 1)
        return;
    bool off = gate_off();
    if (reported && off == was_off)
        return;
    reported = true;
    was_off = off;
    if (!off) {
        swofty::log("[extra-teams] 2026 pack gate: Both on (pack owned or not known yet)");
        return;
    }
    swofty::log("[extra-teams] 2026 pack gate: 2026 pack %s -> Both is OFF: Konnersport + APXGP leave every session",
                force_no_2026 ? "forced off (XT_FORCE_NO_2026)" : "not owned");
    if (!warned) {
        auto r = swofty::popup::show("EXTRA TEAMS 2025: BOTH IS OFF",
                                     "Extra Teams 2025 is set to Both (12 teams), which runs on the 2026 My Team tracks and "
                                     "needs the F1 2026 season pack. You do not own it, so Konnersport and APXGP stay out of "
                                     "your sessions.\nSet Extra Teams 2025 to Konnersport or APXGP in the launcher to race "
                                     "with one of them.");
        warned = r == swofty::popup::Result::ok;
        swofty::log("[extra-teams] 2026 pack gate: warning popup %s", warned ? "queued" : "not available");
    }
}

} // namespace

SWOFTY_ON_LOAD
{
    const char *f = std::getenv("XT_FORCE_NO_2026");
    force_no_2026 = f && *f && *f != '0';
    read_entitlements_file();
    auto r = swofty::events::subscribe(SWOFTY_EVENT_FLOW_STATE, on_flow);
    swofty::log("[extra-teams] My Team filter (" XT_TAG ") %s", r == swofty::events::Result::ok
                                                       ? "armed: with My Team in a Grand Prix the story team stays out"
                                                       : "NOT armed: flow.state subscribe failed");
    auto fr = swofty::events::on_frame(tick);
    swofty::log("[extra-teams] career / 2026 pack gate %s%s", fr == swofty::events::Result::ok ? "armed" : "NOT armed: on_frame failed",
                force_no_2026 ? " (XT_FORCE_NO_2026: 2026 pack treated as not owned)" : "");
}

SWOFTY_ADDON()
