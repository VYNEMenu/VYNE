NativeFn g_fittedOrig = nullptr;
struct ScFrame { unsigned at; unsigned long long prog, args, loc; };
int ScFrames(ScFrame* out, int most, unsigned long long* thr, unsigned script = 0x08D17348u) {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8) || fr < fb) continue;
        int n = 0;
        for (; fr >= fb && n < most; fr -= 56, ++n) {
            unsigned long long q[4] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 32) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h != script || q[0] < code) { if (!n) break; out[n] = {}; continue; }
            out[n] = {static_cast<unsigned>(q[0] - code), q[1], q[2], q[3]};
        }
        if (n) { *thr = t; return n; }
    }
    return 0;
}
void ForAsk(const std::uint64_t* a) {
    g_forSkip = 0, g_forOnly = 0;
    if (!a || !a[4] || !ForVisit()) return;
    const unsigned slot = static_cast<unsigned>(a[2]);
    const int tab = ForTabOf(slot);
    if (tab < 0 && slot != kMaxSlot) return;
    ScFrame f[5] = {};
    unsigned long long thr = 0;
    const int n = ScFrames(f, 5, &thr);
    int at = -1;
    for (int i = 0; i + 1 < n && at < 0; ++i) if (f[i].at >= 0x54AC76u && f[i].at <= 0x54AD41u) at = i + 1;
    if (at < 0) return;
    const auto mine = [&](unsigned id) { return tab >= 0 ? (id >> 16) == (wardtabs::kForList >> 16) && static_cast<int>(id >> 8 & 0xFFu) == tab : (id & 0xFFFFFF00u) == (wardtabs::kMechList | 0xFF00u); };
    const unsigned pc = f[at].at;
    const auto in = [&](unsigned lo, unsigned hi) { return pc >= lo && pc <= hi; };
    if (in(0x99F01Du, 0x99F64Bu)) g_forSkip = 1;
    else if (in(0x8CA581u, 0x8CAD9Du) || in(0x939AC5u, 0x939CFFu) || in(0x89E474u, 0x89E9A4u)) {
        unsigned e[2] = {};
        if (vicat::SnapRead(e, f[at].args + 8, 8)) { if (mine(e[0])) g_forOnly = e[0]; else if (e[0] == slot && e[1] == 5u) g_forSkip = 1; }
    } else if (in(0x936047u, 0x9371F1u)) {
        unsigned w[192] = {};
        bool own = false;
        if (vicat::SnapRead(w, f[at].loc, sizeof(w))) for (int i = 0; i < 96 && !g_forOnly; ++i) { if (w[i * 2 + 1] != 5u) continue; if (mine(w[i * 2])) g_forOnly = w[i * 2]; else own |= w[i * 2] == slot; }
        if (!g_forOnly && own) g_forSkip = 1;
    }
    if (g_forSkip) g_forOwn.fetch_add(1);
    else if (g_forOnly) g_forMine.fetch_add(1);
}
struct MechOld { unsigned car, slot, part; };
std::vector<MechOld> g_mechOld;
bool g_mechOldRead = false;
std::string MechOldFile() { const std::string r = wardhook::saveRoot ? wardhook::saveRoot() : std::string(); return r.empty() ? r : r + "carparts.txt"; }
void MechOldLoad() {
    if (g_mechOldRead) return;
    g_mechOldRead = true;
    const std::string p = MechOldFile();
    FILE* f = p.empty() ? nullptr : std::fopen(p.c_str(), "rb");
    if (!f) return;
    MechOld o{};
    while (g_mechOld.size() < 4000 && std::fscanf(f, "%x %x %x", &o.car, &o.slot, &o.part) == 3) g_mechOld.push_back(o);
    std::fclose(f);
}
void MechOldKeep(unsigned car, unsigned slot, unsigned part) {
    MechOldLoad();
    bool had = false;
    for (MechOld& o : g_mechOld) if (o.car == car && o.slot == slot) o.part = part, had = true;
    if (!had) g_mechOld.push_back({car, slot, part});
    const std::string p = MechOldFile();
    if (FILE* f = p.empty() ? nullptr : std::fopen(p.c_str(), "wb")) { for (const MechOld& o : g_mechOld) std::fprintf(f, "%08X %08X %08X\n", o.car, o.slot, o.part); std::fclose(f); }
}
const wardtabs::ForPart* ForPartOf(unsigned id, int* tab) {
    static const std::unordered_map<unsigned, int> at = [] { std::unordered_map<unsigned, int> m; for (int t = 0; t < kForTabsN; ++t) for (int i = wardtabs::kForTabs[t].first; i < wardtabs::kForTabs[t].first + wardtabs::kForTabs[t].n; ++i) m.emplace(wardtabs::kForParts[i].id, i << 8 | t); return m; }();
    const auto it = at.find(id);
    if (it == at.end()) {
        static const wardtabs::ForPart gun{0xF412FAF2u, 0, 0, 0};
        static const int gunTab = [] { for (int i = 0; i < kForTabsN; ++i) if (wardtabs::kForTabs[i].slot == 0xF77D2A3Eu) return i; return -1; }();
        if (id != gun.id || gunTab < 0) return nullptr;
        if (tab) *tab = gunTab;
        return &gun;
    }
    if (tab) *tab = it->second & 0xFF;
    return &wardtabs::kForParts[it->second >> 8];
}
bool MechOwnSeh(unsigned ent, unsigned slot, unsigned* out, int most, int* n) {
    __try {
        struct { unsigned cap, count; unsigned* data; } l{};
        reinterpret_cast<void (__fastcall*)(unsigned, unsigned, void*)>(g_mechSizeBase + 0x03817190u)(ent, slot, &l);
        *n = 0;
        for (unsigned i = 0; l.data && i < l.count && *n < most; ++i) out[(*n)++] = l.data[i];
        if (l.data) reinterpret_cast<void (__fastcall*)(void*)>(g_mechSizeBase + 0x04D9C130u)(l.data);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *n = 0; return false; }
}
bool MechForeign(unsigned ent, unsigned part, int* tab) {
    int t = 0;
    if (!ForPartOf(part, &t)) return false;
    static thread_local unsigned own[2048];
    int n = 0;
    MechOwnSeh(ent, wardtabs::kForTabs[t].slot, own, 2048, &n);
    if (tab) *tab = t;
    return std::find(own, own + n, part) == own + n;
}
bool MechSwapSeh(unsigned long long* ref, unsigned off, unsigned on) {
    __try {
        if (off && off != on) g_mechDropOrig(ref, off);
        if (on) g_mechAddOrig(ref, on);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
struct MechPair { unsigned part, slot; };
std::vector<MechPair> g_kept;
unsigned g_keptEnt = 0, g_keptVisit = ~0u;
std::atomic<unsigned> g_keptSeen{0};
unsigned MechCurSeh(unsigned ent, unsigned slot) {
    unsigned cur = 0;
    __try { reinterpret_cast<unsigned* (__fastcall*)(unsigned*, unsigned, unsigned)>(g_mechSizeBase + 0x01244DC0u)(&cur, ent, slot); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return cur;
}
bool MechSlotIdsSeh(unsigned ent, unsigned* out, int most, int* n) {
    __try {
        struct { unsigned cap, count; unsigned* data; } l{};
        g_mechSlotsOrig(ent, reinterpret_cast<MechSlotArr*>(&l));
        for (unsigned i = 0; l.data && i < l.count && *n < most; ++i) out[(*n)++] = l.data[i];
        if (l.data) reinterpret_cast<void (__fastcall*)(void*)>(g_mechSizeBase + 0x04D9C130u)(l.data);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
std::atomic<unsigned long long> g_sweepUntil{0}, g_pressAt{0};
unsigned MechKeptAt(unsigned slot) { for (const MechPair& k : g_kept) if (k.slot == slot) return k.part; return 0; }
void MechKeepSet(unsigned slot, unsigned part) {
    g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [&](const MechPair& k) { return k.slot == slot; }), g_kept.end());
    if (part) g_kept.push_back({part, slot});
    g_keptSeen.fetch_add(1);
    g_pressAt.store(GetTickCount64());
}
bool MechPartSeh(unsigned ent, unsigned off, unsigned on) {
    __try {
        auto* c = reinterpret_cast<void* (__fastcall*)(unsigned)>(g_mechSizeBase + 0x04E68150u)(ent);
        if (!c) return false;
        if (off) reinterpret_cast<void (__fastcall*)(void*, unsigned, unsigned char)>(g_mechSizeBase + 0x03D1E200u)(c, off, 0);
        if (on) reinterpret_cast<void (__fastcall*)(void*, unsigned)>(g_mechSizeBase + 0x03D1E490u)(c, on);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
struct MechShade { unsigned slot, part; unsigned long long at; int tries; };
std::mutex g_shadeMu;
std::vector<MechShade> g_shade;
std::vector<MechPair> g_offNow;
std::atomic<unsigned long long> g_rereadAt{0};
struct MechWith { unsigned ent, slot, part; };
std::vector<MechWith> g_with;
bool MechForeignFast(unsigned ent, unsigned part);
void MechKeepRead(unsigned ent, bool once);
bool MechLooks() {
    const unsigned ent = g_mechEnt.load(std::memory_order_relaxed);
    return ent && ForVisit() && wardhook::menuUp.load(std::memory_order_relaxed) && g_keptEnt == ent && g_keptVisit == wardhook::mechVisit.load() && !g_kept.empty();
}
bool MechIsKept(unsigned part) { return std::any_of(g_kept.begin(), g_kept.end(), [&](const MechPair& k) { return k.part == part; }); }
MechShade* ShadeOf(unsigned slot) { for (MechShade& s : g_shade) if (s.slot == slot) return &s; return nullptr; }
void ShadeSet(unsigned slot, unsigned part) {
    if (!slot) return;
    std::lock_guard<std::mutex> l(g_shadeMu);
    if (MechShade* s = ShadeOf(slot)) s->part = part, s->at = GetTickCount64(), s->tries = 0;
    else g_shade.push_back({slot, part, GetTickCount64(), 0});
}
bool ShadeGet(unsigned slot, unsigned* part) {
    std::lock_guard<std::mutex> l(g_shadeMu);
    const MechShade* s = ShadeOf(slot);
    if (s) *part = s->part;
    return s != nullptr;
}
void ForLookDrop(unsigned part) {
    if (!part || !MechLooks()) return;
    if (const unsigned long long t = g_rereadAt.load(); t && GetTickCount64() >= t) g_rereadAt.store(0), MechKeepRead(g_keptEnt, false);
    const unsigned slot = MechPartSlotSeh(part);
    if (!slot || slot == kMaxSlot) return;
    const bool other = MechForeignFast(g_keptEnt, part);
    std::lock_guard<std::mutex> l(g_shadeMu);
    if (MechShade* s = ShadeOf(slot)) { if (s->part == part) s->part = 0, s->at = GetTickCount64(), s->tries = 0; return; }
    if (other) g_shade.push_back({slot, 0, GetTickCount64(), 0});
    else if (MechIsKept(part) && std::none_of(g_offNow.begin(), g_offNow.end(), [&](const MechPair& o) { return o.part == part; })) g_offNow.push_back({part, slot});
}
void ForLookAdd(unsigned item) {
    if (!item || !MechLooks() || MechIsMax(item)) return;
    const unsigned slot = MechPartSlotSeh(item);
    if (!slot || slot == kMaxSlot) return;
    const unsigned kept = MechKeptAt(slot);
    const bool other = MechForeignFast(g_keptEnt, item) || (kept && MechForeignFast(g_keptEnt, kept));
    std::lock_guard<std::mutex> l(g_shadeMu);
    g_offNow.erase(std::remove_if(g_offNow.begin(), g_offNow.end(), [&](const MechPair& o) { return o.slot == slot; }), g_offNow.end());
    if (MechShade* s = ShadeOf(slot)) s->part = item, s->at = GetTickCount64(), s->tries = 0;
    else if (other) g_shade.push_back({slot, item, GetTickCount64(), 0});
}
bool ForGunLook(unsigned part, unsigned* back, bool on) {
    static std::atomic<unsigned> lost{0};
    static std::atomic<unsigned long long> lostAt{0};
    *back = 0;
    if (!part || MechIsMax(part) || !MechLooks()) return false;
    const unsigned slot = MechPartSlotSeh(part);
    const int tab = slot ? ForTabOf(slot) : -1;
    if (tab < 0 || wardtabs::kForTabs[tab].group != 5) return false;
    const unsigned kept = MechKeptAt(slot);
    if (part == kept || !MechForeignFast(g_keptEnt, part)) {
        if (part == kept) lost.store(on ? 0 : part), lostAt.store(GetTickCount64());
        return false;
    }
    ShadeSet(slot, kept);
    if (on && kept && lost.load() == kept && GetTickCount64() - lostAt.load() < 200) *back = kept, lost.store(0);
    return true;
}
bool MechRealSeh(unsigned ent, unsigned slot, unsigned* out, int most, int* n) {
    __try {
        *n = 0;
        const auto* c = reinterpret_cast<const unsigned char* (__fastcall*)(unsigned)>(g_mechSizeBase + 0x04E68150u)(ent);
        if (!c) return false;
        const unsigned count = *reinterpret_cast<const unsigned*>(c + 0x304);
        const auto* const* recs = *reinterpret_cast<const unsigned char* const* const*>(c + 0x308);
        if (count > 1024 || (count && !recs)) return false;
        for (unsigned i = 0; i < count && *n < most; ++i) {
            const unsigned char* r = recs[i];
            const auto* in = r ? *reinterpret_cast<const unsigned char* const*>(r + 0x10) : nullptr;
            if (in && *reinterpret_cast<const unsigned*>(in + 0xC) == slot) out[(*n)++] = *reinterpret_cast<const unsigned*>(r + 0x20);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *n = 0; return false; }
}
void MechMend(unsigned ent) {
    static int said = 0;
    std::lock_guard<std::mutex> l(g_shadeMu);
    const unsigned long long now = GetTickCount64();
    for (MechShade& s : g_shade) {
        if (now - s.at < 300) continue;
        unsigned on[16];
        int n = 0, extra = 0;
        if (!MechRealSeh(ent, s.slot, on, 16, &n)) continue;
        bool there = !s.part;
        for (int i = 0; i < n; ++i) if (on[i] == s.part) there = true; else ++extra;
        if (there && !extra) { s.tries = 0; continue; }
        if (!extra && s.tries >= 20) continue;
        s.at = now, ++s.tries;
        for (int i = 0; i < n; ++i) if (on[i] != s.part) MechPartSeh(ent, on[i], 0);
        if (!there) MechPartSeh(ent, 0, s.part);
        if (said < 80 && (extra || s.tries > 3)) {
            ++said;
            char b[150];
            std::snprintf(b, sizeof(b), "trainer: mechanic: place %08X should have %08X: %d other(s) taken off (first %08X)%s", s.slot, s.part, extra, n ? on[0] : 0, there ? "" : ", put on again");
            shvi::api()->log(b);
        }
    }
}
void MechSweep(bool shop) {
    static bool was = false;
    static unsigned long long next = 0;
    const unsigned long long now = GetTickCount64();
    if (was && !shop) {
        g_sweepUntil.store(now + 10000), g_mechLook.store(0), g_rereadAt.store(0);
        std::vector<MechShade> all;
        { std::lock_guard<std::mutex> l(g_shadeMu); all = g_shade, g_offNow.clear(); }
        for (const MechShade& s : all) {
            const unsigned mine = MechKeptAt(s.slot);
            if (s.part != mine && ((s.part && MechForeign(g_keptEnt, s.part, nullptr)) || (mine && MechForeign(g_keptEnt, mine, nullptr)))) ShadeSet(s.slot, mine);
        }
    }
    was = shop;
    const unsigned ent = g_keptEnt;
    if (!ent || !g_mechSizeBase || now < next) return;
    next = now + 100;
    if (!shop && now >= g_sweepUntil.load()) { std::lock_guard<std::mutex> l(g_shadeMu); g_shade.clear(); return; }
    if (shop && (g_mechEnt.load(std::memory_order_relaxed) != ent || g_keptVisit != wardhook::mechVisit.load())) return;
    MechMend(ent);
    }
void (__fastcall* g_listOrig)(void*, unsigned long long*) = nullptr;
int ListFix(unsigned* ids, int n, int most, const MechShade* s, int ns) {
    int k = 0;
    for (int i = 0; i < n; ++i) {
        const unsigned slot = MechPartSlotSeh(ids[i]);
        bool mine = false;
        for (int j = 0; j < ns; ++j) mine |= s[j].slot == slot;
        if (!mine) ids[k++] = ids[i];
    }
    for (int j = 0; j < ns; ++j) if (s[j].part && k < most) ids[k++] = s[j].part;
    return k;
}
int ListSeh(void* ref, unsigned long long* cell, const MechShade* s, int ns) {
    static thread_local unsigned ids[1100];
    __try {
        const auto* e = reinterpret_cast<const unsigned char* (__fastcall*)(void*)>(g_mechSizeBase + 0x00D35050u)(ref);
        if (!e || *reinterpret_cast<const unsigned*>(e + 0x9C) != g_keptEnt || !*cell) return 0;
        auto* arr = reinterpret_cast<unsigned char*>(*cell);
        const unsigned n = *reinterpret_cast<unsigned*>(arr + 8), cap = *reinterpret_cast<unsigned*>(arr + 0xC);
        if (n > cap || n > 1024 || *reinterpret_cast<unsigned*>(arr + 0x10) != 4) return -1;
        std::memcpy(ids, arr + 0x28, 4ull * n);
        const int k = ListFix(ids, static_cast<int>(n), 1100, s, ns);
        if (static_cast<unsigned>(k) > cap) {
            arr = reinterpret_cast<unsigned char* (__fastcall*)(unsigned, unsigned, void*)>(g_mechSizeBase + 0x00AEB590u)(0, static_cast<unsigned>(k) + 8, *reinterpret_cast<void**>(arr + 0x20));
            if (!arr) return -1;
            std::memcpy(arr + 0x28, ids, 4ull * k);
            *reinterpret_cast<int*>(arr + 8) = k;
            reinterpret_cast<void (__fastcall*)(unsigned long long*, void*)>(g_mechSizeBase + 0x014A2360u)(cell, arr);
            return 1;
        }
        std::memcpy(arr + 0x28, ids, 4ull * k);
        *reinterpret_cast<int*>(arr + 8) = k;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void __fastcall ListDetour(void* ref, unsigned long long* cell) {
    g_listOrig(ref, cell);
    if (!cell || !MechLooks()) return;
    MechShade s[64];
    int ns = 0;
    { std::lock_guard<std::mutex> l(g_shadeMu); for (const MechShade& x : g_shade) if (ns < 64) s[ns++] = x; }
    if (!ns) return;
    static std::atomic<int> bad{0};
    if (ListSeh(ref, cell, s, ns) < 0 && bad.fetch_add(1) < 3) shvi::api()->log("trainer: mechanic: the shop's list could not be made right");
}
void MechKeepRead(unsigned ent, bool once) {
    const unsigned visit = wardhook::mechVisit.load();
    if (once && g_keptVisit != visit) g_mechGone.store(0);
    if (!ent || !g_mechSlotsOrig || (once && g_keptEnt == ent && g_keptVisit == visit)) return;
    static unsigned slots[1200];
    int n = 0;
    MechSlotIdsSeh(ent, slots, 1100, &n);
    for (int t = 0; t < kForTabsN; ++t) if (std::find(slots, slots + n, wardtabs::kForTabs[t].slot) == slots + n) slots[n++] = wardtabs::kForTabs[t].slot;
    const bool same = g_keptEnt == ent && (!once || GetTickCount64() < g_sweepUntil.load());
    const std::vector<MechPair> old = same ? g_kept : std::vector<MechPair>{};
    if (!same) { std::lock_guard<std::mutex> l(g_shadeMu); g_shade.clear(), g_offNow.clear(); }
    const bool had = !old.empty();
    g_kept.clear(), g_keptEnt = ent, g_keptVisit = visit, g_keptSeen.fetch_add(1);
    for (int i = 0; i < n; ++i) {
        unsigned p = MechCurSeh(ent, slots[i]), before = 0;
        for (const MechPair& k : old) if (k.slot == slots[i]) before = k.part;
        ShadeGet(slots[i], &p);
        if (had && p != before && p && MechForeign(ent, p, nullptr)) p = before;
        if (p) g_kept.push_back({p, slots[i]});
    }
    for (int t = 0; t < kForTabsN; ++t) if (std::any_of(g_kept.begin(), g_kept.end(), [&](const MechPair& k) { return k.slot == wardtabs::kForTabs[t].slot; })) mechplace::SetBare(ent, wardtabs::kForTabs[t].slot, false);
    int other = 0;
    for (const MechPair& k : g_kept) other += ForPartOf(k.part, nullptr) != nullptr && MechForeign(ent, k.part, nullptr);
    if (!once) return;
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: mechanic press: the car has %zu parts, %d of them from other cars", g_kept.size(), other);
    shvi::api()->log(b);
}
int MechPairs(unsigned long long list, MechPair* out, int most) {
    unsigned long long arr = 0;
    unsigned n = 0, cap = 0, step = 0;
    if (!vicat::Plausible(list) || !vicat::QuietRead(&arr, list + 8, 8) || !vicat::Plausible(arr) || !vicat::QuietRead(&n, list + 0x10, 4) || !vicat::QuietRead(&cap, arr + 8, 4) || !vicat::QuietRead(&step, arr + 0x10, 4)) return -1;
    if (n > 1024 || n > cap || step < 8 || step > 64) return -1;
    int k = 0;
    for (unsigned i = 0; i < n && k < most; ++i) if (vicat::QuietRead(&out[k], arr + 0x28 + static_cast<unsigned long long>(step) * i, 8)) ++k;
    return k;
}
struct MechArm { int btn; unsigned part, slot; bool roof; };
constexpr MechArm kMechArms[] = {{1, 0x7D49571Eu, 0x9A9019BCu, true}, {2, 0xF412FAF2u, 0xF77D2A3Eu, true}, {3, 0xC2B52987u, 0xC057654Au, true}, {4, 0xF41B5611u, 0xAE14C0C5u, false}, {5, 0xEBCB1699u, 0x9A9019BCu, false}, {6, 0x42DEF39Bu, 0x9A9019BCu, false}};
int MechArmSwap(unsigned ent, int btn) {
    if (!g_mechSizeBase || !ent || wardhook::menuUp.load()) return -1;
    const unsigned car = ForCarSeh(ent);
    bool bike = false;
    if (!car || !mechplace::CarKnown(car, &bike) || bike) return -2;
    { std::lock_guard<std::mutex> l(g_shadeMu); g_shade.clear(), g_offNow.clear(); }
    g_sweepUntil.store(0);
    MechOldLoad();
    const auto has = [&](const MechArm& m) { unsigned on[16]; int n = 0; return MechRealSeh(ent, m.slot, on, 16, &n) && std::find(on, on + n, m.part) != on + n; };
    const auto old = [&](unsigned slot) { for (const MechOld& o : g_mechOld) if (o.car == car && o.slot == slot && o.part && !MechForeign(ent, o.part, nullptr)) return o.part; return 0u; };
    bool ok = true;
    const auto off = [&](const MechArm& m, bool back) { ok = MechPartSeh(ent, m.part, back ? old(m.slot) : 0) && ok; };
    if (btn == 8) { for (const MechArm& m : kMechArms) if (has(m)) off(m, true); return ok ? 0 : -1; }
    const MechArm* arm = nullptr;
    for (const MechArm& m : kMechArms) if (m.btn == btn) arm = &m;
    if (!arm) return -1;
    if (has(*arm)) { off(*arm, true); return ok ? 0 : -1; }
    for (const MechArm& m : kMechArms) if (&m != arm && (m.slot == arm->slot || (m.roof && arm->roof)) && has(m)) off(m, m.slot != arm->slot);
    unsigned on[16];
    int n = 0;
    if (MechRealSeh(ent, arm->slot, on, 16, &n)) for (int i = 0; i < n; ++i) if (std::none_of(std::begin(kMechArms), std::end(kMechArms), [&](const MechArm& m) { return m.part == on[i]; })) {
        if (!MechForeign(ent, on[i], nullptr)) MechOldKeep(car, arm->slot, on[i]);
        MechPartSeh(ent, on[i], 0);
    }
    if (!MechPartSeh(ent, 0, arm->part)) return -1;
    mechplace::SetBare(ent, arm->slot, false);
    return 1;
}
constexpr int kBtnGunsOff = 8, kBtnRemove = 14;
bool GsCodeOk(unsigned char* base, unsigned long long size);
unsigned long long GsNew(unsigned char* base, unsigned long long type);
bool MechStep(unsigned char* base, unsigned long long thr, unsigned long long prog, unsigned at, unsigned argc, const std::uint64_t* in) {
    unsigned long long frame = 0, top = 0;
    unsigned depth = 0;
    unsigned char state = 0, now = 0;
    if (!vicat::SnapRead(&frame, thr + 0x48, 8) || !vicat::SnapRead(&top, thr + 0x90, 8) || !vicat::SnapRead(&depth, thr + 0x60, 4) || !vicat::SnapRead(&state, thr + 0x10, 1)) return false;
    WardRef ref{at, 0, prog};
    std::uint64_t a[4] = {}, ret[8] = {};
    std::copy(in, in + argc, a);
    const bool ok = WardSehN(base, thr, &ref, argc, a, ret) == 1 && vicat::SnapRead(&now, thr + 0x10, 1) && now == 2;
    if (!ok) vicat::SnapWrite(thr + 0x48, &frame, 8), vicat::SnapWrite(thr + 0x90, &top, 8), vicat::SnapWrite(thr + 0x60, &depth, 4);
    vicat::SnapWrite(thr + 0x10, &state, 1);
    return ok;
}
bool MechCanGo(unsigned slot) {
    static constexpr unsigned kMore[] = {kMaxSlot, 0xEE6777A4u, 0x9BBFB64Cu, 0xC56221ACu, 0x32B9A4E1u, 0x87C4912Bu, 0x232D2B5Fu, 0x7029E21Bu, 0x00137DC6u, 0xBA841972u, 0xC8027E7Eu, 0x4F76BD87u, 0x8D0CF489u, 0x0796D948u, 0xBE7E6E4Du, 0x41842DC9u, 0xAC89920Du,
        0x139A5752u, 0xF3A7176Cu, 0x3F347673u, 0xA8C0C98Eu, 0x805D8F10u, 0xD318B641u, 0x6E5E9918u, 0xBE7EF588u, 0xA0E3AB7Fu, 0xD3933991u, 0xF55A8915u, 0x22C10B34u, 0x18729F39u, 0x4D2E23EAu, 0xC62A212Au, 0x55D7632Du, 0xEF9F3DC2u};
    for (int i = 0; i < kForTabsN; ++i) if (wardtabs::kForTabs[i].slot == slot) return true;
    return std::find(std::begin(kMore), std::end(kMore), slot) != std::end(kMore);
}
constexpr unsigned kRemoveWord = 0x69E7F78Fu;
constexpr unsigned kApplyWord = 0x8DBB04D1u;
std::atomic<unsigned> g_rmKey{0};
NativeFn g_tellOrig = nullptr;
bool MechRmSlot(unsigned part, unsigned slot) {
    if (MechForeign(g_keptEnt, part, nullptr) || slot == kMaxSlot) return true;
    for (const auto& k : wardtabs::kForTabs) if (k.slot == slot) return k.group <= 3 && slot != 0x3F7F3587u;
    return false;
}
unsigned MechTileOn(unsigned key) {
    if (!key || g_keptEnt != g_mechEnt.load(std::memory_order_relaxed)) return 0;
    if (const MechSynId* m = MechSynGet(key)) {
        if (MechBtnOf(m->part) >= 0) return 0;
        for (const MechPair& k : g_kept) if (k.part == m->part) return MechRmSlot(k.part, k.slot) ? k.part : 0;
        return 0;
    }
    static std::mutex mu;
    static unsigned seen = ~0u;
    static std::unordered_map<unsigned, unsigned> on;
    std::lock_guard<std::mutex> l(mu);
    if (const unsigned now = g_keptSeen.load(); seen != now) {
        seen = now, on.clear();
        for (const MechPair& k : g_kept) {
            unsigned cat = 0;
            int v = 0;
            if (k.part && MechCatSeh(g_mechSizeBase, k.part, &cat, &v) == 1 && cat && MechRmSlot(k.part, k.slot)) on.emplace(cat, k.part);
        }
    }
    const auto it = on.find(key);
    return it == on.end() ? 0 : it->second;
}
bool MechBtnIsOn(int btn) {
    for (const MechArm& m : kMechArms) if (m.btn == btn) return std::any_of(g_kept.begin(), g_kept.end(), [&](const MechPair& k) { return k.part == m.part; });
    return btn > 0 && btn < kBtnKind && wardtabs::kMechBtns[btn].on && (wardhook::mechBtnOn.load() >> btn & 1u);
}
unsigned MechTileWord(unsigned key) {
    if (!key) return 0;
    if (MechTileOn(key)) return kRemoveWord;
    const MechSynId* m = MechSynGet(key);
    if (!m) return 0;
    const int btn = MechBtnOf(m->part);
    if (btn >= 0) return MechBtnIsOn(btn) ? kRemoveWord : kApplyWord;
    return MechForeignFast(g_mechEnt.load(std::memory_order_relaxed), m->part) ? kApplyWord : 0;
}
bool MechRmShow(unsigned char* base, const ScFrame& fr, unsigned long long thr, bool page, unsigned word) {
    const auto at = [&](unsigned off) { unsigned long long p = 0, v = 0; return vicat::SnapRead(&p, fr.args, 8) && vicat::Plausible(p) && vicat::SnapRead(&v, p + off, 8) && vicat::Plausible(v) ? v : 0ull; };
    struct Do { unsigned at; std::uint64_t with; };
    const Do kShow[] = {{0x29B4F7u, 1}, {0x29B5ABu, 1}, {0x29B65Fu, word}};
    bool ok = true;
    for (const Do& d : kShow) {
        const std::uint64_t a[2] = {at(0x38), d.with};
        if (ok) ok = a[0] && MechStep(base, thr, fr.prog, d.at, 2, a);
    }
    unsigned long long panel = page ? 0 : at(8);
    if (const unsigned long long v = page ? at(0x38) : 0; v) vicat::SnapRead(&panel, v + 0xF8, 8);
    const unsigned char none = 0;
    unsigned char is = 0;
    if (ok && vicat::Plausible(panel) && vicat::SnapRead(&is, panel + 0x58, 1) && is == 1 && g_tellOrig && vicat::SnapWrite(panel + 0x58, &none, 1)) {
        alignas(16) std::uint64_t a[8] = {panel + 0x58}, r[8] = {};
        struct { void* args; void* ret; int n; int pad[13]; } c{a, r, 1, {}};
        g_tellOrig(&c);
    }
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 120) {
        char b[110];
        std::snprintf(b, sizeof(b), "trainer: mechanic main button: %s %s", !ok ? "a step failed," : word == kRemoveWord ? "Remove" : "Apply", page ? "after the press" : "on the marked tile");
        shvi::api()->log(b);
    }
    return ok;
}
int MechPress(const ScFrame& fr, unsigned long long thr, std::uint64_t* c1) {
    std::uint64_t a[3] = {};
    if (!vicat::SnapRead(a, fr.args, sizeof(a)) || !vicat::Plausible(a[0])) return 0;
    const unsigned long long scr = a[0];
    unsigned long long veh[2] = {}, both[2] = {};
    if (!vicat::SnapRead(veh, scr + 0xA8, 16) || !vicat::SnapRead(both, scr + 0x98, 16)) return 0;
    static thread_local MechPair lay[256];
    const unsigned ent = g_mechEnt.load(std::memory_order_relaxed);
    if (g_keptEnt != ent) return 0;
    const std::vector<MechPair> have = g_kept;
    const int nh = static_cast<int>(have.size());
    unsigned part = 0;
    int btn = -1, nLay = 0;
    unsigned cells[64] = {};
    for (int two = 0; two < 2; ++two) for (unsigned i = 0; i < 8; ++i) {
        unsigned long long w[2] = {};
        unsigned nl = 0;
        if (!vicat::Plausible(both[two]) || !vicat::SnapRead(&nl, both[two] + 8, 4) || i >= nl || !vicat::SnapRead(w, both[two] + 0x28 + 16ull * i, 16)) break;
        for (unsigned long long o : w) {
            const int k = MechPairs(o, lay, 256);
            if (two) continue;
            for (int j = 0; j < k; ++j) {
                if (nLay < 32) cells[nLay * 2] = lay[j].part, cells[nLay * 2 + 1] = lay[j].slot, ++nLay;
                const int b = MechBtnOf(lay[j].part);
                if (b >= 0) btn = b;
                else if (!part && MechForeign(ent, lay[j].part, nullptr)) part = lay[j].part;
            }
        }
    }
    unsigned row[2] = {};
    vicat::SnapRead(row, fr.loc + 8, 8);
    const unsigned taken = row[1] == 5u ? MechTileOn(row[0]) : 0;
    if (taken && MechForeign(ent, taken, nullptr)) part = taken, btn = -1;
    if (btn < 0 && !part && row[0]) {
        if (const MechSynId* m = MechSynGet(row[0])) { btn = MechBtnOf(m->part); if (btn < 0 && MechForeign(ent, m->part, nullptr)) part = m->part; }
        else for (int i = 0; i < nh && !part; ++i) {
            unsigned cat = 0;
            int v = 0;
            if (ForPartOf(have[i].part, nullptr) && MechCatSeh(g_mechSizeBase, have[i].part, &cat, &v) == 1 && cat == row[0] && MechForeign(ent, have[i].part, nullptr)) part = have[i].part;
        }
    }
    unsigned own = 0, ownSlot = 0;
    bool ownOn = false;
    if (taken && part != taken) part = 0, btn = -1, own = taken, ownSlot = MechPartSlotSeh(taken), ownOn = true;
    else if (btn < 0 && !part && row[0]) {
        const auto tile = [&](unsigned p) { unsigned cat = 0; int v = 0; return MechCatSeh(g_mechSizeBase, p, &cat, &v) == 1 && cat == row[0]; };
        const unsigned gone = g_mechGone.load();
        if (gone && !MechForeign(ent, gone, nullptr) && tile(gone)) own = gone, ownSlot = MechPartSlotSeh(gone);
        for (int i = 0; i < nh && !own; ++i) if (MechCanGo(have[i].slot) && ((nLay == 1 && cells[0] == have[i].part) || tile(have[i].part))) own = have[i].part, ownSlot = have[i].slot, ownOn = true;
        for (int i = 0; i < nLay && own; ++i) if (cells[i * 2 + 1] == ownSlot && cells[i * 2] != own) own = 0;
        if (own && !MechCanGo(ownSlot)) own = 0;
    }
    {
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 60) {
            std::string s = "trainer: mechanic press: " + std::to_string(nh) + " parts kept, chosen:";
            char t[120];
            for (int i = 0; i < nLay && i < 8; ++i) std::snprintf(t, sizeof(t), " %08X/%08X", cells[i * 2], cells[i * 2 + 1]), s += t;
            std::snprintf(t, sizeof(t), " (tile %08X/%d, button %d, part %08X, own %08X%s)", row[0], static_cast<int>(row[1]), btn, part, own, ownOn ? " on" : ""), s += t;
            shvi::api()->log(s.c_str());
        }
    }
    if (btn < 0 && !part && !own) return 0;
    if (nh <= 0) return 0;
    const unsigned car = ForCarSeh(ent);
    const auto at = [&](unsigned slot) { for (int i = 0; i < nh; ++i) if (have[i].slot == slot) return have[i].part; return 0u; };
    const auto on = [&](unsigned p) { for (int i = 0; i < nh; ++i) if (have[i].part == p) return true; return false; };
    int put = 0, off = 0;
    const auto fit = [&](unsigned p, unsigned slot) {
        const unsigned was = at(slot);
        g_mechGone.store(0);
        if (was != p && !(was && MechForeign(ent, was, nullptr))) MechOldKeep(car, slot, was);
        if (MechSwapSeh(veh, was, p)) ++put, MechKeepSet(slot, p), ShadeSet(slot, p), MechLook(p), mechplace::SetBare(ent, slot, false);
        std::vector<MechPair> gone;
        { std::lock_guard<std::mutex> l(g_shadeMu); gone.swap(g_offNow); }
        for (const MechPair& s : gone) {
            if (s.slot == slot || MechKeptAt(s.slot) != s.part) continue;
            MechKeepSet(s.slot, 0), ShadeSet(s.slot, 0), g_with.push_back({ent, slot, s.part});
        }
    };
    const auto take = [&](unsigned p, unsigned slot) {
        unsigned back = 0;
        bool known = false;
        MechOldLoad();
        for (const MechOld& o : g_mechOld) if (o.car == car && o.slot == slot) back = o.part, known = true;
        if (!known || (back && MechForeign(ent, back, nullptr))) {
            static thread_local unsigned own[64];
            int n = 0;
            MechOwnSeh(ent, slot, own, 64, &n);
            back = n ? own[0] : 0;
        }
        if (MechSwapSeh(veh, p, back)) ++off, MechKeepSet(slot, back), ShadeSet(slot, back), MechLook(back), g_mechBack.store(back), g_mechGone.store(p);
        for (std::size_t i = 0; i < g_with.size();) {
            const MechWith w = g_with[i];
            if (w.ent != ent || w.slot != slot) { ++i; continue; }
            if (back && MechSwapSeh(veh, 0, w.part)) MechKeepSet(MechPartSlotSeh(w.part), w.part), ShadeSet(MechPartSlotSeh(w.part), w.part);
            g_with.erase(g_with.begin() + static_cast<std::ptrdiff_t>(i));
        }
    };
    char said[90] = {};
    bool page = true;
    if (own) {
        if (ownOn) { if (MechSwapSeh(veh, own, 0)) off = 1, g_mechBack.store(0), g_mechGone.store(own), MechKeepSet(ownSlot, 0), ShadeSet(ownSlot, 0), MechLook(0); }
        else { g_mechGone.store(0); if (MechSwapSeh(veh, at(ownSlot), own)) put = 1, MechKeepSet(ownSlot, own), ShadeSet(ownSlot, own), MechLook(own); }
        std::snprintf(said, sizeof(said), "own part %s %08X", ownOn ? "taken off" : "put on", own);
    } else if (part) {
        int tab = 0;
        ForPartOf(part, &tab);
        const unsigned slot = wardtabs::kForTabs[tab].slot;
        if (on(part)) take(part, slot); else fit(part, slot);
        std::snprintf(said, sizeof(said), "%s %08X", on(part) ? "taken off" : "put on", part);
    } else if (btn >= kBtnKind) {
        const unsigned slot = wardtabs::kForTabs[btn - kBtnKind].slot, was = at(slot);
        const bool bare = mechplace::Bare(ent, slot);
        g_mechGone.store(0), g_mechBack.store(0);
        std::snprintf(said, sizeof(said), "%s", BtnWords(btn, bare));
        if (bare) {
            unsigned back = 0;
            MechOldLoad();
            for (const MechOld& o : g_mechOld) if (o.car == car && o.slot == slot) back = o.part;
            if (back && !MechForeign(ent, back, nullptr) && MechSwapSeh(veh, was, back)) MechKeepSet(slot, back), ShadeSet(slot, back);
            mechplace::SetBare(ent, slot, false), ++put;
        } else if (was && MechForeign(ent, was, nullptr)) take(was, slot), g_mechGone.store(0);
        else page = false;
    } else {
        std::snprintf(said, sizeof(said), "%s", wardtabs::kMechBtns[btn].off);
        const MechArm* arm = nullptr;
        for (const MechArm& m : kMechArms) if (m.btn == btn) arm = &m;
        if (arm) {
            if (on(arm->part)) take(arm->part, arm->slot);
            else {
                if (arm->roof) for (const MechArm& m : kMechArms) if (m.roof && &m != arm && m.slot != arm->slot && on(m.part)) take(m.part, m.slot);
                fit(arm->part, arm->slot);
            }
        } else if (btn >= kBtnPlate) wardhook::mechPlateAsk.store(btn - kBtnPlate + 1), page = false;
        else if (btn == kBtnGunsOff || btn >= kBtnRemove) {
            const int want = btn == kBtnGunsOff ? 5 : btn - kBtnRemove - 1;
            for (int i = 0; i < nh; ++i) {
                int tab = 0;
                if (!MechForeign(ent, have[i].part, &tab) || (want >= 0 && wardtabs::kForTabs[tab].group != want)) continue;
                take(have[i].part, have[i].slot);
            }
            g_mechGone.store(0);
            if (btn == kBtnRemove || want == 5) wardhook::mechBtnAsk.fetch_or(1u << kBtnGunsOff);
        } else if (btn == 0) {
            { std::lock_guard<std::mutex> l(g_shadeMu); std::erase_if(g_shade, [&](const MechShade& s) { return !s.part || !MechForeignFast(ent, s.part); }); }
            g_rereadAt.store(GetTickCount64() + 3000), wardhook::mechMaxOut.store(1), page = false;
        }
        else wardhook::mechBtnAsk.fetch_or(1u << btn), page = false;
    }
    int done = 0;
    unsigned word = MechTileWord(row[0]);
    if (btn > 0 && btn < kBtnKind && wardtabs::kMechBtns[btn].on && std::none_of(std::begin(kMechArms), std::end(kMechArms), [&](const MechArm& m) { return m.btn == btn; })) word = MechBtnIsOn(btn) ? kApplyWord : kRemoveWord;
    if (page || word) {
        std::uint64_t save[64] = {};
        unsigned long long size = 0;
        unsigned char* base = vicat::TitleBase(&size);
        if (base && c1 && GsCodeOk(base, size) && vicat::SnapRead(save, reinterpret_cast<unsigned long long>(c1), sizeof(save))) {
            t_wardBusy = true;
            const unsigned long long none = page ? GsNew(base, vicat::VmType(fr.prog, 0x920)) : 0;
            std::uint64_t k[2] = {0, none};
            if (none && vicat::SnapRead(k, fr.args, 8) && MechStep(base, thr, fr.prog, 0x934973u, 2, k)) {
                done = 1;
                if (vicat::SnapRead(k, fr.args, 8) && MechStep(base, thr, fr.prog, 0x9348B9u, 1, k)) done = 2;
                word = MechTileWord(row[0]);
                if (!word && (part || own)) word = kApplyWord;
            }
            g_rmKey.store(word);
            if (word && (!page || done == 2)) MechRmShow(base, fr, thr, true, word);
            t_wardBusy = false;
            vicat::SnapWrite(reinterpret_cast<unsigned long long>(c1), save, sizeof(save));
        }
    }
    char b[200];
    std::snprintf(b, sizeof(b), "trainer: mechanic press: %s: %d on, %d off, kept %d of 2", said, put, off, done);
    shvi::api()->log(b);
    return 1;
}
void MechTileMarked(void* ctx) {
    if (!wardhook::menuUp.load(std::memory_order_relaxed) || t_wardBusy || !ForVisit() || *reinterpret_cast<const int*>(static_cast<const unsigned char*>(ctx) + 0x10) < 0) return;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    const unsigned key = a ? static_cast<unsigned>(a[0]) : 0, on = MechTileWord(key);
    if (g_rmKey.load(std::memory_order_relaxed) == on) return;
    ScFrame f[1] = {};
    unsigned long long thr = 0;
    if (ScFrames(f, 1, &thr) == 1 && f[0].at >= 0x9385BBu && f[0].at <= 0x9385D4u) g_rmKey.store(on);
}
void TellDetour(void* ctx) {
    g_tellOrig(ctx);
    const unsigned word = g_rmKey.load(std::memory_order_relaxed);
    if (!word || t_wardBusy || !wardhook::menuUp.load(std::memory_order_relaxed) || !ForVisit()) return;
    ScFrame f[1] = {};
    unsigned long long thr = 0, size = 0;
    if (ScFrames(f, 1, &thr) != 1 || f[0].at < 0x6CFCE3u || f[0].at > 0x6CFCF3u) return;
    unsigned long long panel = 0, view = 0;
    unsigned says = 0;
    if (!vicat::SnapRead(&panel, f[0].args, 8) || !vicat::Plausible(panel) || !vicat::SnapRead(&view, panel + 0x38, 8) || !vicat::Plausible(view) || !vicat::SnapRead(&says, view + 0xB4, 4)) return;
    static constexpr unsigned kLeave[] = {0x30416F12u, 0x6DABC317u, 0x75F564CCu, 0x80BDBAECu, 0x847AFB8Au, 0xB840E53Du, 0xD7ED7F0Cu, 0xE5FC11CDu, 0xEC725676u, 0xEE2A6A67u, 0xF7B7206Au};
    if (std::find(std::begin(kLeave), std::end(kLeave), says) != std::end(kLeave)) return;
    static std::atomic<int> heard{0};
    if (says != word && heard.fetch_add(1) < 40) {
        char l[100];
        std::snprintf(l, sizeof(l), "trainer: mechanic main button: the game said %08X, now %08X", says, word);
        shvi::api()->log(l);
    }
    const auto a = reinterpret_cast<unsigned long long>(static_cast<void* const*>(ctx)[0]), r = reinterpret_cast<unsigned long long>(static_cast<void* const*>(ctx)[1]);
    std::uint64_t sa[64] = {}, sr[64] = {};
    unsigned char* base = vicat::TitleBase(&size);
    if (!base || !a || !vicat::SnapRead(sa, a, sizeof(sa)) || (r && !vicat::SnapRead(sr, r, sizeof(sr)))) return;
    t_wardBusy = true;
    MechRmShow(base, f[0], thr, false, word);
    t_wardBusy = false;
    if (r) vicat::SnapWrite(r, sr, sizeof(sr));
    vicat::SnapWrite(a, sa, sizeof(sa));
}
void FittedDetour(void* ctx) {
    g_fittedOrig(ctx);
    if (t_wardBusy || !ForVisit() || !wardhook::menuUp.load(std::memory_order_relaxed) || *reinterpret_cast<const int*>(static_cast<const unsigned char*>(ctx) + 0x10) < 0) return;
    ScFrame f[1] = {};
    unsigned long long thr = 0;
    if (ScFrames(f, 1, &thr) != 1 || f[0].at < 0x93D0D3u || f[0].at > 0x93D972u) return;
    auto* r = static_cast<std::uint64_t**>(ctx)[1];
    if (r && MechPress(f[0], thr, r)) r[0] = 0;
}
NativeFn g_linkedOrig = nullptr;
bool MechForeignFast(unsigned ent, unsigned part) {
    int t = 0;
    if (!ent || !ForPartOf(part, &t)) return false;
    static std::mutex mu;
    static unsigned of = 0, visit = ~0u;
    static std::unordered_map<int, std::vector<unsigned>> own;
    std::lock_guard<std::mutex> l(mu);
    if (of != ent || visit != wardhook::mechVisit.load()) own.clear(), of = ent, visit = wardhook::mechVisit.load();
    auto it = own.find(t);
    if (it == own.end()) {
        static unsigned got[2048];
        int n = 0;
        MechOwnSeh(ent, wardtabs::kForTabs[t].slot, got, 2048, &n);
        it = own.emplace(t, std::vector<unsigned>(got, got + n)).first;
    }
    return std::find(it->second.begin(), it->second.end(), part) == it->second.end();
}
bool MechNoSlot(unsigned ent, unsigned slot) {
    if (!ent || !slot) return false;
    static std::mutex mu;
    static unsigned of = 0, visit = ~0u;
    static std::unordered_map<unsigned, bool> none;
    std::lock_guard<std::mutex> l(mu);
    if (of != ent || visit != wardhook::mechVisit.load()) none.clear(), of = ent, visit = wardhook::mechVisit.load();
    const auto it = none.find(slot);
    if (it != none.end()) return it->second;
    unsigned got[4];
    int n = 0;
    const bool r = MechOwnSeh(ent, slot, got, 4, &n) && !n;
    none.emplace(slot, r);
    return r;
}
bool MechAlone(unsigned part) { return part && (MechIsMax(part) || MechForeignFast(g_mechEnt.load(std::memory_order_relaxed), part)); }
void LinkSaid(const char* what, unsigned part, unsigned n) {
    static std::atomic<int> told[2];
    const bool btn = MechIsMax(part);
    if (told[btn].fetch_add(1) >= 15) return;
    char b[170];
    std::snprintf(b, sizeof(b), "trainer: mechanic linked parts: %08X (%s): %s, %u", part, btn ? "a button" : MechAlone(part) ? "from another car" : "the car's own", what, n);
    shvi::api()->log(b);
}
void LinkedDetour(void* ctx) {
    unsigned part = 0;
    unsigned long long cell = 0;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    if (a && ForVisit()) part = static_cast<unsigned>(a[0]), cell = a[1];
    g_linkedOrig(ctx);
    auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    if (!part || !r || !(r[0] & 0xFF)) return;
    if (MechAlone(part)) { r[0] = 0, LinkSaid("on its own, nothing comes with it", part, 0); return; }
    const unsigned ent = g_mechEnt.load(std::memory_order_relaxed);
    unsigned long long arr = 0;
    unsigned n = 0, step = 0;
    if (!cell || !vicat::QuietRead(&arr, cell, 8) || !vicat::Plausible(arr) || !vicat::QuietRead(&n, arr + 8, 4) || !vicat::QuietRead(&step, arr + 0x10, 4) || step != 8 || !n || n > 64) return;
    unsigned w[64][2] = {};
    for (unsigned i = 0; i < n; ++i) if (!vicat::QuietRead(w[i], arr + 0x28 + 8ull * i, 8) || w[i][0] > 5) return;
    bool drop[64] = {};
    int keep = -1;
    unsigned out = 0;
    for (unsigned i = 0; i < n; ++i) {
        const unsigned k = w[i][0], what = w[i][1];
        drop[i] = what && ((k == 0 || k == 5) ? MechForeignFast(ent, what) : k == 3 && MechNoSlot(ent, what));
        if (drop[i]) ++out; else if (keep < 0) keep = static_cast<int>(i);
    }
    if (!out) return;
    if (keep < 0) r[0] = 0;
    else for (unsigned i = 0; i < n; ++i) if (drop[i]) vicat::SnapWrite(arr + 0x28 + 8ull * i, w[keep], 8);
    LinkSaid("left out", part, out);
}
void (*g_childOrig)(void*) = nullptr;
void ChildDetour(void* ctx) {
    unsigned part = 0;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    if (a && ForVisit()) part = static_cast<unsigned>(a[0]);
    g_childOrig(ctx);
    auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    if (part && r && (r[0] & 0xFF) && MechAlone(part)) r[0] = 0, LinkSaid("parts of a set stay off", part, 0);
}
void LinkedInstall(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kHead[20] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x35, 0x48, 0x8D, 0x3D, 0xFA, 0x00};
    static constexpr unsigned char kChild[20] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x35, 0x48, 0x8D, 0x3D, 0xAA, 0xE2};
    const bool ok = size > 0x04A84430u && !std::memcmp(base + 0x04A843D0u, kHead, sizeof(kHead)) && MH_CreateHook(base + 0x04A843D0u, reinterpret_cast<void*>(&LinkedDetour), reinterpret_cast<void**>(&g_linkedOrig)) == MH_OK && vyhook::On(base + 0x04A843D0u) == MH_OK;
    const bool ch = size > 0x04A86280u && !std::memcmp(base + 0x04A86220u, kChild, sizeof(kChild)) && MH_CreateHook(base + 0x04A86220u, reinterpret_cast<void*>(&ChildDetour), reinterpret_cast<void**>(&g_childOrig)) == MH_OK && vyhook::On(base + 0x04A86220u) == MH_OK;
    shvi::api()->log(ok && ch ? "trainer: mechanic linked parts: ok" : "trainer: mechanic linked parts: OFF, the game's code differs");
}
void FittedInstall(unsigned char* base, unsigned long long size) {
    wardhook::mechSweep = &MechSweep, wardhook::armSwap = &MechArmSwap;
    static constexpr unsigned char kHead[12] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x83, 0x79, 0x10, 0x00, 0x48};
    const bool ok = size > 0x04A86780u && !std::memcmp(base + 0x04A86720u, kHead, sizeof(kHead)) && MH_CreateHook(base + 0x04A86720u, reinterpret_cast<void*>(&FittedDetour), reinterpret_cast<void**>(&g_fittedOrig)) == MH_OK && vyhook::On(base + 0x04A86720u) == MH_OK;
    shvi::api()->log(ok ? "trainer: mechanic press: ok" : "trainer: mechanic press: OFF, the game's code differs");
    static constexpr unsigned char kTell[20] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x28, 0x48, 0x8D, 0x3D, 0x2A, 0x7B};
    static constexpr unsigned char kList[20] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49, 0x08, 0x48}, kEnt[20] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48, 0x89, 0xC6, 0x48, 0x8B}, kMake[20] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x85, 0xD2, 0x89, 0xCE, 0x0F, 0x44, 0xD1, 0x4C, 0x89, 0xC1, 0xE8, 0x4C, 0x8D, 0x6B, 0x04}, kGive[20] = {0x48, 0x89, 0x11, 0x48, 0x8B, 0x05, 0x0E, 0xBE, 0x72, 0x09, 0x48, 0x39, 0xD0, 0x77, 0x32, 0x48, 0x05, 0xFF, 0xFF, 0x1F};
    const bool li = ok && size > 0x04AB04C0u && !std::memcmp(base + 0x04AB04A0u, kList, sizeof(kList)) && !std::memcmp(base + 0x00D35050u, kEnt, sizeof(kEnt)) && !std::memcmp(base + 0x00AEB590u, kMake, sizeof(kMake)) && !std::memcmp(base + 0x014A2360u, kGive, sizeof(kGive)) &&
                    MH_CreateHook(base + 0x04AB04A0u, reinterpret_cast<void*>(&ListDetour), reinterpret_cast<void**>(&g_listOrig)) == MH_OK && vyhook::On(base + 0x04AB04A0u) == MH_OK;
    const bool rm = ok && !std::memcmp(base + 0x044CC9A0u + 5, kTell + 5, sizeof(kTell) - 5) && (base[0x044CC9A0u] == 0xE9 || !std::memcmp(base + 0x044CC9A0u, kTell, 5)) &&
                    MH_CreateHook(base + 0x044CC9A0u, reinterpret_cast<void*>(&TellDetour), reinterpret_cast<void**>(&g_tellOrig)) == MH_OK && vyhook::On(base + 0x044CC9A0u) == MH_OK;
    shvi::api()->log(li ? "trainer: mechanic list: ok" : "trainer: mechanic list: OFF, the game's code differs");
    shvi::api()->log(rm ? "trainer: mechanic remove button: ok" : "trainer: mechanic remove button: OFF, the game's code differs");
}
