// twilight.extra-teams native part (0.8.13): keep the story team (Konnersport / APXGP) out of a Grand Prix when the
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

#if XT_YEAR == 2026
// 0.9.1: Konnersport sits in stock f1_2026, so the My Team 2026 career (team career_2026_base, stat 487) gets it too
constexpr uint16_t MY_TEAM[] = {104, 488, 487};
#else
constexpr uint16_t MY_TEAM[] = {104, 488};
#endif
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

void filter()
{
    uintptr_t slot = swofty::api ? swofty::api->resolve("g_Game_Manager") : 0, gm = 0, ctx = 0, holder = 0, mgr = 0,
              begin = 0, end = 0;
    if (!slot || !mem::read(slot, gm) || !gm || !mem::read(gm + GM_MODE_CONTEXT, ctx) || !ctx ||
        !mem::read(ctx + MODE_SETUP, holder) || !holder || !mem::read(holder + SETUP_MODES, mgr) || !mgr ||
        !mem::read(mgr + SESSION_BEGIN, begin) || !mem::read(mgr + SESSION_END, end))
        return;
    std::string mode = mode_name(holder);
#if XT_YEAR == 2026
    if (mode.rfind("time_trial", 0) == 0)
        return;
#else
    if (mode.rfind("grand_prix", 0) != 0)
        return;
#endif  // 2026 (0.9.1): every mode except time_trial - stock f1_2026 rows reach careers too; time_trial has no 24-box limit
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
    if (!my_team || !story) {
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
    swofty::log("[extra-teams] My Team filter: %s, player drives for My Team: %zu story-team car(s) dropped, %zu -> %zu "
                "entrants (teams %s)",
                mode.c_str(), n - kept.size(), n, kept.size(), teams_text(kept).c_str());
}

#if XT_YEAR == 2026
void livery_pass(const char *state);  // 0.9.22
#endif

void on_flow(const SwoftyEvent *e, void *)
{
    auto *f = e ? static_cast<const SwoftyFlowState *>(e->data) : nullptr;
#if XT_YEAR == 2026
    if (f && e->a == 1) {
        char st[sizeof f->name + 1] = {};
        std::memcpy(st, f->name, sizeof f->name);
        livery_pass(st);
    }
#endif
    if (!f || e->a != 1 || std::strncmp(f->name, "StateLoadSession", sizeof f->name))
        return;
    filter();
}

// ------------------------------------------------------------------ 0.8.30: Konnersport livery on the team select car
// work/extra-teams/menucar/NOTES.md (static, Steam 1.0.145, stamp 1794312636): the GP/TT team select fills every
// spawned car's look in 0x141c047f0(vm, &id, params), which keys Ent_Get_VehicleCustomisation (call at 0x141c048b5)
// with the PLAYER's own livery key, never the team's. Konnersport drives the customisable My Team car, so it showed the
// player's (grey) look. Fix: the two calls into 0x141c047f0 (0x141bff0ef, 0x141c0183f) go through fill_wrap, which
// remembers the params of the car being filled; the lookup call goes through lookup_wrap, which - for a car whose
// params key names team stat 130 (konnersport_26) - asks for our DB row instead: the kind-0 key (index << 16) of the
// highest vehicle_customisation row whose livery (rec+0x18) is livery_konnersport_livery25 (id 193), i.e.
// xt_konnersport_vehicle_customisation_2026. The game's own code then copies colours, finishes, decals and numbers.
// Every site is found by a unique byte pattern (call rel32 wildcarded) and left alone on any mismatch.
constexpr uint16_t KONNER_26 = 130;
constexpr uint32_t LIVERY_KONNER = 193;
constexpr size_t REC_LIVERY = 0x18;

using FillFn = void(__fastcall *)(void *, void *, void *);
using LookupFn = void *(__fastcall *)(void *, uint32_t);
FillFn fill_orig;
LookupFn lookup_orig;
thread_local uint8_t *cur_params;
extern bool entry_log_on;
uint32_t konner_key = 0xffffffff;  // found on first use
uint32_t menu_logged;

uint32_t find_konner_key(void *store)
{
    uint32_t best = 0xffffffff, last = 0xffffffff, n = 0, last_liv = 0;
    for (uint32_t i = 0; i < 256; i++) {
        auto *rec = static_cast<uint8_t *>(lookup_orig(store, i << 16));
        uint32_t liv = 0;
        if (!rec || !mem::read(uintptr_t(rec + REC_LIVERY), liv))
            continue;
        n++, last = i << 16, last_liv = liv;
        if (liv == LIVERY_KONNER || (liv >> 16) == LIVERY_KONNER)
            best = i << 16;
    }
    // our row is added after the 69 stock rows: if rec+0x18 is not the livery id, the last row is ours
    swofty::log("[extra-teams] team select car: %u vehicle_customisation rows; livery %u row key %08x, last row key %08x "
                "(livery field %u)%s",
                n, LIVERY_KONNER, best, last, last_liv, best == 0xffffffff ? "; using the last row" : "");
    return best != 0xffffffff ? best : last;
}

void *__fastcall lookup_wrap(void *store, uint32_t key)
{
    uint8_t *p = cur_params;
    uint32_t k0 = 0;
    if (!p || !mem::read(uintptr_t(p), k0))
        return lookup_orig(store, key);
    uint16_t team = uint16_t(k0 >> 16);
    if (team == KONNER_26) {
        if (konner_key == 0xffffffff)
            konner_key = find_konner_key(store);
        void *rec = konner_key != 0xffffffff ? lookup_orig(store, konner_key) : nullptr;
        if (menu_logged++ < 40)
            swofty::log("[extra-teams] team select car: params key %08x (team %u) -> Konnersport livery row key %08x "
                        "instead of the player's %08x: %s",
                        k0, team, konner_key, key, rec ? "swapped" : "row not found, player look kept");
        if (rec)
            return rec;
    } else if (menu_logged++ < 40)
        swofty::log("[extra-teams] team select car: params key %08x (team %u), player livery key %08x kept", k0, team, key);
    return lookup_orig(store, key);
}

void __fastcall fill_wrap(void *vm, void *id, void *params)
{
    entry_log_on = true;
    uint8_t *prev = cur_params;
    cur_params = static_cast<uint8_t *>(params);
    fill_orig(vm, id, params);
    cur_params = prev;
}

// 0.8.31: 0.8.30 log = the fill path ran once (params key 00e00000) and the focused car stayed grey, so the car the
// screen shows is dressed elsewhere: the per-car loop at 0x141bfafa0.. (edi = car id from the spawn list, kept in rdi)
// looks the livery up at 0x141bfbfe6 (player key, like the fill path) or, when the car's entry r14 (+0x152 key) has a
// descriptor, at 0x141bfd82d with that descriptor's key (+0x64). Both calls go through a stub that saves rdi/r14 first.
extern "C" {
uint64_t xt_rdi, xt_r14, xt_r13;
uint32_t xt_site;
void *__fastcall xt_loop_wrap(void *store, uint32_t key);
}
__attribute__((naked)) void xt_stub1()
{
    asm volatile("movq %rdi, xt_rdi(%rip)\n movq %r13, xt_r13(%rip)\n movq %r14, xt_r14(%rip)\n movl $1, xt_site(%rip)\n jmp xt_loop_wrap");
}
__attribute__((naked)) void xt_stub2()
{
    asm volatile("movq %rdi, xt_rdi(%rip)\n movq %r13, xt_r13(%rip)\n movq %r14, xt_r14(%rip)\n movl $2, xt_site(%rip)\n jmp xt_loop_wrap");
}
uint32_t loop_logged, vm_dumps;
bool entry_log_on;
uint64_t loop_seen[64];

} // namespace
extern "C" void *__fastcall xt_loop_wrap(void *store, uint32_t key)
{
    uint32_t site = xt_site, id = uint32_t(xt_rdi);
    uintptr_t ent = uintptr_t(xt_r14);
    void *rec = lookup_orig(store, key);
    // 0.8.32: 0.8.31 log = the K tile's car is built as the My Team car (id u16 488 = f1_custom_team_26) and dressed at
    // site 1 with the player's own livery key; stock teams never come here. So site 1 + My Team id -> Konnersport row.
    uint16_t tid = uint16_t(id >> 16);
    bool konner = tid == KONNER_26;
    entry_log_on = true;
    if (site == 1 && konner && vm_dumps < 30) {
        vm_dumps++;
        uintptr_t vm = uintptr_t(xt_r13);
        std::string hits;
        for (size_t o = 0; vm && o + 2 <= 0x2000; o += 2) {
            uint16_t v = 0;
            if (!mem::read(vm + o, v))
                break;
            if (v == KONNER_26 || v == 488) {
                char b[24];
                std::snprintf(b, sizeof b, " +0x%zx=%u", o, unsigned(v));
                hits += b;
            }
        }
        swofty::log("[extra-teams] team select loop: vm %p u16 130/488 at:%s", (void *)vm, hits.empty() ? " none" : hits.c_str());
    }
    void *use = rec;
    if (konner) {
        if (konner_key == 0xffffffff)
            konner_key = find_konner_key(store);
        if (void *k = konner_key != 0xffffffff ? lookup_orig(store, konner_key) : nullptr)
            use = k;
    }
    uint64_t sig = (uint64_t(site) << 62) ^ (uint64_t(id) << 32) ^ key;
    bool seen = false;
    for (uint32_t i = 0; i < 64 && i < loop_logged; i++)
        seen |= loop_seen[i] == sig;
    if ((!seen || konner) && loop_logged < 64) {
        loop_seen[loop_logged++] = sig;
        uint32_t liv = 0, e152 = 0, e164 = 0;
        if (rec)
            mem::read(uintptr_t(rec) + REC_LIVERY, liv);
        if (site == 2 && ent) {
            mem::read(ent + 0x152, e152);
            mem::read(ent + 0x164, e164);
        }
        swofty::log("[extra-teams] team select loop: site %u car id %08x (u16 %u) key %08x -> livery %u; entry +0x152 %08x "
                    "+0x164 %08x%s",
                    site, id, id >> 16, key, liv, e152, e164,
                    konner ? (use != rec ? " -> Konnersport row" : " -> Konnersport row NOT found") : "");
    }
    return use;
}
namespace {

struct Site {
    const char *what;
    std::vector<int> pat;  // -1 = any byte
    size_t call;           // offset of the E8 in the pattern
    const char *bind = nullptr;  // published Swofty site (#1774) whose address is pattern + call; nullptr = pattern only
};

std::vector<int> parse(const char *s)
{
    std::vector<int> v;
    for (const char *c = s; *c;) {
        while (*c == ' ')
            c++;
        if (!*c)
            break;
        if (c[0] == '?') {
            v.push_back(-1);
            c += 2;
        } else {
            v.push_back(int(std::strtoul(std::string(c, 2).c_str(), nullptr, 16)));
            c += 2;
        }
    }
    return v;
}

uint8_t *find_unique(const std::vector<int> &pat)
{
    auto *b = reinterpret_cast<uint8_t *>(GetModuleHandleW(nullptr));
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS64 *>(b + reinterpret_cast<IMAGE_DOS_HEADER *>(b)->e_lfanew);
    auto *sec = IMAGE_FIRST_SECTION(nt);
    uint8_t *hit = nullptr;
    int hits = 0;
    for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; s++) {
        if (!(sec[s].Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        uint8_t *lo = b + sec[s].VirtualAddress, *hi = lo + sec[s].Misc.VirtualSize;
        for (uint8_t *q = lo; q + pat.size() <= hi; q++) {
            size_t j = 0;
            while (j < pat.size() && (pat[j] < 0 || q[j] == pat[j]))
                j++;
            if (j == pat.size()) {
                hit = q;
                if (++hits > 1)
                    return nullptr;
            }
        }
    }
    return hits == 1 ? hit : nullptr;
}

// 1.0.2: a site Swofty publishes (bindings.json, resolved for the running build) wins over our own pattern; the pattern
// stays as the fallback while the #1774 sites wait for their agree row (not exported in 1.10.135-138). Either way the
// bytes at the site must be what we patch (E8 call, or the career mov), else nothing is patched.
uint8_t *locate(const Site &s, const uint8_t *expect = nullptr, size_t n = 0)
{
    static const uint8_t e8[] = {0xe8};
    if (!expect)
        expect = e8, n = 1;
    if (s.bind && swofty::api && swofty::api->resolve) {
        auto *a = reinterpret_cast<uint8_t *>(swofty::api->resolve(s.bind));
        if (a && std::memcmp(a, expect, n) == 0) {
            swofty::log("[extra-teams] %s: Swofty binding %s", s.what, s.bind);
            return a - s.call;
        }
        if (a)
            swofty::log("[extra-teams] %s: binding %s resolved but the bytes differ; using our pattern", s.what, s.bind);
    }
    uint8_t *q = find_unique(s.pat);
    if (q)
        swofty::log("[extra-teams] %s: own pattern%s", s.what, s.bind ? " (binding not published yet)" : "");
    return q;
}

uint8_t *near_block;
size_t near_used;

void *near_jump(uint8_t *from, void *to)
{
    if (!near_block) {
        for (uintptr_t a = (uintptr_t(from) & ~uintptr_t(0xffff)) - 0x10000; a > uintptr_t(from) - 0x70000000; a -= 0x10000) {
            near_block = static_cast<uint8_t *>(VirtualAlloc(reinterpret_cast<void *>(a), 0x1000, MEM_RESERVE | MEM_COMMIT,
                                                            PAGE_EXECUTE_READWRITE));
            if (near_block)
                break;
        }
        if (!near_block)
            return nullptr;
    }
    uint8_t *t = near_block + near_used;
    near_used += 16;
    // ff 25 00 00 00 00 <imm64>: jmp qword ptr [rip+0] (14 bytes, clobbers no registers)
    t[0] = 0xff, t[1] = 0x25, t[2] = 0, t[3] = 0, t[4] = 0, t[5] = 0;
    std::memcpy(t + 6, &to, 8);
    return t;
}

// Redirects the E8 call at the pattern's 'call' offset to 'to' (via a near jump); returns the old call target.
void *redirect(const Site &s, void *to)
{
    uint8_t *q = locate(s);
    if (!q) {
        swofty::log("[extra-teams] team select car: %s pattern not found once; not patched", s.what);
        return nullptr;
    }
    uint8_t *call = q + s.call;
    int32_t rel;
    std::memcpy(&rel, call + 1, 4);
    void *old = call + 5 + rel;
    auto *tramp = static_cast<uint8_t *>(near_jump(call, to));
    int64_t d = tramp ? int64_t(tramp - (call + 5)) : 0;
    if (!tramp || d != int32_t(d)) {
        swofty::log("[extra-teams] team select car: %s: no jump block within 2 GB; not patched", s.what);
        return nullptr;
    }
    DWORD prot;
    if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &prot))
        return nullptr;
    int32_t nrel = int32_t(d);
    std::memcpy(call + 1, &nrel, 4);
    VirtualProtect(call, 5, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    swofty::log("[extra-teams] team select car: %s patched at base+0x%llx (was -> base+0x%llx)", s.what,
                (unsigned long long)(uintptr_t(call) - uintptr_t(GetModuleHandleW(nullptr))),
                (unsigned long long)(uintptr_t(old) - uintptr_t(GetModuleHandleW(nullptr))));
    return old;
}

void arm_menu_livery()
{
    Site look{"livery lookup", parse("8B 94 24 C4 00 00 00 48 8B 8F 80 06 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 84"), 14,
              "site_Ui_FillSpawnDesc_VehicleCustomisationLookup"};
    Site fill1{"spawn path 1", parse("48 8D 54 24 5C 48 89 F1 49 89 F8 E8 ?? ?? ?? ?? 80 BE D0 0C 00 00 00 0F"), 11,
               "site_Ui_NoyearCustomMyTeam_FillSpawnDescCall"};
    Site fill2{"spawn path 2", parse("89 44 24 60 48 8D 54 24 60 48 89 F1 49 89 D8 E8 ?? ?? ?? ?? 80 BE D0 0C 00 00 00 0F"), 15,
               "site_Game_GrandPrixContinueVm_FillSpawnDescCall"};
    // check every site first so it is all or nothing
    uint8_t *ql = locate(look), *q1 = locate(fill1), *q2 = locate(fill2);
    if (!ql || !q1 || !q2) {
        swofty::log("[extra-teams] team select car: game code differs (lookup %d, spawn %d/%d found); livery swap off",
                    ql != nullptr, q1 != nullptr, q2 != nullptr);
        return;
    }
    auto target = [](uint8_t *q, size_t off) {
        int32_t rel;
        std::memcpy(&rel, q + off + 1, 4);
        return q + off + 5 + rel;
    };
    if (target(q1, fill1.call) != target(q2, fill2.call)) {
        swofty::log("[extra-teams] team select car: the two spawn calls reach different functions; livery swap off");
        return;
    }
    lookup_orig = reinterpret_cast<LookupFn>(target(ql, look.call));
    fill_orig = reinterpret_cast<FillFn>(target(q1, fill1.call));
    if (!redirect(look, reinterpret_cast<void *>(&lookup_wrap)))
        return;
    redirect(fill1, reinterpret_cast<void *>(&fill_wrap));
    redirect(fill2, reinterpret_cast<void *>(&fill_wrap));
    Site loop1{"car loop player-key lookup", parse("8B 94 24 84 07 00 00 49 8B 8D 80 06 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 84"), 14,
               "site_Vm_HomeSoloTeamSelect_PlayerLiveryLookup"};
    Site loop2{"car loop descriptor-key lookup",
               parse("25 00 00 FF FF 3D 00 00 FF 3F 0F 84 ?? ?? ?? ?? 49 8B 8D 80 06 00 00 E8 ?? ?? ?? ?? E9"), 23,
               "site_Vm_HomeSoloTeamSelect_EntrantLiveryLookup"};
    for (auto *s : {&loop1, &loop2}) {
        uint8_t *q = locate(*s);
        int32_t rel = 0;
        if (q)
            std::memcpy(&rel, q + s->call + 1, 4);
        if (!q || reinterpret_cast<void *>(q + s->call + 5 + rel) != reinterpret_cast<void *>(lookup_orig)) {
            swofty::log("[extra-teams] team select car: %s not found or calls another function; not patched", s->what);
            continue;
        }
        redirect(*s, reinterpret_cast<void *>(s == &loop1 ? &xt_stub1 : &xt_stub2));
    }
}

// 0.8.33: 0.8.32 = no hooked call fires when K is focused. Entry hook on the lookup itself (its first instruction is a
// 5-byte jmp into protected code): log every distinct (caller, key) once the team select has opened, to see whether the K
// car asks for a vehicle customisation at all, and from where.
LookupFn lookup_real;
void *volatile last_store;
uint32_t entry_logged;
uint64_t entry_seen[192];  // slack for racing threads
#if XT_YEAR == 2026
volatile bool session_log_on;
#endif

__attribute__((noinline)) void *__fastcall entry_wrap(void *store, uint32_t key)
{
    void *ret = __builtin_return_address(0);
    void *rec = lookup_real(store, key);
    if (store)
        last_store = store;
#if XT_YEAR == 2026
    if (session_log_on && entry_logged < 160) {  // 0.9.22: who asks for which look while a session loads
#else
    if (false && entry_log_on && entry_logged < 160) {
#endif
        uint64_t rva = uint64_t(uintptr_t(ret) - uintptr_t(GetModuleHandleW(nullptr)));
        uint64_t sig = (rva << 32) ^ key;
        bool seen = false;
        for (uint32_t i = 0; i < entry_logged; i++)
            seen |= entry_seen[i] == sig;
        if (!seen) {
            entry_seen[entry_logged++] = sig;
            uint32_t liv = 0;
            if (rec)
                mem::read(uintptr_t(rec) + REC_LIVERY, liv);
            swofty::log("[extra-teams] customisation lookup: caller base+0x%llx key %08x -> %s livery %u",
                        (unsigned long long)rva, key, rec ? "row" : "null", liv >> 16);
        }
    }
    return rec;
}

void arm_entry_log()
{
    if (!lookup_orig)
        return;
    auto *f = reinterpret_cast<uint8_t *>(lookup_orig);
    if (f[0] != 0xe9) {
        swofty::log("[extra-teams] customisation lookup: entry is not a jmp (%02x); entry log off", f[0]);
        return;
    }
    int32_t rel;
    std::memcpy(&rel, f + 1, 4);
    lookup_real = reinterpret_cast<LookupFn>(f + 5 + rel);
    auto *tramp = static_cast<uint8_t *>(near_jump(f, reinterpret_cast<void *>(&entry_wrap)));
    int64_t d = tramp ? int64_t(tramp - (f + 5)) : 0;
    DWORD prot;
    if (!tramp || d != int32_t(d) || !VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &prot)) {
        swofty::log("[extra-teams] customisation lookup: no jump block; entry log off");
        return;
    }
    int32_t nrel = int32_t(d);
    std::memcpy(f + 1, &nrel, 4);
    VirtualProtect(f, 5, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), f, 5);
    lookup_orig = lookup_real;  // our own wrappers call the real code directly
    swofty::log("[extra-teams] customisation lookup: entry log armed (real code at base+0x%llx)",
                (unsigned long long)(uintptr_t(lookup_real) - uintptr_t(GetModuleHandleW(nullptr))));
}

// 0.8.34 (menucar/SPAWN.md): the team select TILES view model (built by 0x141defc40) spawns every team's car once at
// screen open in 0x141df3080; its spec builder call 0x141df3987 -> 0x1428c1880(params, desc, override, 1, ...) passes an
// override struct with the livery flag off, so the K car (customisable myteam_ferrari_2026, bare paint grey) never gets
// a vehicle customisation (0x141c047f0 only runs in the My Team view model). After that call, for the K car's descriptor
// ([desc] = vehicle key, u16 219), write our row's livery/colours/finishes into the params block exactly as 0x141c047f0
// does for the My Team car (rec+0x18 -> +0x6790, rec+0x20 x16 -> +0x6798, rec+0x30/+0x34 -> +0x67a8/+0x67ac, +0x67b0 = 1).
constexpr uint16_t VEH_KONNER_26 = 219;  // myteam_ferrari_2026 stat id
using TileFn = uint64_t(__fastcall *)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
TileFn tile_orig;
uint32_t tile_logged;

} // namespace
extern "C" {
uint64_t xt_rsi;
uint64_t __fastcall xt_tile_wrap(uint64_t params, uint64_t desc, uint64_t ovr, uint64_t a4, uint64_t a5, uint64_t a6,
                                 uint64_t a7, uint64_t a8);
}
namespace {
__attribute__((naked)) void xt_tile_stub()
{
    asm volatile("movq %rsi, xt_rsi(%rip)\n jmp xt_tile_wrap");
}
} // namespace
extern "C" uint64_t __fastcall xt_tile_wrap(uint64_t params, uint64_t desc, uint64_t ovr, uint64_t a4, uint64_t a5,
                                            uint64_t a6, uint64_t a7, uint64_t a8)
{
    uintptr_t vm = uintptr_t(xt_rsi);
    uint64_t ret = tile_orig(params, desc, ovr, a4, a5, a6, a7, a8);
    uint32_t vkey = 0;
    if (!desc || !mem::read(uintptr_t(desc), vkey))
        return ret;
    bool k = uint16_t(vkey >> 16) == VEH_KONNER_26;
    const char *what = "stock look";
    uintptr_t store = 0;
    if (k) {
        what = "Konnersport row not found";
        if (vm && mem::read(vm + 0x298, store) && store && lookup_orig) {
            if (konner_key == 0xffffffff)
                konner_key = find_konner_key(reinterpret_cast<void *>(store));
            auto *rec = konner_key != 0xffffffff ? static_cast<uint8_t *>(lookup_orig(reinterpret_cast<void *>(store), konner_key))
                                                 : nullptr;
            uint8_t flag = 0;
            if (rec && mem::read(uintptr_t(rec) + 0x38, flag) && flag) {
                auto *pb = reinterpret_cast<uint8_t *>(params);
                std::memcpy(pb + 0x6790, rec + 0x18, 4);
                std::memcpy(pb + 0x6798, rec + 0x20, 16);
                std::memcpy(pb + 0x67a8, rec + 0x30, 4);
                std::memcpy(pb + 0x67ac, rec + 0x34, 4);
                pb[0x67b0] = 1;
                what = "Konnersport livery applied";
            } else if (rec)
                what = "Konnersport row has no livery flag (+0x38), left alone";
        } else
            what = "no customisation store at vm+0x298, left alone";
    }
    if (tile_logged++ < 40)
        swofty::log("[extra-teams] team select tile car: vehicle key %08x (u16 %u)%s%s", vkey, vkey >> 16, k ? " -> " : ", ",
                    what);
    return ret;
}
namespace {

void arm_tile_livery()
{
    Site tile{"tile car spec", parse("C6 44 24 20 01 48 8D 8C 24 90 69 00 00 4C 8D 44 24 48 41 B1 01 E8 ?? ?? ?? ?? 48 8B 8E B8 02 00 00"), 21};
    uint8_t *q = find_unique(tile.pat);
    if (!q) {
        swofty::log("[extra-teams] team select tile car: pattern not found once; tile livery off");
        return;
    }
    int32_t rel;
    std::memcpy(&rel, q + tile.call + 1, 4);
    auto *t = q + tile.call + 5 + rel;
    static const uint8_t pro[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x20};
    if (std::memcmp(t, pro, sizeof pro) || !lookup_orig) {
        swofty::log("[extra-teams] team select tile car: spec builder differs (or no lookup); tile livery off");
        return;
    }
    tile_orig = reinterpret_cast<TileFn>(t);
    redirect(tile, reinterpret_cast<void *>(&xt_tile_stub));
}

// 0.8.35: 0.8.34 = the tile site never ran. Hook the spec builder 0x1428c1880 at its entry instead (every caller): its
// prologue starts push r15/r14/r12 (6 bytes, position independent) -> copied to a trampoline. After it returns, a spec for
// vehicle u16 219 that got no livery from its caller (override flag r8+0x30 == 0 and params+0x67b0 still 0) gets our row's
// block, as 0x141c047f0 writes it. Logs each distinct (caller, vehicle key) so the K car's real spawn path shows up.
using SpecFn = uint64_t(__fastcall *)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
SpecFn spec_tramp;
uint32_t last_spec_vehicle;
uint32_t spec_logged;
uint64_t spec_seen[112];

__attribute__((noinline)) uint64_t __fastcall spec_wrap(uint64_t params, uint64_t desc, uint64_t ovr, uint64_t a4,
                                                        uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8)
{
    void *ret_addr = __builtin_return_address(0);
    uint64_t ret = spec_tramp(params, desc, ovr, a4, a5, a6, a7, a8);
    uint32_t vkey = 0;
    if (!desc || !mem::read(uintptr_t(desc), vkey))
        return ret;
    const char *what = "";
    if (uint16_t(vkey >> 16) == VEH_KONNER_26) {
        auto *pb = reinterpret_cast<uint8_t *>(params);
        uint8_t oflag = 0;
        if (ovr)
            mem::read(uintptr_t(ovr) + 0x30, oflag);
        void *store = last_store;
        if (oflag || pb[0x67b0])
            what = " -> caller gave a livery, left alone";
        else if (!store)
            what = " -> no customisation store seen yet, left alone";
        else {
            if (konner_key == 0xffffffff)
                konner_key = find_konner_key(store);
            auto *rec = konner_key != 0xffffffff ? static_cast<uint8_t *>(lookup_orig(store, konner_key)) : nullptr;
            uint8_t flag = 0;
            if (rec && mem::read(uintptr_t(rec) + 0x38, flag) && flag) {
                std::memcpy(pb + 0x6790, rec + 0x18, 4);
                std::memcpy(pb + 0x6798, rec + 0x20, 16);
                std::memcpy(pb + 0x67a8, rec + 0x30, 4);
                std::memcpy(pb + 0x67ac, rec + 0x34, 4);
                pb[0x67b0] = 1;
                what = " -> Konnersport livery applied";
            } else
                what = rec ? " -> Konnersport row has no livery flag (+0x38), left alone" : " -> Konnersport row not found";
        }
    }
    uint64_t rva = uint64_t(uintptr_t(ret_addr) - uintptr_t(GetModuleHandleW(nullptr)));
    uint64_t sig = (rva << 32) ^ vkey;
    bool seen = false;
    for (uint32_t i = 0; i < spec_logged && i < 96; i++)
        seen |= spec_seen[i] == sig;
    if (!seen && spec_logged < 96) {
        spec_seen[spec_logged++] = sig;
        swofty::log("[extra-teams] car spec: caller base+0x%llx vehicle key %08x (u16 %u)%s", (unsigned long long)rva, vkey,
                    vkey >> 16, what);
    } else if (*what && spec_logged < 96) {
        spec_logged++;
        swofty::log("[extra-teams] car spec: caller base+0x%llx vehicle %u%s", (unsigned long long)rva, vkey >> 16, what);
    }
    last_spec_vehicle = vkey >> 16;
    return ret;
}

// 0.8.36 diagnostic (menucar/BACKGROUND.md): the team select backdrop wordmark is a world model whose material context
// "Type" is set by 0x1428c1360(obj, "Type", value, ...) ("noyear-custom-myteam" = WORLD at 0x141c00834), and the backdrop
// colour by TeamColourModelComponent::setColoursFromTeamColours 0x142aa4170. Both log only: caller, strings, colours, and the
// last vehicle the spec builder made (219 = Konnersport car).
uint32_t ctx_logged, col_logged;
uint64_t ctx_seen[160], col_seen[96];

bool read_str(uint64_t p, char *out, size_t n)
{
    out[0] = 0;
    if (!p)
        return false;
    size_t i = 0;
    for (; i + 1 < n; i++) {
        char c;
        if (!mem::read(uintptr_t(p + i), c))
            return false;
        if (!c)
            break;
        if (c < 32 || c > 126)
            return false;
        out[i] = c;
    }
    out[i] = 0;
    return true;
}

using Fn6 = uint64_t(__fastcall *)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
Fn6 ctx_real, col_tramp;

__attribute__((noinline)) uint64_t __fastcall ctx_wrap(uint64_t obj, uint64_t name, uint64_t val, uint64_t a4, uint64_t a5,
                                                       uint64_t a6)
{
    void *ret_addr = __builtin_return_address(0);
    if (ctx_logged < 150) {
        char n[48], v[64];
        bool sn = read_str(name, n, sizeof n), sv = read_str(val, v, sizeof v);
        uint64_t rva = uint64_t(uintptr_t(ret_addr) - uintptr_t(GetModuleHandleW(nullptr)));
        uint64_t h = rva << 24;
        for (const char *c = v; sv && *c; c++)
            h = h * 131 + uint8_t(*c);
        bool seen = false;
        for (uint32_t i = 0; i < ctx_logged && i < 150; i++)
            seen |= ctx_seen[i] == h;
        if (!seen) {
            ctx_seen[ctx_logged++] = h;
            swofty::log("[extra-teams] context: caller base+0x%llx obj %llx %s = %s (r9 %llx, last car %u)",
                        (unsigned long long)rva, (unsigned long long)obj, sn ? n : "?", sv ? v : (val ? "<non-text>" : "<null>"),
                        (unsigned long long)a4, last_spec_vehicle);
        }
    }
    return ctx_real(obj, name, val, a4, a5, a6);
}

__attribute__((noinline)) uint64_t __fastcall col_wrap(uint64_t comp, uint64_t cols, uint64_t a3, uint64_t a4, uint64_t a5,
                                                       uint64_t a6)
{
    void *ret_addr = __builtin_return_address(0);
    if (col_logged < 90) {
        uint32_t c[8] = {};
        bool ok = cols;
        for (int i = 0; ok && i < 8; i++)
            ok = mem::read(uintptr_t(cols + 4 * i), c[i]);
        uint64_t rva = uint64_t(uintptr_t(ret_addr) - uintptr_t(GetModuleHandleW(nullptr)));
        uint64_t h = (rva << 32) ^ c[0] ^ (uint64_t(c[1]) << 13) ^ last_spec_vehicle;
        bool seen = false;
        for (uint32_t i = 0; i < col_logged && i < 90; i++)
            seen |= col_seen[i] == h;
        if (!seen) {
            col_seen[col_logged++] = h;
            swofty::log("[extra-teams] colours: caller base+0x%llx comp %llx cols %llx %s %08x %08x %08x %08x %08x %08x %08x %08x "
                        "(r8 %llx r9 %llx, last car %u)",
                        (unsigned long long)rva, (unsigned long long)comp, (unsigned long long)cols, ok ? "=" : "unreadable",
                        c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], (unsigned long long)a3, (unsigned long long)a4,
                        last_spec_vehicle);
        }
    }
    return col_tramp(comp, cols, a3, a4, a5, a6);
}

void arm_background_log()
{
    auto *base = reinterpret_cast<uint8_t *>(GetModuleHandleW(nullptr));
    // (a) context setter, found through the "noyear-custom-myteam" call site; its entry is a 5-byte jmp (as the lookup's)
    uint8_t *q = find_unique(parse("C6 44 24 28 00 C7 44 24 20 04 00 00 00 48 8D 15 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 45 31 C9 E8"));
    if (q) {
        int32_t rel;
        std::memcpy(&rel, q + 31, 4);
        auto *f = q + 35 + rel;
        if (f[0] == 0xe9) {
            std::memcpy(&rel, f + 1, 4);
            ctx_real = reinterpret_cast<Fn6>(f + 5 + rel);
            auto *stub = static_cast<uint8_t *>(near_jump(f, reinterpret_cast<void *>(&ctx_wrap)));
            int64_t d = stub ? int64_t(stub - (f + 5)) : 0;
            DWORD prot;
            if (stub && d == int32_t(d) && VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &prot)) {
                int32_t nrel = int32_t(d);
                std::memcpy(f + 1, &nrel, 4);
                VirtualProtect(f, 5, prot, &prot);
                FlushInstructionCache(GetCurrentProcess(), f, 5);
                swofty::log("[extra-teams] context: setter hooked at base+0x%llx", (unsigned long long)(f - base));
            } else
                swofty::log("[extra-teams] context: no jump block; context log off");
        } else
            swofty::log("[extra-teams] context: setter entry is not a jmp (%02x); context log off", f[0]);
    } else
        swofty::log("[extra-teams] context: call site not found; context log off");

    // (b) setColoursFromTeamColours: push rsi; push rdi; push rbx; sub rsp,0x90 (10 bytes) copied to a trampoline
    uint8_t *g = find_unique(parse("56 57 53 48 81 EC 90 00 00 00 C5 78 29 84 24 80 00 00 00 C5 F8 29 7C 24 70 C5 F8 29 74 24 60 "
                                   "48 89 D7 48 89 CE 80 3D"));
    if (!g) {
        swofty::log("[extra-teams] colours: setter not found; colour log off");
        return;
    }
    auto *tr = static_cast<uint8_t *>(VirtualAlloc(nullptr, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!tr)
        return;
    std::memcpy(tr, g, 10);
    tr[10] = 0xff, tr[11] = 0x25;
    std::memset(tr + 12, 0, 4);
    uint8_t *back = g + 10;
    std::memcpy(tr + 16, &back, 8);
    col_tramp = reinterpret_cast<Fn6>(tr);
    auto *stub = static_cast<uint8_t *>(near_jump(g, reinterpret_cast<void *>(&col_wrap)));
    int64_t d = stub ? int64_t(stub - (g + 5)) : 0;
    DWORD prot;
    if (!stub || d != int32_t(d) || !VirtualProtect(g, 10, PAGE_EXECUTE_READWRITE, &prot)) {
        swofty::log("[extra-teams] colours: no jump block; colour log off");
        return;
    }
    uint8_t jmp[10] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90};
    int32_t nrel = int32_t(d);
    std::memcpy(jmp + 1, &nrel, 4);
    std::memcpy(g, jmp, 10);
    VirtualProtect(g, 10, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), g, 10);
    swofty::log("[extra-teams] colours: setter hooked at base+0x%llx", (unsigned long long)(g - base));
}

void arm_spec_livery()
{
    Site tile{"tile car spec", parse("C6 44 24 20 01 48 8D 8C 24 90 69 00 00 4C 8D 44 24 48 41 B1 01 E8 ?? ?? ?? ?? 48 8B 8E B8 02 00 00"), 21};
    uint8_t *q = find_unique(tile.pat);
    if (!q || !lookup_orig) {
        swofty::log("[extra-teams] car spec: builder not found (or no lookup); spec livery off");
        return;
    }
    int32_t rel;
    std::memcpy(&rel, q + tile.call + 1, 4);
    auto *f = q + tile.call + 5 + rel;
    static const uint8_t pro[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x20};
    if (std::memcmp(f, pro, sizeof pro)) {
        swofty::log("[extra-teams] car spec: builder prologue differs; spec livery off");
        return;
    }
    auto *tr = static_cast<uint8_t *>(VirtualAlloc(nullptr, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!tr)
        return;
    std::memcpy(tr, f, 6);                    // push r15; push r14; push r12
    tr[6] = 0xff, tr[7] = 0x25;               // jmp [rip+0]
    std::memset(tr + 8, 0, 4);
    uint8_t *back = f + 6;
    std::memcpy(tr + 12, &back, 8);
    spec_tramp = reinterpret_cast<SpecFn>(tr);
    auto *stub = static_cast<uint8_t *>(near_jump(f, reinterpret_cast<void *>(&spec_wrap)));
    int64_t d = stub ? int64_t(stub - (f + 5)) : 0;
    DWORD prot;
    if (!stub || d != int32_t(d) || !VirtualProtect(f, 6, PAGE_EXECUTE_READWRITE, &prot)) {
        swofty::log("[extra-teams] car spec: no jump block; spec livery off");
        return;
    }
    uint8_t jmp[6] = {0xe9, 0, 0, 0, 0, 0x90};
    int32_t nrel = int32_t(d);
    std::memcpy(jmp + 1, &nrel, 4);
    std::memcpy(f, jmp, 6);
    VirtualProtect(f, 6, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), f, 6);
    swofty::log("[extra-teams] car spec: builder entry hooked at base+0x%llx",
                (unsigned long long)(uintptr_t(f) - uintptr_t(GetModuleHandleW(nullptr))));
}

#if XT_YEAR == 2026
// 1.0.5: Time Trial replaces the 26-car entrant list with a 17-car list where Konnersport has livery key 0x3fff0000
// (no livery set) before the next flow state lets livery_pass patch it. Hook the two Ent_Get_VehicleCustomisation
// callers that hold EntrantRecord* in rax (0x142a9bd05) and rdi (0x1416ce11f): for team 130 with key 0x3fffxxxx,
// return our Konnersport vehicle_customisation row directly.
uint32_t sess_logged;
} // namespace
extern "C" {
void *__fastcall xt_sess_lookup(void *store, uint32_t key, uintptr_t entrant);
}
namespace {
__attribute__((naked)) void xt_sess_stub_rax()
{
    asm volatile("movq %rax, %r8\n jmp xt_sess_lookup");
}
__attribute__((naked)) void xt_sess_stub_rdi()
{
    asm volatile("movq %rdi, %r8\n jmp xt_sess_lookup");
}

void arm_session_livery()
{
    if (!lookup_orig)
        return;
    Site s1{"session lookup (entrant rax)", parse("8B 78 5C 8B 50 64 48 8B 4E 30 E8 ?? ?? ?? ?? 48 85 C0 0F 84"), 10};
    Site s2{"session lookup (entrant rdi)", parse("40 84 ED 74 1C 8B 57 64 48 89 D9 E8 ?? ?? ?? ?? 48 85 C0 74 0C 80 78 38"), 11};
    redirect(s1, reinterpret_cast<void *>(&xt_sess_stub_rax));
    redirect(s2, reinterpret_cast<void *>(&xt_sess_stub_rdi));
}

// 0.9.22 (a): the driver career Team Select (0x14187a680) takes the focused car's look from a per-team list that has no
// Konnersport, so its rbx (customisation row) is null and the car stays bare. At "mov [rsp+20h],rbx" (0x14187b55b, just
// before the spec build; r14 = vehicle row, [r14] = vehicle key) a 5-byte jmp runs xt_career_row: vehicle u16 219 without
// a row -> our row. The volatile registers are dead there (the arguments are loaded right after).
uint32_t career_logged;
} // namespace
extern "C" {
__attribute__((used)) uint8_t *volatile xt_career_back;
void *__fastcall xt_career_row(void *row, uintptr_t vehicle);
}
namespace {
__attribute__((naked)) void xt_career_stub()
{
    asm volatile("subq $0x20, %rsp\n movq %rbx, %rcx\n movq %r14, %rdx\n call xt_career_row\n addq $0x20, %rsp\n"
                 " movq %rax, %rbx\n movq %rbx, 0x20(%rsp)\n jmpq *xt_career_back(%rip)");
}

void arm_career_livery()
{
    static const char *pat = "48 89 5C 24 20 48 C7 44 24 28 00 00 00 00 4C 8D BC 24 B0 D7 00 00 4C 89 F9 4C 89 F2 45 31 C0 "
                             "49 89 F1 E8";
    static const uint8_t mov[] = {0x48, 0x89, 0x5c, 0x24, 0x20};  // mov [rsp+20h], rbx
    uint8_t *q = locate(Site{"career team select car", parse(pat), 0, "site_Game_TeamSelectFocus_SpawnCustomisationRow"}, mov, sizeof mov);
    if (!q || !lookup_orig) {
        swofty::log("[extra-teams] career team select car: code not found (or no lookup); left alone");
        return;
    }
    xt_career_back = q + 5;
    auto *stub = static_cast<uint8_t *>(near_jump(q, reinterpret_cast<void *>(&xt_career_stub)));
    int64_t d = stub ? int64_t(stub - (q + 5)) : 0;
    DWORD prot;
    if (!stub || d != int32_t(d) || !VirtualProtect(q, 5, PAGE_EXECUTE_READWRITE, &prot)) {
        swofty::log("[extra-teams] career team select car: no jump block; left alone");
        return;
    }
    int32_t nrel = int32_t(d);
    q[0] = 0xe9;
    std::memcpy(q + 1, &nrel, 4);
    VirtualProtect(q, 5, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), q, 5);
    swofty::log("[extra-teams] career team select car: patched at base+0x%llx",
                (unsigned long long)(uintptr_t(q) - uintptr_t(GetModuleHandleW(nullptr))));
}

// 0.9.22 (b): in the career's track sessions the player's Konnersport car had the default World livery (Grand Prix is
// right). Every entrant of team 130 gets our row's key in EntrantRecord+0x64; the old key is logged. Its own (larger)
// limit: the career list holds 83 rows, which the My Team filter leaves alone on purpose.
constexpr size_t LIVERY_KEY = 0x64, DRIVER_STAT = 0x52, MAX_LIVERY_ROWS = 256;
uint32_t livery_logged;

void livery_pass(const char *state)
{
    if (!std::strcmp(state, "StateLoadSession"))
        session_log_on = true;
    uintptr_t slot = swofty::api ? swofty::api->resolve("g_Game_Manager") : 0, gm = 0, ctx = 0, holder = 0, mgr = 0,
              begin = 0, end = 0;
    if (!slot || !mem::read(slot, gm) || !gm || !mem::read(gm + GM_MODE_CONTEXT, ctx) || !ctx ||
        !mem::read(ctx + MODE_SETUP, holder) || !holder || !mem::read(holder + SETUP_MODES, mgr) || !mgr ||
        !mem::read(mgr + SESSION_BEGIN, begin) || !mem::read(mgr + SESSION_END, end))
        return;
    if (!begin || end <= begin || (end - begin) % RECORD || (end - begin) / RECORD > MAX_LIVERY_ROWS ||
        !mem::readable(begin, end - begin))
        return;
    size_t n = (end - begin) / RECORD;
    for (size_t i = 0; i < n; i++) {
        auto *r = reinterpret_cast<uint8_t *>(begin + i * RECORD);
        uint16_t team, driver;
        uint32_t key;
        std::memcpy(&team, r + TEAM, 2);
        if (team != KONNER_26)
            continue;
        std::memcpy(&driver, r + DRIVER_STAT, 2);
        std::memcpy(&key, r + LIVERY_KEY, 4);
        if (konner_key == 0xffffffff && last_store && lookup_orig)
            konner_key = find_konner_key(last_store);
        bool set = konner_key != 0xffffffff && key != konner_key;
        if (livery_logged < 60) {
            livery_logged++;
            swofty::log("[extra-teams] livery: %s %s, entrant %zu of %zu, driver stat %u, livery key %08x%s", state,
                        mode_name(holder).c_str(), i, n, driver, key,
                        set ? " -> Konnersport row" : konner_key == 0xffffffff ? " (row not known yet)" : " (already right)");
        }
        if (set)
            std::memcpy(r + LIVERY_KEY, &konner_key, 4);
    }
}
#endif

} // namespace

#if XT_YEAR == 2026
extern "C" {
void *__fastcall xt_sess_lookup(void *store, uint32_t key, uintptr_t entrant)
{
    uint16_t team = 0;
    uint32_t vkey = 0;
    bool have_ent = entrant && mem::read(entrant + TEAM, team) && mem::read(entrant + 0x5c, vkey);
    if (have_ent && team == KONNER_26 && (key >> 16) == 0x3fff) {
        if (konner_key == 0xffffffff && store && lookup_orig)
            konner_key = find_konner_key(store);
        if (konner_key != 0xffffffff && lookup_orig) {
            void *rec = lookup_orig(store, konner_key);
            if (sess_logged++ < 40)
                swofty::log("[extra-teams] session lookup: team %u veh %u key %08x -> Konnersport row %08x (%s)",
                            team, vkey >> 16, key, konner_key, rec ? "swapped" : "null");
            if (rec)
                return rec;
        }
    } else if (have_ent && (team == KONNER_26 || (vkey >> 16) == VEH_KONNER_26 || (key >> 16) == 0x3fff) &&
               sess_logged++ < 40) {
        swofty::log("[extra-teams] session lookup: team %u veh %u key %08x (kept)", team, vkey >> 16, key);
    }
    return lookup_orig ? lookup_orig(store, key) : nullptr;
}
void *__fastcall xt_career_row(void *row, uintptr_t vehicle)
{
    uint32_t vkey = 0;
    if (!vehicle || !mem::read(vehicle, vkey) || uint16_t(vkey >> 16) != VEH_KONNER_26)
        return row;
    void *store = last_store, *use = row;
    if (store && konner_key == 0xffffffff)
        konner_key = find_konner_key(store);
    if (store && konner_key != 0xffffffff)
        if (void *k = lookup_orig(store, konner_key))
            use = k;
    if (career_logged++ < 12)
        swofty::log("[extra-teams] career team select car: vehicle key %08x row %p -> %p%s", vkey, row, use,
                    use && use != row ? " (Konnersport livery)" : "");
    return use;
}
}
#endif

SWOFTY_ON_LOAD
{
#if XT_YEAR == 2026
    arm_menu_livery();
    arm_entry_log();    // not only a log: sets last_store + lookup_orig, which spec_wrap needs
    arm_spec_livery();
    arm_career_livery();
    arm_session_livery();
#elif !defined(XT_YEAR)
    arm_menu_livery();
    arm_entry_log();
    arm_spec_livery();
    arm_background_log();
#endif
    auto r = swofty::events::subscribe(SWOFTY_EVENT_FLOW_STATE, on_flow);
    swofty::log("[extra-teams] My Team filter (" XT_TAG ") %s", r == swofty::events::Result::ok
                                                       ? "armed: with My Team in a Grand Prix the story team stays out"
                                                       : "NOT armed: flow.state subscribe failed");
}

SWOFTY_ADDON()
