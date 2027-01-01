static std::atomic<bool> g_shopsMerged{false};
static std::atomic<const std::vector<unsigned>*> g_shopIds{nullptr};
static bool ShopItem(unsigned id) {
    if (!wardhook::shopScreen.load(std::memory_order_relaxed)) return false;
    const auto* v = g_shopIds.load(std::memory_order_acquire);
    if (v && std::binary_search(v->begin(), v->end(), id)) return true;
    return cosall::GroomCatOf(id) != 0;
}
static std::unordered_set<CatNode*> g_shopDone;
struct MergeCount { int items = 0, tabs = 0; std::vector<unsigned> ids; };
static void NodeIds(CatNode* n, int depth, std::unordered_set<std::uint32_t>& out) {
    if (!n || depth > 7 || !Readable(n, sizeof(CatNode))) return;
    if (n->ni && Readable(n->items, n->ni * 0x18u)) for (int i = 0; i < n->ni; ++i) out.insert(*reinterpret_cast<std::uint32_t*>(n->items + i * 0x18));
    if (n->kids && n->nk && n->nk < 512 && Readable(n->kids, n->nk * sizeof(void*))) for (int i = 0; i < n->nk; ++i) NodeIds(n->kids[i], depth + 1, out);
}
struct KeptNode { CatNode own, full; };
static std::unordered_map<CatNode*, KeptNode> g_kept;
static bool g_fullIn = true;
static void Keep(CatNode* n) { g_kept.emplace(n, KeptNode{*n, *n}); }
static void Swap(bool full) {
    if (full == g_fullIn) return;
    g_fullIn = full;
    int n = 0;
    for (auto& e : g_kept) {
        CatNode* c = e.first;
        const CatNode &from = full ? e.second.own : e.second.full, &to = full ? e.second.full : e.second.own;
        if (!Readable(c, sizeof(CatNode)) || c->hash != from.hash || c->items != from.items || c->kids != from.kids) continue;
        c->ni = std::min(from.ni, to.ni), c->nk = std::min(from.nk, to.nk);
        c->items = to.items, c->kids = to.kids;
        c->ni = to.ni, c->ci = to.ci, c->nk = to.nk, c->ck = to.ck;
        ++n;
    }
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: shop options: %s lists in (%d tabs)", full ? "VYNE's full" : "the game's own", n);
    LogLine(b);
}
struct KeptCost { unsigned char* e; unsigned char own[16]; const unsigned char* zero = nullptr; };
static std::vector<KeptCost> g_costs;
static unsigned char g_freeCost[16] = {};
static unsigned char* CostEntry(unsigned char* db, unsigned key) {
    for (std::size_t off : {std::size_t(0x30), std::size_t(0x48)}) {
        unsigned char* arr = *reinterpret_cast<unsigned char**>(db + off);
        const std::size_t n = *reinterpret_cast<std::uint16_t*>(db + off + 8);
        if (!arr || !n || !Readable(arr, n * 40)) continue;
        std::size_t lo = 0, hi = n;
        while (lo < hi) {
            const std::size_t mid = (lo + hi) / 2;
            const unsigned k = *reinterpret_cast<unsigned*>(arr + mid * 40);
            if (k == key) return arr + mid * 40;
            if (k < key) lo = mid + 1; else hi = mid;
        }
    }
    return nullptr;
}
static void Free(bool on) {
    static constexpr unsigned char kCheck[7] = {0x48, 0x8B, 0x0D, 0x28, 0x76, 0xCE, 0x07};
    if (!g_base || std::memcmp(g_base + 0x02ED2479u, kCheck, 7) != 0) return;
    unsigned char* db = *reinterpret_cast<unsigned char**>(g_base + 0x0ABB9AA8u);
    if (!on) {
        int back = 0;
        for (auto& c : g_costs)
            if (Readable(c.e, 40) && std::memcmp(c.e + 0x18, g_freeCost, 16) == 0) {
                *reinterpret_cast<std::uint16_t*>(c.e + 0x20) = 0;
                std::memcpy(c.e + 0x18, c.own, 8), std::memcpy(c.e + 0x20, c.own + 8, 8), ++back;
            }
        if (!g_costs.empty()) {
            char b[96];
            std::snprintf(b, sizeof(b), "trainer: shop prices: %d items cost what they cost again", back);
            LogLine(b);
        }
        g_costs.clear();
        return;
    }
    const auto* ids = g_shopIds.load(std::memory_order_acquire);
    if (!g_costs.empty() || !ids || !db || !Readable(db, 0x58)) return;
    const unsigned char* fe = CostEntry(db, 0x8FFBF352u);
    if (!fe) { LogLine("trainer: shop prices: the free item is not in the item extras, prices stay"); return; }
    std::memcpy(g_freeCost, fe + 0x18, 16);
    int n = 0;
    for (unsigned id : *ids) {
        unsigned char* e = CostEntry(db, id);
        if (!e || std::memcmp(e + 0x18, g_freeCost, 16) == 0) continue;
        KeptCost k{e, {}};
        std::memcpy(k.own, e + 0x18, 16);
        g_costs.push_back(k);
        *reinterpret_cast<std::uint16_t*>(e + 0x20) = 0;
        std::memcpy(e + 0x18, g_freeCost, 8), std::memcpy(e + 0x20, g_freeCost + 8, 8), ++n;
    }
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: shop prices: %d items free in VYNE's screen (free item has %u costs)", n, unsigned(*reinterpret_cast<const std::uint16_t*>(fe + 0x20)));
    LogLine(b);
}
static void ShopMode(bool on) {
    std::lock_guard<std::mutex> lk(g_mx);
    Swap(on);
    Free(on);
    if (!on && wardhook::shopClosed) wardhook::shopClosed();
}
static std::vector<KeptCost> g_allCosts;
static unsigned char g_allFree[16] = {};
static bool g_allOn = false;
static std::mutex g_allMx;
static bool StockKindSeh(unsigned id) {
    __try {
        void* db = *reinterpret_cast<void**>(g_base + 0x0ABB75A0u);
        const auto* r = db ? static_cast<const unsigned char*>(reinterpret_cast<void* (__fastcall*)(void*, unsigned)>(g_base + 0x00B1ED80u)(db, id)) : nullptr;
        return r && *reinterpret_cast<const unsigned*>(r + 16) == 0x019332A3u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static const unsigned char* ZeroCosts(const unsigned char* own, unsigned n) {
    static std::unordered_map<const unsigned char*, const unsigned char*> made;
    const auto it = made.find(own);
    if (it != made.end()) return it->second;
    if (!own || !n || n > 16 || !Readable(own, n * 48u)) return nullptr;
    auto* to = new unsigned char[n * 48u];
    std::memcpy(to, own, n * 48u);
    for (unsigned i = 0; i < n; ++i) {
        const unsigned char* pr = nullptr;
        std::uint16_t m = 0;
        std::memcpy(&pr, own + i * 48u + 16, 8), std::memcpy(&m, own + i * 48u + 24, 2);
        if (!m) continue;
        if (m > 32 || !Readable(pr, m * 8u)) { delete[] to; return nullptr; }
        auto* p = new unsigned char[m * 8u];
        std::memcpy(p, pr, m * 8u);
        for (unsigned k = 0; k < m; ++k) std::memset(p + k * 8u + 4, 0, 4);
        std::memcpy(to + i * 48u + 16, &p, 8);
    }
    made.emplace(own, to);
    return to;
}
static void FreeAll(bool on) {
    std::lock_guard<std::mutex> lk(g_allMx);
    static constexpr unsigned char kCheck[7] = {0x48, 0x8B, 0x0D, 0x28, 0x76, 0xCE, 0x07};
    if (!g_base || std::memcmp(g_base + 0x02ED2479u, kCheck, 7) != 0) return;
    unsigned char* db = *reinterpret_cast<unsigned char**>(g_base + 0x0ABB9AA8u);
    if (!on) {
        if (!g_allOn) return;
        int back = 0;
        for (auto& c : g_allCosts)
            if (Readable(c.e, 40) && (c.zero ? std::memcmp(c.e + 0x18, &c.zero, 8) == 0 : std::memcmp(c.e + 0x18, g_allFree, 16) == 0)) {
                *reinterpret_cast<std::uint16_t*>(c.e + 0x20) = 0;
                std::memcpy(c.e + 0x18, c.own, 8), std::memcpy(c.e + 0x20, c.own + 8, 8), ++back;
            }
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: mod shop prices: %d parts cost what they cost again", back);
        LogLine(b);
        g_allCosts.clear(); g_allOn = false; return;
    }
    if (g_allOn || !db || !Readable(db, 0x58)) return;
    const unsigned char* fe = CostEntry(db, 0x8FFBF352u);
    if (!fe) { LogLine("trainer: mod shop prices: the free item is not in the item extras, prices stay"); return; }
    std::memcpy(g_allFree, fe + 0x18, 16);
    int n = 0, already = 0, stock = 0;
    for (std::size_t off : {std::size_t(0x30), std::size_t(0x48)}) {
        unsigned char* arr = *reinterpret_cast<unsigned char**>(db + off);
        const std::size_t cnt = *reinterpret_cast<std::uint16_t*>(db + off + 8);
        if (!arr || !cnt || !Readable(arr, cnt * 40)) continue;
        for (std::size_t i = 0; i < cnt; ++i) {
            unsigned char* e = arr + i * 40;
            if (std::memcmp(e + 0x18, g_allFree, 16) == 0) { ++already; continue; }
            KeptCost k{e, {}};
            std::memcpy(k.own, e + 0x18, 16);
            if (StockKindSeh(*reinterpret_cast<const unsigned*>(e))) k.zero = ZeroCosts(*reinterpret_cast<unsigned char* const*>(e + 0x18), *reinterpret_cast<const std::uint16_t*>(e + 0x20));
            g_allCosts.push_back(k);
            if (k.zero) { std::memcpy(e + 0x18, &k.zero, 8), ++stock; continue; }
            *reinterpret_cast<std::uint16_t*>(e + 0x20) = 0;
            std::memcpy(e + 0x18, g_allFree, 8), std::memcpy(e + 0x20, g_allFree + 8, 8), ++n;
        }
    }
    g_allOn = true;
    char b[128];
    std::snprintf(b, sizeof(b), "trainer: mod shop prices: %d parts/items set free (%d already free), %d stock/other items at price 0", n, already, stock);
    LogLine(b);
}
static void AddItems(CatNode* to, const std::vector<std::array<unsigned char, 0x18>>& more) {
    const std::size_t n = to->ni + more.size();
    if (more.empty() || n > 0xFFFF) return;
    Keep(to);
    auto* arr = new unsigned char[n * 0x18]();
    if (to->ni) std::memcpy(arr, to->items, to->ni * 0x18u);
    for (std::size_t i = 0; i < more.size(); ++i) std::memcpy(arr + (to->ni + i) * 0x18, more[i].data(), 0x18);
    to->items = arr, to->ni = to->ci = static_cast<std::uint16_t>(n);
}
static void AddKids(CatNode* to, const std::vector<CatNode*>& more) {
    const std::size_t n = to->nk + more.size();
    if (more.empty() || n > 500) return;
    Keep(to);
    auto** ka = new CatNode*[n];
    for (int i = 0; i < to->nk; ++i) ka[i] = to->kids[i];
    std::copy(more.begin(), more.end(), ka + to->nk);
    to->kids = ka, to->nk = to->ck = static_cast<std::uint16_t>(n);
}
static void MergeNode(CatNode* to, CatNode* from, int depth, std::unordered_set<std::uint32_t>& have, MergeCount& c) {
    if (to == from || depth > 6 || !Readable(to, sizeof(CatNode)) || !Readable(from, sizeof(CatNode))) return;
    if (from->ni && Readable(from->items, from->ni * 0x18u) && (to->ni || !to->nk)) {
        std::vector<std::array<unsigned char, 0x18>> more;
        for (int i = 0; i < from->ni; ++i) {
            const std::uint32_t id = *reinterpret_cast<std::uint32_t*>(from->items + i * 0x18);
            if (!have.insert(id).second) continue;
            more.emplace_back();
            std::memcpy(more.back().data(), from->items + i * 0x18, 0x18);
            c.ids.push_back(id);
        }
        c.items += static_cast<int>(more.size());
        AddItems(to, more);
    }
    if (!from->nk || from->nk >= 512 || !Readable(from->kids, from->nk * sizeof(void*))) return;
    if (to->nk && !Readable(to->kids, to->nk * sizeof(void*))) return;
    if (!to->nk && to->ni) return;
    std::vector<CatNode*> grafts;
    for (int i = 0; i < from->nk; ++i) {
        CatNode* f = from->kids[i];
        if (!Readable(f, sizeof(CatNode))) continue;
        CatNode* t = nullptr;
        for (int j = 0; j < to->nk; ++j) if (Readable(to->kids[j], sizeof(CatNode)) && to->kids[j]->hash == f->hash) { t = to->kids[j]; break; }
        if (t) { MergeNode(t, f, depth + 1, have, c); continue; }
        std::unordered_set<std::uint32_t> in;
        NodeIds(f, depth + 1, in);
        bool fresh = false;
        for (std::uint32_t id : in) if (!have.count(id)) fresh = true;
        if (!fresh) continue;
        for (std::uint32_t id : in) if (have.insert(id).second) c.ids.push_back(id);
        grafts.push_back(f), ++c.tabs;
    }
    AddKids(to, grafts);
}
static void CatTreeNode(FILE* f, CatNode* n, int d, int& left) {
    if (d > 8 || --left < 0 || !Readable(n, sizeof(CatNode))) return;
    std::fprintf(f, "%*sN %08X kids %u items %u meta", d * 2, "", n->hash, n->nk, n->ni);
    for (unsigned char c : n->meta) std::fprintf(f, " %02X", c);
    std::fprintf(f, "\n");
    if (n->ni && Readable(n->items, n->ni * 0x18u))
        for (int i = 0; i < n->ni; ++i) {
            const auto* w = reinterpret_cast<const std::uint32_t*>(n->items + i * 0x18);
            std::fprintf(f, "%*sI %08X %08X %X %X %X %X\n", d * 2 + 2, "", w[0], w[1], w[2], w[3], w[4], w[5]);
        }
    if (n->nk && n->nk < 2000 && Readable(n->kids, n->nk * sizeof(void*)))
        for (int i = 0; i < n->nk; ++i) CatTreeNode(f, n->kids[i], d + 1, left);
}
static void CatTreeDump(const std::unordered_map<std::uint32_t, unsigned long long>& cat) {
    static bool done = false;
    if (done || cat.empty()) return;
    done = true;
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return;
    std::string p = path;
    p = p.substr(0, p.find_last_of(char(92)) + 1) + "cattree.txt";
    FILE* f = nullptr;
    if (fopen_s(&f, p.c_str(), "w") || !f) return;
    int left = 60000;
    for (const auto& c : cat) {
        if (!Readable(reinterpret_cast<void*>(c.second), 0x18)) continue;
        CatNode** k = *reinterpret_cast<CatNode***>(c.second + 8);
        const std::uint16_t n = *reinterpret_cast<std::uint16_t*>(c.second + 0x10);
        std::fprintf(f, "CAT %08X kids %u\n", c.first, n);
        if (k && n && n < 2000 && Readable(k, n * sizeof(void*))) for (int i = 0; i < n; ++i) CatTreeNode(f, k[i], 1, left);
    }
    std::fclose(f);
    LogLine("trainer: shop catalogues written to cattree.txt");
}
struct MechGroup { const char* title; std::uint32_t parent; std::vector<const char*> words; };
static const std::vector<MechGroup>& MechGroups() {
    constexpr std::uint32_t kWheels = 0xA8994901u, kBody = 0xBB56EFE1u, kPerf = 0x784F9A50u;
    static const std::vector<MechGroup> g = {
        {"Ride Height & Suspension", kWheels, {"Suspension", "Hydraulics"}},
        {"Wheel & Rim Size", kWheels, {"Rim Size", "Wheel Width", "Wheel Radius"}},
        {"Track Width & Offset", kWheels, {"Wheel Spacing", "Rim Offset", "Inboard"}},
        {"Camber", kWheels, {"Camber"}},
        {"Tyres & Tread", kWheels, {"Tyre"}},
        {"Rims & Extras", kWheels, {"Rims", "Wheels", "Wheel Kits", "Rim Lights", "Aero Cover"}},
        {"Brakes & Calipers", kWheels, {"Brake", "Caliper"}},
        {"More Performance", kPerf, {"Transmission", "Radiator", "Weight Reduction", "Turbo", "Intakes", "Engine", "Exhaust", "Steering", "Forks", "Drag Chute"}},
        {"Lights & Sirens", kBody, {"Light", "Siren"}},
        {"Truck Bed & Towing", kBody, {"Truck", "Cargo", "Tow"}},
        {"Livery, Stickers & Plates", kBody, {"Livery", "Sticker", "Wraps", "License Plate", "Tint", "Sunstrip", "Badges", "Plaques"}},
        {"Interior & Security", kBody, {"Interior", "Seats", "Door Cards", "Dash", "Bobblehead", "Shifter", "Speakers", "Boot Mods", "Horn", "Alarm", "Tracker", "Immobilizer", "Jammer", "Security"}},
        {"Weapons", kBody, {"Weapons", "Turret"}},
        {"More Body Parts", kBody, {""}},
    };
    return g;
}
constexpr std::uint32_t kMechCustom = 0x5EAD2000u;
constexpr std::uint32_t kMechTab = 0x5EAD0000u, kMechGroup = 0x5EAD1000u, kKindSlot = 0xF797A3D8u, kKindTab = 0x5AB69BD4u, kKindGroup = 0xB9FDE434u, kKindTiles = 0x89BA4F9Au;
#include "trainer_mechsects.inc"
#include "trainer_mechforeign_data.inc"
#include "trainer_mechforeign_names.inc"
constexpr std::uint32_t kMechList = 0x5EAE0000u, kMechSect = 0x5EAF0000u, kKindSect = 0x70734FA0u;
constexpr int kMechSectsN = sizeof(kMechSects) / sizeof(kMechSects[0]);
static std::atomic<bool> g_mechSectOn{false};
static int MechSectTab(std::uint32_t slot) { for (int i = 0; i < kMechSectsN; ++i) if (kMechSects[i].slot == slot) return i; return -1; }
static std::atomic<const std::vector<unsigned>*> g_mechSlots{nullptr};
static bool MechTabSlot(unsigned slot) {
    if (!wardhook::mechMine.load(std::memory_order_relaxed)) return false;
    const auto* v = g_mechSlots.load(std::memory_order_acquire);
    return v && std::binary_search(v->begin(), v->end(), slot);
}
static bool MechOpened() { return wardhook::mechMine.load(std::memory_order_relaxed) && g_mechSlots.load(std::memory_order_acquire) != nullptr; }
struct MechKept { CatNode* n; CatNode own, full; };
static std::vector<MechKept> g_mechKept;
static bool g_mechFull = true;
static bool g_mechStale = false;
static void MechTreeSet(bool full) {
    if (full == g_mechFull) return;
    g_mechFull = full;
    int n = 0;
    for (const MechKept& e : g_mechKept) {
        CatNode* c = e.n;
        const CatNode &from = full ? e.own : e.full, &to = full ? e.full : e.own;
        if (!Readable(c, sizeof(CatNode)) || c->hash != from.hash || c->kids != from.kids) continue;
        c->nk = std::min(from.nk, to.nk);
        std::atomic_thread_fence(std::memory_order_release);
        std::memcpy(c->meta, to.meta, 4);
        c->kids = to.kids;
        std::atomic_thread_fence(std::memory_order_release);
        c->nk = to.nk, c->ck = to.ck, ++n;
    }
    g_mechStale = n != static_cast<int>(g_mechKept.size());
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: mechanic tabs: %s (%d of %zu lists)", full ? "VYNE's in" : "the game's own", n, g_mechKept.size());
    LogLine(b);
}
static void MechTree(bool on) { std::lock_guard<std::mutex> lk(g_mx); MechTreeSet(on); }
static std::size_t MechGroupOf(const char* label) {
    std::size_t g = 0;
    for (; g < MechGroups().size(); ++g) for (const char* w : MechGroups()[g].words) if (std::strstr(label, w)) return g;
    return g;
}
struct MechName { std::uint32_t slot; const char* tab; const char* tile; };
static constexpr MechName kMechNames[] = {
    {0x90C4FF07u, "Complete Tyres", "Complete Tyre"}, {0x892F1B11u, "Tread Pattern", "Tread"}, {0xFB87B9B9u, "Rear Tread Pattern", "Rear Tread"},
    {0x17937B6Au, "Sidewall Design", "Sidewall"}, {0xE8CB93EDu, "Rear Sidewall Design", "Rear Sidewall"}, {0x5247AAE2u, "Tyre Stickers", "Tyre Sticker"},
    {0x40665BB5u, "Tyre Handling", "Handling"}, {0x85BE39BEu, "Tyre Body Only", "Tyre Body"}, {0xA5FD0D42u, "Front Tyre Body Only", "Front Tyre Body"},
    {0xCDAD26D9u, "Rear Tyre Body Only", "Rear Tyre Body"},
    {0x5FBD8E4Du, "All Rims", "Rim"}, {0xBB36E0EEu, "Front Rims Only", "Front Rim"}, {0xCD3C05E8u, "Rear Rims Only", "Rear Rim"}, {0x820B5719u, "Wheel Kits", "Wheel Kit"},
    {0xAE729CC4u, "Aero Covers", "Aero Cover"}, {0x439FDDACu, "Rim Lights", "Rim Light"}, {0x2BA6699Fu, "Rear Rim Lights", "Rear Rim Light"}, {0xF55A8915u, "Spare Wheel", "Spare Wheel"},
};
static std::size_t MechOrder(std::uint32_t slot) {
    std::size_t i = 0;
    for (; i < sizeof(kMechNames) / sizeof(kMechNames[0]); ++i) if (kMechNames[i].slot == slot) return i;
    return i;
}
static const char* MechTabName(std::uint32_t slot, const char* label) { const std::size_t i = MechOrder(slot); return i < sizeof(kMechNames) / sizeof(kMechNames[0]) ? kMechNames[i].tab : label; }
static bool MechRearSlot(unsigned slot) {
    if (slot == 0x9E5F49F1u) return true;
    for (const auto& c : trainer::mny_data::kModCats) if (c.hash == slot) return !std::strncmp(c.label, "Rear ", 5) && MechGroupOf(c.label) < 6;
    return false;
}
constexpr std::size_t kMechStance = 4, kMechWheels = 6;
static const char* MechStanceLabel(unsigned slot) {
    if (!MechTabSlot(slot)) return nullptr;
    for (const auto& c : trainer::mny_data::kModCats) if (c.hash == slot) {
        if (MechGroupOf(c.label) >= kMechWheels) return nullptr;
        const std::size_t i = MechOrder(slot);
        return i < sizeof(kMechNames) / sizeof(kMechNames[0]) ? kMechNames[i].tile : c.label;
    }
    return nullptr;
}
static std::uint32_t KindOf(const CatNode* n) { std::uint32_t k; std::memcpy(&k, n->meta, 4); return k; }
static void MechScan(CatNode* n, int depth, std::unordered_set<std::uint32_t>& slots, std::unordered_map<std::uint32_t, CatNode*>& kinds, std::unordered_map<std::uint32_t, CatNode*>& byHash) {
    if (depth > 8 || !Readable(n, sizeof(CatNode))) return;
    const std::uint32_t k = KindOf(n);
    kinds.emplace(k, n), byHash.emplace(n->hash, n);
    if (k == kKindSlot) slots.insert(n->hash);
    if (n->kids && n->nk && n->nk < 2000 && Readable(n->kids, n->nk * sizeof(void*))) for (int i = 0; i < n->nk; ++i) MechScan(n->kids[i], depth + 1, slots, kinds, byHash);
}
static CatNode* MechNode(const CatNode* like, std::uint32_t hash, const std::vector<CatNode*>& kids) {
    auto* n = reinterpret_cast<CatNode*>(new unsigned char[sizeof(CatNode) + 8]());
    std::memcpy(n->meta, like->meta, 4);
    n->hash = hash;
    if (!kids.empty()) {
        n->kids = new CatNode*[kids.size()];
        std::copy(kids.begin(), kids.end(), n->kids);
        n->nk = n->ck = static_cast<std::uint16_t>(kids.size());
    }
    return n;
}
static std::vector<CatNode*> MechSections(int st, const CatNode* slotKind, const CatNode* sectKind, const CatNode* like, std::vector<CatNode*>* leaves) {
    std::vector<CatNode*> kids;
    for (int s = 0; s < kMechSects[st].n; ++s) {
        CatNode* lf = MechNode(slotKind, kMechList + static_cast<std::uint32_t>(st * 256 + s), {});
        std::memcpy(lf->meta + 8, &kMechSects[st].slot, 4);
        if (like) lf->kids = like->kids, lf->nk = like->nk, lf->ck = like->ck, lf->items = like->items, lf->ni = like->ni, lf->ci = like->ci;
        if (leaves) leaves->push_back(lf);
        CatNode* sc = MechNode(sectKind, kMechSect + static_cast<std::uint32_t>(st * 256 + s), {lf});
        if (kMechSects[st].slot == 0x90C4FF07u) sc->meta[4] = 0x20;
        kids.push_back(sc);
    }
    return kids;
}
static int MechSplitOwn(CatNode* n, int depth, const CatNode* slotKind, const CatNode* sectKind) {
    if (depth > 8 || !Readable(n, sizeof(CatNode)) || !n->kids || !n->nk || n->nk > 2000 || !Readable(n->kids, n->nk * sizeof(void*))) return 0;
    const std::uint32_t k = KindOf(n);
    if ((k == kKindTiles || k == kKindTab) && n->nk == 1) {
        CatNode* leaf = n->kids[0];
        std::uint32_t with = 1;
        if (!Readable(leaf, sizeof(CatNode)) || KindOf(leaf) != kKindSlot) return 0;
        std::memcpy(&with, leaf->meta + 8, 4);
        const int st = with ? -1 : MechSectTab(leaf->hash);
        if (st < 0) return 0;
        const auto kids = MechSections(st, slotKind, sectKind, leaf, nullptr);
        const CatNode was = *n;
        auto** ka = new CatNode*[kids.size()];
        std::copy(kids.begin(), kids.end(), ka);
        std::memcpy(n->meta, &kKindTiles, 4);
        n->kids = ka;
        std::atomic_thread_fence(std::memory_order_release);
        n->nk = n->ck = static_cast<std::uint16_t>(kids.size());
        g_mechKept.push_back({n, was, *n});
        return 1;
    }
    int c = 0;
    for (int i = 0; i < n->nk; ++i) c += MechSplitOwn(n->kids[i], depth + 1, slotKind, sectKind);
    return c;
}
static void MechTabs(const std::unordered_map<std::uint32_t, unsigned long long>& cat) {
    static int off = -1;
    if (off < 0) {
        char path[MAX_PATH] = {};
        HMODULE core = GetModuleHandleW(L"shvi_core.dll");
        off = 0;
        if (core && GetModuleFileNameA(core, path, MAX_PATH)) {
            std::string f = path;
            f = f.substr(0, f.find_last_of(char(92)) + 1) + "mechtabs-off.txt";
            if (GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES) off = 1, LogLine("trainer: mechanic new tabs: OFF (mechtabs-off.txt)");
        }
    }
    if (off) return;
    constexpr std::size_t kCats = sizeof(trainer::mny_data::kModCats) / sizeof(trainer::mny_data::kModCats[0]);
    for (const std::uint32_t root : {0x497F3BBEu, 0x676BDEECu}) {
        const auto it = cat.find(root);
        if (it == cat.end() || !Readable(reinterpret_cast<void*>(it->second), 0x18)) continue;
        CatNode** k = *reinterpret_cast<CatNode***>(it->second + 8);
        const std::uint16_t kn = *reinterpret_cast<std::uint16_t*>(it->second + 0x10);
        if (!k || !kn || kn > 64 || !Readable(k, kn * sizeof(void*))) continue;
        std::unordered_set<std::uint32_t> slots;
        std::unordered_map<std::uint32_t, CatNode*> kinds, byHash;
        for (int i = 0; i < kn; ++i) MechScan(k[i], 0, slots, kinds, byHash);
        bool in = false;
        for (std::size_t g = 0; g < MechGroups().size(); ++g) in |= byHash.count(kMechGroup + static_cast<std::uint32_t>(g)) != 0;
        if (in) continue;
        if (!kinds.count(kKindSlot) || !kinds.count(kKindTab) || !kinds.count(kKindGroup)) {
            if (g_logged.insert(root).second) LogLine("trainer: mechanic new tabs: the mechanic's catalogue looks different, left alone");
            continue;
        }
        if (!TextHook()) return;
        if (!g_mechTextOn.load()) {
            const void* vt = g_tabText[0].vtable;
            for (std::size_t i = 0; i < kCats; ++i) {
                g_mechText.emplace(kMechTab + static_cast<std::uint32_t>(i), TextEntry{vt, MechTabName(trainer::mny_data::kModCats[i].hash, trainer::mny_data::kModCats[i].label)});
                g_mechText.emplace(trainer::mny_data::kModCats[i].hash, TextEntry{vt, MechTabName(trainer::mny_data::kModCats[i].hash, trainer::mny_data::kModCats[i].label)});
            }
            for (std::size_t g = 0; g < MechGroups().size(); ++g) g_mechText.emplace(kMechGroup + static_cast<std::uint32_t>(g), TextEntry{vt, MechGroups()[g].title});
            for (int s = 0; s < kMechSectsN; ++s) for (int k = 0; k < kMechSects[s].n; ++k) g_mechText.emplace(kMechSect + static_cast<std::uint32_t>(s * 256 + k), TextEntry{vt, kMechSects[s].names[k]});
            g_mechText.emplace(kMechCustom, TextEntry{vt, "Custom"});
            g_mechText.emplace(kPlateTop, TextEntry{vt, "License Plate"}), g_mechText.emplace(kPlateTab, TextEntry{vt, "All Plates"});
            for (std::uint32_t t = 0; t < std::size(kMechBtnTabs); ++t) g_mechText.emplace(kMechCustom + 1 + t, TextEntry{vt, kMechBtnTabs[t]});
            for (std::uint32_t g = 0; g < std::size(kForGroups); ++g) g_mechText.emplace(kForGroup + g, TextEntry{vt, kForGroups[g]});
            for (std::uint32_t t = 0; t < std::size(kForTabs); ++t) {
                g_mechText.emplace(kForTab + t, TextEntry{vt, kForTabs[t].title});
                g_mechText.emplace(kForSect + t * 256u + kForGoneSect, TextEntry{vt, "Remove"});
                g_mechText.emplace(kForTabs[t].slot, TextEntry{vt, kForTabs[t].one});
                for (int i = kForTabs[t].first; i < kForTabs[t].first + kForTabs[t].n; ++i) g_mechText.emplace(kForSect + t * 256u + kForParts[i].donor, TextEntry{vt, kForDonors[kForParts[i].donor]});
            }
            g_mechTextOn.store(true, std::memory_order_release);
        }
        int nOwn = 0;
        if (g_mechSectOn.load() && kinds.count(kKindSect) && kinds.count(kKindTiles)) {
            static CatNode slotLike, sectLike;
            slotLike = *kinds[kKindSlot], sectLike = *kinds[kKindSect];
            for (int i = 0; i < kn; ++i) nOwn += MechSplitOwn(k[i], 0, &slotLike, &sectLike);
        }
        std::vector<std::vector<CatNode*>> tabs(MechGroups().size());
        auto* added = g_mechSlots.load() ? new std::vector<unsigned>(*g_mechSlots.load()) : new std::vector<unsigned>();
        int nTabs = 0, nGroups = 0, nSects = 0;
        for (std::size_t i = 0; i < kCats; ++i) {
            const auto& mc = trainer::mny_data::kModCats[i];
            if (mc.hash == 0x975AC445u) continue;
            if (mc.hash == 0x46E7A30Fu || !slots.insert(mc.hash).second) continue;
            const std::size_t g = MechGroupOf(mc.label);
            if (g >= tabs.size()) continue;
            CatNode* leaf = MechNode(kinds[kKindSlot], mc.hash, {});
            std::vector<CatNode*> leaves{leaf}, kids{leaf};
            const int st = g_mechSectOn.load() && kinds.count(kKindSect) && kinds.count(kKindTiles) ? MechSectTab(mc.hash) : -1;
            if (st >= 0) {
                leaves.clear(), kids.clear();
                kids = MechSections(st, kinds[kKindSlot], kinds[kKindSect], nullptr, &leaves);
                nSects += static_cast<int>(kids.size());
            }
            const std::uint32_t with = mc.hash == 0x5FBD8E4Du ? 0x39D5E253u : mc.hash == 0x90C4FF07u ? 0x90FA1F1Du : 0u;
            if (with && byHash.count(with)) {
                const std::uint32_t w[6] = {0x3E1A3EBDu, 0xD3B360C4u, 0u, root, 0u, with};
                for (CatNode* lf : leaves) {
                    auto* inc = new unsigned char[sizeof(w)];
                    std::memcpy(inc, w, sizeof(w));
                    lf->items = inc, lf->ni = lf->ci = 1;
                }
            }
            const bool tiles = g >= kMechStance && kinds.count(kKindTiles);
            tabs[g].push_back(MechNode(kinds[tiles ? kKindTiles : kKindTab], kMechTab + static_cast<std::uint32_t>(i), kids));
            added->push_back(mc.hash), ++nTabs;
        }
        for (auto& t : tabs) std::stable_sort(t.begin(), t.end(), [](const CatNode* a, const CatNode* b) { return MechOrder(trainer::mny_data::kModCats[a->hash - kMechTab].hash) < MechOrder(trainer::mny_data::kModCats[b->hash - kMechTab].hash); });
        std::sort(added->begin(), added->end());
        added->erase(std::unique(added->begin(), added->end()), added->end());
        g_mechSlots.store(added, std::memory_order_release);
        std::unordered_map<CatNode*, std::vector<CatNode*>> more;
        for (std::size_t g = 0; g < tabs.size(); ++g) {
            const auto p = byHash.find(MechGroups()[g].parent);
            if (tabs[g].empty() || p == byHash.end()) continue;
            more[p->second].push_back(MechNode(kinds[kKindGroup], kMechGroup + static_cast<std::uint32_t>(g), tabs[g])), ++nGroups;
        }
        if (const auto perf = byHash.find(0x784F9A50u), top = byHash.find(0x3CCEB8F5u); perf != byHash.end() && top != byHash.end()) {
            const auto leaf = [&](std::uint32_t list, std::uint32_t slot) { CatNode* lf = MechNode(kinds[kKindSlot], list, {}); std::memcpy(lf->meta + 8, &slot, 4); return lf; };
            const auto buttons = [&](std::uint32_t t) { return MechNode(kinds[kKindTab], kMechCustom + 1 + t, {leaf(kMechList | 0xFF00u | t, 0xA239AC32u)}); };
            std::vector<CatNode*> all{buttons(0), buttons(4)};
            int nFor = 0;
            for (std::uint32_t g = 0; g < std::size(kForGroups); ++g) {
                std::vector<CatNode*> in;
                const bool guns = g + 1 == std::size(kForGroups);
                if (guns) in = {buttons(1), buttons(2)};
                for (std::uint32_t t = 0; g_mechSectOn.load() && kinds.count(kKindSect) && kinds.count(kKindTiles) && t < std::size(kForTabs); ++t) {
                    if (kForTabs[t].group != static_cast<int>(g)) continue;
                    std::vector<CatNode*> cars{MechNode(kinds[kKindSect], kForSect + t * 256u + kForGoneSect, {leaf(kMechList | 0xFF00u | (kForGone + t), 0xA239AC32u)})};
                    int was = -1;
                    for (int i = kForTabs[t].first; i < kForTabs[t].first + kForTabs[t].n; ++i) {
                        const int d = kForParts[i].donor;
                        if (d == was) continue;
                        was = d, ++nFor;
                        cars.push_back(MechNode(kinds[kKindSect], kForSect + t * 256u + static_cast<std::uint32_t>(d), {leaf(kForList + t * 256u + static_cast<std::uint32_t>(d), kForTabs[t].slot)}));
                    }
                    in.push_back(MechNode(kinds[kKindTiles], kForTab + t, cars));
                }
                if (!in.empty()) all.push_back(MechNode(kinds[kKindGroup], kForGroup + g, in));
            }
            all.push_back(buttons(3));
            if (g_mechSectOn.load() && kinds.count(kKindSect) && kinds.count(kKindTiles)) {
                std::vector<CatNode*> plates{MechNode(kinds[kKindTiles], kPlateTab, MechSections(kMechSectsN - 1, kinds[kKindSlot], kinds[kKindSect], nullptr, nullptr)), buttons(5)};
                more[top->second].push_back(MechNode(perf->second, kPlateTop, plates));
            }
            more[top->second].push_back(MechNode(perf->second, kMechCustom, all));
            char cb[110];
            std::snprintf(cb, sizeof(cb), "trainer: mechanic custom: %zu entries, %d sections of other cars", all.size(), nFor);
            LogLine(cb);
        }
        for (auto& m : more) {
            CatNode* to = m.first;
            const CatNode was = *to;
            const std::size_t n = to->nk + m.second.size();
            auto** ka = new CatNode*[n];
            std::copy(to->kids, to->kids + to->nk, ka);
            std::copy(m.second.begin(), m.second.end(), ka + to->nk);
            to->kids = ka;
            std::atomic_thread_fence(std::memory_order_release);
            to->nk = to->ck = static_cast<std::uint16_t>(n);
            g_mechKept.push_back({to, was, *to});
        }
        char b[180];
        std::snprintf(b, sizeof(b), "trainer: mechanic new tabs: catalogue %08X: %d tabs in %d new groups, %d sections, %d of the game's own tabs split (it had %zu slots)", root, nTabs, nGroups, nSects, nOwn, slots.size() - nTabs);
        LogLine(b);
    }
}
static void ShopMerge(const std::unordered_map<std::uint32_t, unsigned long long>& cat) {
    static int off = -1;
    if (off < 0) {
        char path[MAX_PATH] = {};
        HMODULE core = GetModuleHandleW(L"shvi_core.dll");
        off = 0;
        if (core && GetModuleFileNameA(core, path, MAX_PATH)) {
            std::string f = path;
            f = f.substr(0, f.find_last_of(char(92)) + 1) + "shopmerge-off.txt";
            if (GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES) off = 1, LogLine("trainer: shop options: merging is OFF (shopmerge-off.txt)");
        }
    }
    CatTreeDump(cat);
    MechTreeSet(true);
    MechTabs(cat);
    wardhook::mechTree = &MechTree;
    MechTreeSet(wardhook::mechMine.load());
    if (off) return;
    const auto top = [&](std::uint32_t h) -> std::vector<CatNode*> {
        const auto it = cat.find(h);
        std::vector<CatNode*> v;
        if (it == cat.end() || !Readable(reinterpret_cast<void*>(it->second), 0x18)) return v;
        CatNode** k = *reinterpret_cast<CatNode***>(it->second + 8);
        const std::uint16_t n = *reinterpret_cast<std::uint16_t*>(it->second + 0x10);
        if (k && n && n < 64 && Readable(k, n * sizeof(void*))) for (int i = 0; i < n; ++i) if (Readable(k[i], sizeof(CatNode))) v.push_back(k[i]);
        return v;
    };
    static const std::uint32_t kPairs[2][2] = {{0x50D3744Eu, 0x1546FB62u}, {0x5552F91Cu, 0x3C360116u}};
    wardhook::shopMode = &ShopMode;
    wardhook::mechFree = &FreeAll;
    Swap(true);
    for (int p = 0; p < 2; ++p) {
        const auto a = top(kPairs[p][0]), b = top(kPairs[p][1]);
        if (a.empty() || b.empty() || (g_shopDone.count(a[0]) && g_shopDone.count(b[0]))) continue;
        for (int side = 0; side < 2; ++side) {
            const auto& to = side ? b : a;
            const auto& from = side ? a : b;
            std::unordered_set<std::uint32_t> have;
            for (CatNode* n : to) NodeIds(n, 0, have);
            const std::size_t before = have.size();
            MergeCount c;
            if (p == 0) {
                MergeNode(to[0], from[0], 0, have, c);
                const auto nails = top(0x817A7937u), body = top(0xE993EC0Du);
                if (!body.empty()) MergeNode(to[0], body[0], 0, have, c);
                if (!nails.empty()) {
                    bool has = false;
                    for (int j = 0; j < to[0]->nk; ++j) has |= to[0]->kids[j] == nails[0];
                    std::unordered_set<std::uint32_t> in;
                    NodeIds(nails[0], 0, in);
                    if (!has && !in.empty()) {
                        AddKids(to[0], {nails[0]}), ++c.tabs;
                        for (std::uint32_t id : in) if (have.insert(id).second) c.ids.push_back(id);
                    }
                }
            } else {
                for (CatNode* f : from) for (CatNode* t : to) if (t->hash == f->hash) { MergeNode(t, f, 0, have, c); break; }
            }
            std::vector<CatNode*> leaves;
            for (CatNode* n : to) Leaves(n, 0, leaves);
            std::unordered_map<unsigned, std::pair<CatNode*, int>> big;
            for (CatNode* l : leaves) {
                if (!Readable(l->items, l->ni * 0x18u)) continue;
                std::unordered_map<unsigned, int> k;
                for (int i = 0; i < l->ni; ++i) if (const unsigned s = cosall::SubOf(*reinterpret_cast<std::uint32_t*>(l->items + i * 0x18))) ++k[s];
                for (auto& e : k) if (e.second > big[e.first].second) big[e.first] = {l, e.second};
            }
            std::unordered_map<CatNode*, std::vector<std::array<unsigned char, 0x18>>> rest;
            int restN = 0;
            for (const auto& cs : vi_cos::kCos) {
                const auto l = big.find(cs.sub);
                if (l == big.end() || !have.insert(cs.id).second) continue;
                std::array<unsigned char, 0x18> e{};
                std::memcpy(e.data(), &cs.id, 4), std::memcpy(e.data() + 4, l->second.first->items + 4, 4);
                rest[l->second.first].push_back(e), c.ids.push_back(cs.id), ++restN;
            }
            int extraN = 0, deadN = 0;
            unsigned char* itemDb = g_base ? *reinterpret_cast<unsigned char**>(g_base + 0x0ABB9AA8u) : nullptr;
            const bool dbOk = itemDb && Readable(itemDb, 0x58) && CostEntry(itemDb, 0x8FFBF352u);
            for (const auto& cs : vi_cos::kCosExtra) {
                if (!dbOk || !CostEntry(itemDb, cs.id)) { ++deadN; continue; }
                const auto l = big.find(cs.sub);
                if (l == big.end() || !have.insert(cs.id).second) continue;
                std::array<unsigned char, 0x18> e{};
                std::memcpy(e.data(), &cs.id, 4), std::memcpy(e.data() + 4, l->second.first->items + 4, 4);
                rest[l->second.first].push_back(e), c.ids.push_back(cs.id), ++extraN;
            }
            restN += extraN;
            {
                char d[140];
                std::snprintf(d, sizeof(d), "trainer: shop options: %d extra ids left out, not items of this game build (item table %s)", deadN, dbOk ? "read" : "NOT READABLE");
                LogLine(d);
            }
            for (auto& e : rest) AddItems(e.first, e.second);
            cosall::NoteAdded(c.ids);
            {
                auto* v = g_shopIds.load() ? new std::vector<unsigned>(*g_shopIds.load()) : new std::vector<unsigned>();
                v->insert(v->end(), have.begin(), have.end());
                std::sort(v->begin(), v->end());
                v->erase(std::unique(v->begin(), v->end()), v->end());
                g_shopIds.store(v, std::memory_order_release);
            }
            char m[220];
            std::snprintf(m, sizeof(m), "trainer: shop options: catalogue %08X had %zu, now %zu (%d into its own tabs, %d whole tabs added, %d that no shop lists)",
                          kPairs[p][side], before, have.size(), c.items, c.tabs, restN);
            LogLine(m);
        }
        g_shopDone.insert(a[0]), g_shopDone.insert(b[0]);
        g_shopsMerged.store(true);
        for (auto& e : g_kept) if (Readable(e.first, sizeof(CatNode))) e.second.full = *e.first;
    }
    Swap(wardhook::shopScreen.load() != 0);
    Free(wardhook::shopScreen.load() != 0);
}
