struct MechSynId { unsigned part = 0, donor = 0; unsigned char row[104] = {}; };
std::atomic<const std::unordered_map<unsigned, unsigned>*> g_mechSynOf{nullptr};
std::atomic<const std::unordered_map<unsigned, const MechSynId*>*> g_mechSynIds{nullptr};
constexpr unsigned kMechSynDonor = 0xED96FA1Bu;
const MechSynId* MechSynGet(unsigned id) {
    if ((id >> 24) != 0x5Du) return nullptr;
    const auto* m = g_mechSynIds.load(std::memory_order_acquire);
    if (!m) return nullptr;
    const auto it = m->find(id);
    return it == m->end() ? nullptr : it->second;
}
unsigned MechDonor(unsigned id) { const MechSynId* s = MechSynGet(id); return s ? s->donor : id; }
unsigned MechRealPart(unsigned id) { const MechSynId* s = MechSynGet(id); return s ? s->part : id; }
const unsigned char* MechRowSeh(unsigned char* base, unsigned id) {
    __try {
        void* db = *reinterpret_cast<void**>(base + 0x0ABB75A0u);
        return db ? static_cast<const unsigned char*>(reinterpret_cast<void* (__fastcall*)(void*, unsigned)>(base + 0x00B1ED80u)(db, id)) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
unsigned char* MechCatBase();
const char* ForNameOf(unsigned part) {
    const auto* e = std::end(wardtabs::kForNames);
    const auto* i = std::lower_bound(std::begin(wardtabs::kForNames), e, part, [](const wardtabs::ForName& a, unsigned h) { return a.id < h; });
    if (i != e && i->id == part) return i->name;
    const auto* pe = std::end(wardtabs::kPlateLooks);
    const auto* p = std::lower_bound(std::begin(wardtabs::kPlateLooks), pe, part, [](const wardtabs::PlateLook& a, unsigned h) { return a.part < h; });
    return p != pe && p->part == part ? p->name : nullptr;
}
int MechSynAdd(unsigned char* base, const std::vector<unsigned>& parts, unsigned donor, const char* label, const std::unordered_map<unsigned, int>& place, bool plain = false) {
    static std::mutex mu;
    std::lock_guard<std::mutex> l(mu);
    const auto* oldOf = g_mechSynOf.load();
    const auto* oldIds = g_mechSynIds.load();
    std::vector<unsigned> fresh;
    for (unsigned p : parts) if (!oldOf || !oldOf->count(p)) fresh.push_back(p);
    if (fresh.empty()) return 0;
    const unsigned char* dr = MechRowSeh(base, donor);
    if (!dr) donor = kMechSynDonor, dr = MechRowSeh(base, donor);
    unsigned char row[104];
    if (!dr || !vicat::SnapRead(row, reinterpret_cast<unsigned long long>(dr) - 8, sizeof(row))) return 0;
    auto* of = oldOf ? new std::unordered_map<unsigned, unsigned>(*oldOf) : new std::unordered_map<unsigned, unsigned>();
    auto* ids = oldIds ? new std::unordered_map<unsigned, const MechSynId*>(*oldIds) : new std::unordered_map<unsigned, const MechSynId*>();
    std::vector<std::pair<unsigned, std::string>> names;
    int made = 0;
    for (unsigned p : fresh) {
        unsigned id = 0x5D000000u | (p & 0xFFFFFFu);
        for (int t = 0; t < 16 && (ids->count(id) || MechRowSeh(base, id)); ++t) id = 0x5D000000u | ((id + 1) & 0xFFFFFFu);
        if (ids->count(id) || MechRowSeh(base, id)) continue;
        auto* s = new MechSynId();
        s->part = p, s->donor = donor;
        std::memcpy(s->row, row, sizeof(row));
        for (int at : {0, 16}) { unsigned v; std::memcpy(&v, row + at, 4); if (v == donor) std::memcpy(s->row + at, &id, 4); }
        std::memcpy(s->row + 48, &p, 4);
        unsigned long long key;
        std::memcpy(&key, row + 40, 8);
        if (key) key = (static_cast<unsigned long long>(id) << 32) | (id * 0x9E3779B1u), std::memcpy(s->row + 40, &key, 8);
        of->emplace(p, id), ids->emplace(id, s), ++made;
        const auto pl = place.find(p);
        const char* own = plain ? nullptr : ForNameOf(p);
        names.emplace_back(id, own ? std::string(own) : plain ? std::string(label) : std::string(label) + " " + std::to_string(pl == place.end() ? made : pl->second));
    }
    wardtabs::MechNames(names, donor);
    g_mechSynIds.store(ids, std::memory_order_release);
    g_mechSynOf.store(of, std::memory_order_release);
    return made;
}
struct MechArr { unsigned cap, count; void** data; };
using MechListFn = void (__fastcall*)(unsigned ent, unsigned slot, const void* shops, MechArr* out);
MechListFn g_mechListOrig = nullptr;
#include "trainer_mechbike.inc"
const MechBikeList* MechBikeOf(unsigned slot) {
    for (const auto& b : kMechBike) if (b.slot == slot) return &b;
    return nullptr;
}
bool MechBikeSeh(unsigned char* base, unsigned ent) {
    const auto has = [&](unsigned slot) {
        struct { unsigned cap, count; unsigned* data; } l{};
        reinterpret_cast<void (__fastcall*)(unsigned, unsigned, void*)>(base + 0x03817190u)(ent, slot, &l);
        const bool any = l.data && l.count;
        if (l.data) reinterpret_cast<void (__fastcall*)(void*)>(base + 0x04D9C130u)(l.data);
        return any;
    };
    return has(0x90C4FF07u) && !has(0x22102152u);
}
std::atomic<unsigned> g_mechBikeSlots{0};
int MechUnsoldSeh(unsigned char* base, unsigned ent, unsigned slot, MechArr* out) {
    static thread_local void* add[2048];
    struct { unsigned cap, count; unsigned* data; } all{};
    const auto release = reinterpret_cast<void (__fastcall*)(void*)>(base + 0x04D9C130u);
    int n = 0;
    __try {
        reinterpret_cast<void (__fastcall*)(unsigned, unsigned, void*)>(base + 0x03817190u)(ent, slot, &all);
        const unsigned* ids = all.data;
        unsigned cnt = all.data ? all.count : 0;
        if (!cnt && !out->count) {
            const MechBikeList* bk = MechBikeOf(slot);
            if (bk && MechBikeSeh(base, ent)) ids = bk->parts, cnt = static_cast<unsigned>(bk->n), g_mechBikeSlots.fetch_add(1);
        }
        const void* tbl = *reinterpret_cast<void**>(base + 0x0AB83EB8u);
        for (unsigned i = 0; tbl && i < cnt && n < 2048; ++i) {
            auto* it = static_cast<unsigned char*>(reinterpret_cast<void* (__fastcall*)(const void*, unsigned)>(base + 0x01A1FCE0u)(tbl, ids[i]));
            if (!it || it[0x19] != 1) continue;
            bool have = false;
            for (unsigned k = 0; k < out->count && !have; ++k) have = out->data[k] == it;
            if (!have) add[n++] = it;
        }
        if (all.data) release(all.data);
        if (!n) return 0;
        const unsigned need = out->count + static_cast<unsigned>(n);
        if (need > out->cap || !out->data) {
            auto** d = reinterpret_cast<void** (__fastcall*)(unsigned, unsigned long long)>(base + 0x04D9C140u)(8, 8ull * need);
            if (!d) return 0;
            if (out->count) std::memcpy(d, out->data, 8ull * out->count);
            void** old = out->data;
            out->data = d, out->cap = need;
            if (old && old != reinterpret_cast<void**>(out + 1)) release(old);
        }
        std::memcpy(out->data + out->count, add, 8ull * static_cast<unsigned>(n));
        out->count = need;
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
std::atomic<unsigned> g_mechEnt{0};
struct MechSlotArr { unsigned cap, count; unsigned* data; };
void (__fastcall* g_mechSlotsOrig)(unsigned ent, MechSlotArr* out) = nullptr;
int MechSlotsSeh(unsigned char* base, unsigned ent, MechSlotArr* out) {
    __try {
        if (!MechBikeSeh(base, ent)) return 0;
        unsigned add[64], n = 0;
        for (const auto& b : kMechBike) {
            bool have = false;
            for (unsigned i = 0; i < out->count && !have; ++i) have = out->data[i] == b.slot;
            if (!have && n < 64) add[n++] = b.slot;
        }
        if (!n) return 0;
        const unsigned need = out->count + n;
        if (need > out->cap || !out->data) {
            auto* d = reinterpret_cast<unsigned* (__fastcall*)(unsigned, unsigned long long)>(base + 0x04D9C140u)(4, 4ull * need);
            if (!d) return 0;
            if (out->count) std::memcpy(d, out->data, 4ull * out->count);
            unsigned* old = out->data;
            out->data = d, out->cap = need;
            if (old) reinterpret_cast<void (__fastcall*)(void*)>(base + 0x04D9C130u)(old);
        }
        std::memcpy(out->data + out->count, add, 4ull * n);
        out->count = need;
        return static_cast<int>(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void ForSlots(unsigned ent, MechSlotArr* out);
void __fastcall MechSlotsHook(unsigned ent, MechSlotArr* out) {
    const auto from = reinterpret_cast<unsigned char*>(_ReturnAddress());
    g_mechSlotsOrig(ent, out);
    if (!out || !wardtabs::MechOpened() || from < g_mechSizeBase + 0x04AAFF30u || from > g_mechSizeBase + 0x04AB0098u) return;
    ForSlots(ent, out);
    const int n = MechSlotsSeh(g_mechSizeBase, ent, out);
    static std::atomic<int> told{0};
    if (n && told.fetch_add(1) < 10) {
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic bike: %d stance and wheel slots added to the bike's own %u", n, n > 0 ? out->count - n : out->count);
        shvi::api()->log(b);
    }
}
unsigned (__fastcall* g_mechCatOrig)(unsigned) = nullptr;
#include "trainer_mechmax.inc"
void MechAsked(unsigned slot);
#include "trainer_mechforeign.inc"
void __fastcall MechListHook(unsigned ent, unsigned slot, const void* shops, MechArr* out) {
    g_mechListOrig(ent, slot, shops, out);
    if (wardtabs::MechOpened()) g_mechEnt.store(ent, std::memory_order_relaxed);
    if (out && slot == kMaxSlot && !g_forSkip && ForVisit() && g_mechCatOrig) {
        MechMaxGather(ent, out);
        MechUnsoldSeh(g_mechSizeBase, ent, slot, out);
    }
    if (!out) return;
    if (!wardtabs::MechTabSlot(slot)) { ForGather(ent, slot, out); return; }
    const int n = MechUnsoldSeh(g_mechSizeBase, ent, slot, out);
    if (n > 0 && g_mechBikeSlots.load(std::memory_order_relaxed)) {
        static std::atomic<int> told{0};
        if (g_mechBikeSlots.exchange(0) && told.fetch_add(1) < 40) {
            char b[120];
            std::snprintf(b, sizeof(b), "trainer: mechanic bike: slot %08X: %d parts every car shares offered", slot, n);
            shvi::api()->log(b);
        }
    }
    if (n < 0) {
        static std::atomic<int> said{0};
        if (!said.exchange(1)) shvi::api()->log("trainer: mechanic sizes: the car's own list could not be read");
    }
    ForGather(ent, slot, out);
}
unsigned __fastcall MechCatHook(unsigned item) {
    const unsigned r = g_mechCatOrig(item);
    const auto* of = g_mechSynOf.load(std::memory_order_acquire);
    if (!of) return r;
    const auto it = of->find(item);
    return it == of->end() ? r : it->second;
}
unsigned (__fastcall* g_mechCostN)(unsigned) = nullptr;
void* (__fastcall* g_mechCostAt)(unsigned, int) = nullptr;
unsigned long long (__fastcall* g_mechCostAll)(unsigned, void*, unsigned) = nullptr;
bool ShopNoPrice(unsigned id) { return wardhook::shopScreen.load(std::memory_order_relaxed) && id != 0x8FFBF352u && wardtabs::ShopItem(id) && !g_mechCostN(id); }
unsigned ShopPriceOf(unsigned id) {
    if (ShopNoPrice(id)) return 0x8FFBF352u;
    const unsigned d = wardtabs::g_gsDonor.load(std::memory_order_relaxed);
    return d && id != d && wardtabs::GunShopItem(id) && !g_mechCostN(id) ? d : MechDonor(id);
}
unsigned __fastcall MechCostN(unsigned id) { return g_mechCostN(ShopPriceOf(id)); }
void* __fastcall MechCostAt(unsigned id, int i) { return g_mechCostAt(ShopPriceOf(id), i); }
unsigned long long __fastcall MechCostAll(unsigned id, void* out, unsigned f) { return g_mechCostAll(ShopPriceOf(id), out, f); }
unsigned long long (__fastcall* g_mechInfoOrig)(unsigned, unsigned char*, unsigned) = nullptr;
unsigned long long __fastcall MechInfoHook(unsigned id, unsigned char* out, unsigned f) {
    const MechSynId* s = MechSynGet(id);
    if (!s) return g_mechInfoOrig(id, out, f);
    const unsigned long long r = g_mechInfoOrig(s->donor, out, f);
    if ((r & 0xFF) && out) std::memcpy(out, &id, 4), std::memcpy(out + 0x10, s->row + 40, 8), std::memcpy(out + 0x18, s->row + 48, 8);
    return r;
}
void (__fastcall* g_mechAddOrig)(void*, unsigned) = nullptr;
void (__fastcall* g_mechDropOrig)(void*, unsigned) = nullptr;
void MechFitLog(const char* what, unsigned h) {
    static std::atomic<int> n{0};
    if (!wardhook::menuUp.load(std::memory_order_relaxed) || n.load(std::memory_order_relaxed) >= 6000 || n.fetch_add(1) >= 6000) return;
    char b[100];
    std::snprintf(b, sizeof(b), "trainer: mechanic fit: %s %08X", what, h);
    shvi::api()->log(b);
}
std::atomic<unsigned long long> g_mechRearFit{0};
struct MechSlotAsk { std::atomic<unsigned> slot{0}; std::atomic<unsigned long long> at{0}; };
MechSlotAsk g_mechAsk[8];
std::atomic<unsigned> g_mechAskN{0};
void MechAsked(unsigned slot) {
    if (wardhook::menuUp.load(std::memory_order_relaxed)) {
        static std::atomic<unsigned> n{0};
        const unsigned k = n.fetch_add(1);
        if (k < 12 || (k % 50 == 0 && k < 5000)) {
            char b[90];
            std::snprintf(b, sizeof(b), "trainer: mechanic list: parts of a slot asked %u times (now %08X)", k + 1, slot);
            shvi::api()->log(b);
        }
    }
    MechSlotAsk& a = g_mechAsk[g_mechAskN.fetch_add(1) & 7];
    a.slot.store(slot), a.at.store(GetTickCount64());
}
unsigned MechPartSlotSeh(unsigned part) {
    __try {
        const void* tbl = *reinterpret_cast<void**>(g_mechSizeBase + 0x0AB83EB8u);
        const auto* it = tbl ? static_cast<const unsigned char*>(reinterpret_cast<void* (__fastcall*)(const void*, unsigned)>(g_mechSizeBase + 0x01A1FCE0u)(tbl, part)) : nullptr;
        return it && it[0x19] == 1 ? *reinterpret_cast<const unsigned*>(*reinterpret_cast<const unsigned char* const*>(it + 0x10) + 0xC) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool MechRearTab(std::string& why) {
    const unsigned long long now = GetTickCount64();
    const bool fit = now - g_mechRearFit.load() < 120;
    unsigned seen[8] = {}, n = 0;
    bool rear = false;
    for (const MechSlotAsk& a : g_mechAsk) {
        const unsigned s = a.slot.load();
        if (!s || now - a.at.load() > 200) continue;
        bool had = false;
        for (unsigned i = 0; i < n; ++i) had |= seen[i] == s;
        if (had) continue;
        seen[n++] = s, rear |= wardtabs::MechRearSlot(s);
        char t[12];
        std::snprintf(t, sizeof(t), " %08X", s), why += t;
    }
    why += fit ? " (rear part tried on)" : "";
    return fit || (rear && n <= 3);
}
std::atomic<unsigned> g_mechGone{0}, g_mechBack{0};
std::atomic<unsigned> g_mechLook{0};
std::atomic<unsigned long long> g_mechLookAt{0};
void MechLook(unsigned item) { g_mechLook.store(item), g_mechLookAt.store(GetTickCount64()); }
void ForLookAdd(unsigned item);
void ForLookDrop(unsigned part);
bool ForGunLook(unsigned part, unsigned* back, bool on);
void __fastcall MechAddHook(void* veh, unsigned item) {
    if (const unsigned gone = g_mechGone.load(std::memory_order_relaxed); gone && wardhook::menuUp.load(std::memory_order_relaxed)) {
        if (item == gone) {
            const unsigned back = g_mechBack.load();
            MechFitLog("taken off, stays off", item);
            MechLook(back);
            if (back) ForLookAdd(back), g_mechAddOrig(veh, back);
            return;
        }
        if (MechPartSlotSeh(item) == MechPartSlotSeh(gone)) g_mechGone.store(0);
    }
    if (MechIsMax(item) && wardhook::menuUp.load(std::memory_order_relaxed)) {
        const unsigned was = GetTickCount64() - g_maxDropAt.load() < 200 ? g_maxDropped.load() : 0;
        g_maxInstead.store(was);
        MechFitLog("max out button looked at, plate stays", was);
        if (const int b = MechBtnOf(item); b >= kBtnPlate && b < kBtnKind) wardhook::plateLookAt.store(GetTickCount64());
        MechLook(was);
        if (was) g_mechAddOrig(veh, was);
        return;
    }
    if (unsigned back = 0; ForGunLook(item, &back, true)) {
        MechFitLog("gun part only looked at, not put on", item);
        MechLook(0);
        if (back) g_mechAddOrig(veh, back);
        return;
    }
    MechFitLog("put on part", item);
    if (wardhook::menuUp.load(std::memory_order_relaxed) && wardtabs::MechRearSlot(MechPartSlotSeh(item))) g_mechRearFit.store(GetTickCount64());
    MechLook(item);
    ForLookAdd(item);
    g_mechAddOrig(veh, item);
}
void __fastcall MechDropHook(void* veh, unsigned slot) {
    if (MechIsMax(slot) && wardhook::menuUp.load(std::memory_order_relaxed)) {
        slot = g_maxInstead.load();
        if (!slot) return;
    }
    if (MechPartSlotSeh(slot) == kMaxSlot) g_maxDropped.store(slot), g_maxDropAt.store(GetTickCount64());
    if (unsigned back = 0; ForGunLook(slot, &back, false)) return;
    if (g_mechLook.load() == slot) MechLook(0);
    ForLookDrop(slot);
    MechFitLog("clear slot", slot), g_mechDropOrig(veh, slot);
}
long long (__fastcall* g_mechBuyChkOrig)(unsigned, void*) = nullptr;
long long (__fastcall* g_mechBuyOrig)(unsigned, void**) = nullptr;
void MechBuyLog(const char* what, unsigned long long obj, long long r) {
    static std::atomic<int> n{0};
    if (!wardhook::menuUp.load(std::memory_order_relaxed) || n.load(std::memory_order_relaxed) >= 200 || n.fetch_add(1) >= 200) return;
    unsigned w[24] = {};
    const bool ok = obj && vicat::SnapRead(w, obj, sizeof(w));
    std::string s = std::string("trainer: mechanic buy: ") + what;
    char t[40];
    std::snprintf(t, sizeof(t), " answered %08X, words", static_cast<unsigned>(r)), s += t;
    for (unsigned v : w) if (ok) std::snprintf(t, sizeof(t), " %X", v), s += t;
    for (unsigned v : w) if (const MechSynId* m = ok ? MechSynGet(v) : nullptr) std::snprintf(t, sizeof(t), " [made entry, part %08X]", m->part), s += t;
    shvi::api()->log(s.c_str());
}
using MechReqFn = void (__fastcall*)(void* src, void* req);
MechReqFn g_mechReqA = nullptr, g_mechReqB = nullptr, g_mechReqC = nullptr;
int MechReqItems(unsigned char* it, unsigned n, int depth) {
    if (!it || n > 256 || depth > 4) return 0;
    int k = 0;
    for (unsigned i = 0; i < n; ++i, it += 0x68) {
        unsigned& id = *reinterpret_cast<unsigned*>(it);
        if (const MechSynId* s = MechSynGet(id)) { if (MechIsMax(s->part)) MechMaxAsked(s->part); id = s->donor, ++k; }
        k += MechReqItems(*reinterpret_cast<unsigned char**>(it + 0x48), *reinterpret_cast<unsigned*>(it + 0x44), depth + 1);
    }
    return k;
}
int MechReqSwapSeh(unsigned char* r) {
    __try {
        if (!r || *reinterpret_cast<unsigned char**>(r) != g_mechSizeBase + 0x0655D0F0u) return 0;
        int k = 0;
        unsigned& id = *reinterpret_cast<unsigned*>(r + 0x18);
        if (const MechSynId* s = MechSynGet(id)) { if (MechIsMax(s->part)) MechMaxAsked(s->part); id = s->donor, ++k; }
        const unsigned n = *reinterpret_cast<unsigned*>(r + 0x1BC);
        unsigned char* g = *reinterpret_cast<unsigned char**>(r + 0x1C0);
        for (unsigned i = 0; g && n <= 64 && i < n; ++i, g += 0x20) k += MechReqItems(*reinterpret_cast<unsigned char**>(g + 0x18), *reinterpret_cast<unsigned*>(g + 0x14), 0);
        return k;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void MechReqSwap(void* req) {
    const int k = MechReqSwapSeh(static_cast<unsigned char*>(req));
    static std::atomic<int> said{0};
    if (!k || said.fetch_add(1) >= 100) return;
    char b[110];
    std::snprintf(b, sizeof(b), k < 0 ? "trainer: mechanic buy: a request could not be read (%d)" : "trainer: mechanic buy: %d made entries asked for as the real one", k);
    shvi::api()->log(b);
}
void __fastcall MechReqAHook(void* src, void* req) { g_mechReqA(src, req), MechReqSwap(req); }
void __fastcall MechReqBHook(void* src, void* req) { g_mechReqB(src, req), MechReqSwap(req); }
void __fastcall MechReqCHook(void* src, void* req) { g_mechReqC(src, req), MechReqSwap(req); }
void* (__fastcall* g_mechPayOrig)(unsigned, unsigned) = nullptr;
void* __fastcall MechPayHook(unsigned id, unsigned kind) { return g_mechPayOrig(MechDonor(id), kind); }
void (__fastcall* g_mechGiveOrig)(unsigned char*, unsigned char*, unsigned) = nullptr;
struct MechGiven { unsigned long long id[2] = {}, at = 0; };
MechGiven g_mechGiven[32];
unsigned g_mechGivenN = 0;
std::mutex g_mechGivenMu;
void __fastcall MechGiveHook(unsigned char* req, unsigned char* buy, unsigned f) {
    unsigned long long id[2] = {};
    unsigned before = 1, after = 1;
    const bool look = wardhook::menuUp.load(std::memory_order_relaxed) && req && buy && vicat::SnapRead(id, reinterpret_cast<unsigned long long>(req) + 0x18, 16) &&
                      (id[0] || id[1]) && vicat::SnapRead(&before, reinterpret_cast<unsigned long long>(buy) + 4, 4) && !before;
    g_mechGiveOrig(req, buy, f);
    if (!look || !vicat::SnapRead(&after, reinterpret_cast<unsigned long long>(buy) + 4, 4)) return;
    const unsigned long long now = GetTickCount64();
    std::lock_guard<std::mutex> l(g_mechGivenMu);
    if (!after) {
        MechGiven& g = g_mechGiven[g_mechGivenN++ & 31];
        g.id[0] = id[0], g.id[1] = id[1], g.at = now;
        return;
    }
    if (after != 0xAB0603BCu) return;
    for (const MechGiven& g : g_mechGiven) {
        if (g.id[0] != id[0] || g.id[1] != id[1] || !g.at || now - g.at > 10000) continue;
        const unsigned none = 0;
        const bool ok = vicat::SnapWrite(reinterpret_cast<unsigned long long>(buy) + 4, &none, 4);
        static std::atomic<int> said{0};
        if (said.fetch_add(1) < 40) shvi::api()->log(ok ? "trainer: mechanic buy: the same old part handed back twice, the second time is skipped" : "trainer: mechanic buy: a doubled old part could not be skipped");
        return;
    }
}
void MechFastList() {
    static constexpr unsigned kAt[2] = {0x99F181u, 0x99F197u};
    static constexpr unsigned char kWas[6] = {0xF6, 0xC2, 0x93, 0xF1, 0xA7, 0xB6}, kNow[6] = {0xF6, 0xC2, 0x59, 0xB5, 0xA7, 0xB6}, kNext[2][2] = {{0x15, 0x90}, {0x86, 0x34}};
    const unsigned long long prog = MechProgram(0x08D17348u);
    unsigned long long code = 0;
    unsigned len = 0;
    int state = 0;
    if (prog && vicat::SnapRead(&code, prog + 232, 8) && vicat::Plausible(code) && vicat::SnapRead(&len, prog + 0xF8, 4) && len == 0x9D2547u) {
        int was = 0, now = 0;
        for (int i = 0; i < 2; ++i) {
            unsigned char b[8] = {};
            if (!vicat::SnapRead(b, code + kAt[i], 8) || std::memcmp(b + 6, kNext[i], 2) != 0) continue;
            was += !std::memcmp(b, kWas, 6), now += !std::memcmp(b, kNow, 6);
        }
        state = was == 2 ? 1 : now == 2 ? 2 : 0;
    }
    bool ok = state == 1;
    for (int i = 0; ok && i < 2; ++i) ok = vicat::SnapWrite(code + kAt[i] + 2, kNow + 2, 2);
    shvi::api()->log(ok ? "trainer: mechanic list: ten times more parts looked at per frame" : state == 2 ? "trainer: mechanic list: already fast" : "trainer: mechanic list: the script is not the known one, speed left alone");
}
void MechBuyList(const void* list) {
    static std::atomic<int> n{0};
    if (!wardhook::menuUp.load(std::memory_order_relaxed) || n.fetch_add(1) >= 12) return;
    const auto at = reinterpret_cast<unsigned long long>(list);
    unsigned h[3] = {};
    if (!vicat::SnapRead(h, at + 8, sizeof(h))) return;
    for (unsigned i = 0; i < h[0] && i < 12; ++i) {
        unsigned long long o = 0, type = 0, kind = 0;
        unsigned w[24] = {};
        if (!vicat::SnapRead(&o, at + 0x28 + static_cast<unsigned long long>(h[2]) * i, 8) || !o || !vicat::SnapRead(&type, o, 8) || !vicat::SnapRead(&kind, type + 0x10, 8) || !vicat::SnapRead(w, o + 8, sizeof(w))) continue;
        char t[60];
        std::snprintf(t, sizeof(t), "trainer: mechanic buy: list %u of %u, kind %016llX:", i + 1, h[0], kind);
        std::string s = t;
        for (unsigned v : w) std::snprintf(t, sizeof(t), " %X", v), s += t;
        shvi::api()->log(s.c_str());
    }
}
long long __fastcall MechBuyChkHook(unsigned inv, void* list) {
    const long long r = g_mechBuyChkOrig(inv, list);
    unsigned long long first = 0;
    if (list) vicat::SnapRead(&first, reinterpret_cast<unsigned long long>(list) + 0x28, 8);
    MechBuyLog("check", first, r);
    if (r && list) MechBuyList(list);
    if (!r) MechMaxBought();
    return r;
}
long long __fastcall MechBuyHook(unsigned inv, void** thing) {
    unsigned long long o = 0;
    if (thing) vicat::SnapRead(&o, reinterpret_cast<unsigned long long>(thing), 8);
    const long long r = g_mechBuyOrig(inv, thing);
    MechBuyLog("taken", o, r);
    if (!r && wardhook::menuUp.load(std::memory_order_relaxed) && ForVisit()) MechKeepRead(g_mechEnt.load(std::memory_order_relaxed), false);
    return r;
}
long long (__fastcall* g_mechQtyGuid)(unsigned, void*, unsigned) = nullptr;
long long (__fastcall* g_mechQtyItem)(unsigned, unsigned, unsigned) = nullptr;
long long MechQty(long long q) {
    if (q <= 2000000000LL && q > -1000000LL) return q;
    static std::atomic<int> said{0};
    if (said.fetch_add(1) < 3) {
        char b[140];
        std::snprintf(b, sizeof(b), "trainer: mod shop: an amount of %lld is more than the scripts can count, they are told 2000000000", q);
        shvi::api()->log(b);
    }
    return 2000000000LL;
}
long long __fastcall MechQtyGuid(unsigned inv, void* g, unsigned f) { return MechQty(g_mechQtyGuid(inv, g, f)); }
long long __fastcall MechQtyItem(unsigned inv, unsigned id, unsigned f) {
    const long long q = MechQty(g_mechQtyItem(inv, id, f));
    return id == 0x7C407083u && q >= 0 && q < 50000000LL && wardhook::menuUp.load(std::memory_order_relaxed) ? 50000000LL : q;
}
long long MechCashNow(unsigned inv) {
    __try { return g_mechQtyItem ? g_mechQtyItem(inv, 0x7C407083u, 1) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool MechVisHas(unsigned id);
bool MechLockOpen(unsigned id) {
    if (!id) return false;
    if (wardtabs::GunShopItem(id)) return true;
    if (wardhook::mechMine.load(std::memory_order_relaxed) && (MechVisHas(id) || MechSynGet(id))) return true;
    if (!wardhook::menuUp.load(std::memory_order_relaxed) || !g_mechSizeBase) return false;
    const unsigned char* r = MechRowSeh(g_mechSizeBase, id);
    unsigned kind = 0;
    return r && vicat::SnapRead(&kind, reinterpret_cast<unsigned long long>(r) + 16, 4) && (kind == 0x019332A3u || kind == 0x7A5E4819u);
}
void MechSizeInstall(unsigned char* base, unsigned long long size) {
    struct H { unsigned rva; unsigned char head[12]; void* fn; void** orig; };
    static const unsigned char kPlain[][12] = {{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, {0x56, 0x85, 0xD2, 0x0F, 0x84, 0x90, 0, 0, 0, 0x80, 0x79, 0x20},
                                               {0x48, 0x89, 0xC8, 0x48, 0x89, 0xD1, 0x48, 0x89, 0xC2, 0xE9, 0x12, 0}};
    const H hs[] = {
        {0x03817A10u, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x89, 0xCE}, reinterpret_cast<void*>(&MechListHook), reinterpret_cast<void**>(&g_mechListOrig)},
        {0x03816DB0u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechSlotsHook), reinterpret_cast<void**>(&g_mechSlotsOrig)},
        {0x05E8C010u, {0x56, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x9A, 0x7E}, reinterpret_cast<void*>(&MechCatHook), reinterpret_cast<void**>(&g_mechCatOrig)},
        {0x020A0680u, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCE, 0xE8, 0x83, 0xE2, 0x89}, reinterpret_cast<void*>(&MechCostN), reinterpret_cast<void**>(&g_mechCostN)},
        {0x01907320u, {0x56, 0x57, 0x53, 0x85, 0xD2, 0x0F, 0x88, 0xCE, 0x00, 0x00, 0x00, 0x48}, reinterpret_cast<void*>(&MechCostAt), reinterpret_cast<void**>(&g_mechCostAt)},
        {0x03E9EE30u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechCostAll), reinterpret_cast<void**>(&g_mechCostAll)},
        {0x03EA7410u, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x89}, reinterpret_cast<void*>(&MechQtyGuid), reinterpret_cast<void**>(&g_mechQtyGuid)},
        {0x03EA75E0u, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00, 0x89, 0xD7}, reinterpret_cast<void*>(&MechQtyItem), reinterpret_cast<void**>(&g_mechQtyItem)},
        {0x01D1D9F0u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechInfoHook), reinterpret_cast<void**>(&g_mechInfoOrig)},
        {0x04ABE000u, {0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49, 0x08}, reinterpret_cast<void*>(&MechAddHook), reinterpret_cast<void**>(&g_mechAddOrig)},
        {0x04AA5360u, {0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49, 0x08}, reinterpret_cast<void*>(&MechDropHook), reinterpret_cast<void**>(&g_mechDropOrig)},
        {0x03EA0790u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechBuyChkHook), reinterpret_cast<void**>(&g_mechBuyChkOrig)},
        {0x03EADBD0u, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x00, 0x02, 0x00, 0x00, 0x48, 0x89}, reinterpret_cast<void*>(&MechBuyHook), reinterpret_cast<void**>(&g_mechBuyOrig)},
        {0x03EA2930u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechReqAHook), reinterpret_cast<void**>(&g_mechReqA)},
        {0x03EA3E20u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechReqBHook), reinterpret_cast<void**>(&g_mechReqB)},
        {0x03EA2490u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}, reinterpret_cast<void*>(&MechReqCHook), reinterpret_cast<void**>(&g_mechReqC)},
        {0x03339860u, {0x56, 0x57, 0x53, 0x41, 0x89, 0xD0, 0x48, 0x8B, 0x15, 0x3B, 0x02, 0x88}, reinterpret_cast<void*>(&MechPayHook), reinterpret_cast<void**>(&g_mechPayOrig)},
        {0x013B6F50u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC}, reinterpret_cast<void*>(&MechGiveHook), reinterpret_cast<void**>(&g_mechGiveOrig)},
    };
    bool same = size > 0x04D9C200u && !std::memcmp(base + 0x03817190u, kPlain[0], 12) && !std::memcmp(base + 0x01A1FCE0u, kPlain[1], 12) && !std::memcmp(base + 0x04D9C140u, kPlain[2], 12) && base[0x04D9C130u] == 0xE9;
    for (const H& h : hs) same = same && !std::memcmp(base + h.rva, h.head, 12);
    int ok = 0;
    same = same && MechCatBase();
    if (same) {
        wardhook::mechCash = &MechCashNow;
        wardhook::mechBtnTitles = &MechBtnTitles;
        g_mechSizeBase = base;
        for (const H& h : hs) ok += MH_CreateHook(base + h.rva, h.fn, h.orig) == MH_OK && vyhook::On(base + h.rva) == MH_OK;
    }
    char b[110];
    std::snprintf(b, sizeof(b), same ? "trainer: mechanic sizes: %d of 18 hooks on" : "trainer: mechanic sizes: OFF, the game's code differs (%d)", ok);
    shvi::api()->log(b);
}
