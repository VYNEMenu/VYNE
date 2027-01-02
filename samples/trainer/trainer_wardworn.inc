static NativeFn g_guidOfOrig = nullptr, g_invItemOrig = nullptr;
using KitOnFn = std::uint32_t* (__fastcall*)(unsigned long long outfit, std::uint32_t kit);
static KitOnFn g_kitOnOrig = nullptr;
static thread_local int t_kitOn = 0;
static std::atomic<unsigned> g_wornYes{0};
constexpr std::uint64_t kWornHi = 0x56594E4557415244ull, kWornLo = 0x56594E45ull << 32;
static std::uint32_t* __fastcall KitOnHook(unsigned long long outfit, std::uint32_t kit) {
    std::uint32_t* r = g_kitOnOrig(outfit, kit);
    if (t_kitOn == 1 && r) t_kitOn = 2;
    return r;
}
static bool PedWearsKitOn(unsigned id, unsigned long long lo, unsigned long long hi) {
    unsigned long long size = 0;
    static unsigned char* base = vicat::TitleBase(&size);
    if (!base || !g_kitOnOrig) return false;
    alignas(16) std::uint64_t none[4] = {}, ped[4] = {}, ans[4] = {};
    WardCtx p{};
    p.args = none, p.ret = ped;
    if (lo || hi) ped[0] = lo, ped[1] = hi;
    else reinterpret_cast<NativeFn>(base + 0x04504480u)(&p);
    if (!ped[0] && !ped[1]) return false;
    alignas(16) std::uint64_t a[4] = {ped[0], ped[1], id, 0};
    WardCtx k{};
    k.args = a, k.ret = ans, k.argc = 3;
    t_kitOn = 1;
    reinterpret_cast<NativeFn>(base + 0x03E86040u)(&k);
    const bool on = t_kitOn == 2;
    t_kitOn = 0;
    return on;
}
static int KitPartsOf(unsigned id, unsigned char* rec80, unsigned* parts2, int maxParts) {
    static constexpr unsigned char kKit[10] = {0x0f, 0xb6, 0xc1, 0x48, 0x8d, 0x0c, 0x40, 0xc1, 0xe1, 0x04};
    unsigned long long size = 0;
    auto* const base = reinterpret_cast<unsigned char*>(vicat::TitleBase(&size));
    if (!id || !base || size < 0x03E479C0u || std::memcmp(base + 0x03E479A0u, kKit, 10) != 0) return -1;
    void* const k = reinterpret_cast<void*(__fastcall*)(unsigned, unsigned)>(base + 0x03E479A0u)(0, id);
    unsigned n = 0;
    unsigned long long at = 0;
    if (!k || !vicat::SnapRead(rec80, reinterpret_cast<unsigned long long>(k), 80)) return -1;
    std::memcpy(&n, rec80 + 60, 4), std::memcpy(&at, rec80 + 64, 8);
    if (n > 64 || !at) return 0;
    if (static_cast<int>(n) > maxParts) n = static_cast<unsigned>(maxParts);
    return n && vicat::SnapRead(parts2, at, 8ull * n) ? static_cast<int>(n) : 0;
}
static bool PedWearsKit(unsigned id) { return PedWearsKitOn(id, 0, 0); }
static bool SelectAsks() {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 8; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h == 0x08D17348u && q[0] - code >= 0x983DF7ull && q[0] - code < 0x983E10ull) return true;
        }
    }
    return false;
}
static bool RowIsDrawn() {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 10; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h == 0x08D17348u && q[0] - code >= 0x6804D8ull && q[0] - code < 0x6812E5ull) return true;
        }
    }
    return false;
}
static std::atomic<unsigned long long> g_shopInv{0};
struct ShopEqAsk { std::uint64_t q[3], slot; };
static std::mutex g_askMx;
static unsigned g_askOpen = 0;
static std::unordered_map<unsigned, ShopEqAsk> g_ask;
static int ShopEquippedAs(unsigned id) {
    const unsigned long long inv = g_shopInv.load(std::memory_order_relaxed);
    if (!inv || !g_guidOfOrig || !g_invItemOrig) return -1;
    ShopEqAsk k{};
    {
        std::lock_guard<std::mutex> g(g_askMx);
        if (g_askOpen != wardhook::shopOpens.load()) return -1;
        const auto it = g_ask.find(id);
        if (it == g_ask.end()) return -1;
        k = it->second;
    }
    alignas(16) std::uint64_t parent[4] = {k.q[0], k.q[1], k.q[2], 0}, guid[2] = {}, ans[4] = {}, item[8] = {};
    alignas(16) std::uint64_t a[6] = {inv, reinterpret_cast<std::uint64_t>(parent), id, k.slot, reinterpret_cast<std::uint64_t>(guid), 0};
    WardCtx p{};
    p.args = a, p.ret = ans, p.argc = 5;
    g_guidOfOrig(&p);
    if (!(ans[0] & 0xFF) || (!guid[0] && !guid[1])) return 0;
    alignas(16) std::uint64_t b[4] = {inv, reinterpret_cast<std::uint64_t>(guid), reinterpret_cast<std::uint64_t>(item), 0}, ans2[4] = {};
    WardCtx q{};
    q.args = b, q.ret = ans2, q.argc = 4;
    g_invItemOrig(&q);
    return (ans2[0] & 0xFF) && (reinterpret_cast<const unsigned char*>(item)[0x28] & 1) ? 1 : 0;
}
static bool ShopEquipped(unsigned id) {
    if (const int k = ShopEquippedAs(id); k >= 0) return k == 1;
    const unsigned long long inv = g_shopInv.load(std::memory_order_relaxed);
    if (!inv || !g_guidOfOrig || !g_invItemOrig) return false;
    alignas(16) std::uint64_t parent[2] = {}, guid[2] = {}, ans[4] = {}, item[8] = {};
    alignas(16) std::uint64_t a[6] = {inv, reinterpret_cast<std::uint64_t>(parent), id, 0xA1212100u, reinterpret_cast<std::uint64_t>(guid), 0};
    WardCtx p{};
    p.args = a, p.ret = ans, p.argc = 5;
    g_guidOfOrig(&p);
    if (!(ans[0] & 0xFF) || (!guid[0] && !guid[1])) return false;
    alignas(16) std::uint64_t b[4] = {inv, reinterpret_cast<std::uint64_t>(guid), reinterpret_cast<std::uint64_t>(item), 0}, ans2[4] = {};
    WardCtx q{};
    q.args = b, q.ret = ans2, q.argc = 4;
    g_invItemOrig(&q);
    return (ans2[0] & 0xFF) && (reinterpret_cast<const unsigned char*>(item)[0x28] & 1);
}
#include "trainer_makeup_parts.inc"
static NativeFn g_insOrig = nullptr, g_fitOrig = nullptr, g_fit2Orig = nullptr;
static bool IsMakeupPart(unsigned id) { return std::binary_search(std::begin(kMakeupParts), std::end(kMakeupParts), id); }
static int MakeupPicked() {
    int r = -1;
    for (unsigned id : kMakeupItems)
        if (const int k = ShopEquippedAs(id); k == 1) return 1;
        else if (k == 0) r = 0;
    return r;
}
static void NoteTile(void* ctx) {
    if (!wardhook::shopScreen.load(std::memory_order_relaxed)) return;
    unsigned long long c = 0, a[2] = {};
    if (!vicat::SnapRead(&c, reinterpret_cast<unsigned long long>(ctx), 8) || !vicat::SnapRead(a, c, 16)) return;
    const unsigned id = static_cast<unsigned>(a[1]);
    if (id == 0x6365BFD8u) wardhook::nailsOff.store(GetTickCount64());
    if (!id || !wardtabs::ShopItem(id)) return;
    if (auto* const hair = wardhook::hairNote.load()) hair(id);
    if (wardhook::shopMale.load(std::memory_order_relaxed)) {
        static std::atomic<unsigned> last{0};
        if (last.exchange(id) != id && vicat::ItemSub(id) == 0x2610E645u) {
            if (auto* const note = wardhook::nailNote.load()) note(id);
        }
    }
    if (wardhook::shopTile.exchange(id) != id || !wardhook::shopTileAt.load()) wardhook::shopTileAt.store(GetTickCount64());
}
namespace nailfit {
constexpr unsigned long long kFrom[5] = {0x3B4A10026703829Eull, 0x12FD4A6FD6527DD9ull, 0xFCBA55F5224DBB65ull, 0xC62E67EFF25900F4ull, 0xC5459433D0EE50B4ull};
constexpr unsigned long long kMan = 0xF8148B4D385EF797ull;
constexpr int kMax = 400;
static std::atomic<unsigned> ids[kMax];
static std::atomic<int> n{0}, swapped{0};
static std::atomic<bool> man{false};
struct Done { unsigned long long at, was; };
static std::mutex mu;
static std::vector<Done> done;
static unsigned worn = 0;
static unsigned char* base = nullptr;
using AddFn = unsigned long long(__fastcall*)(unsigned char store, void* rec, void* a, void* b);
static AddFn addOrig = nullptr;
static bool Has(unsigned id) {
    const int k = n.load(std::memory_order_acquire);
    for (int i = 0; i < k; ++i) if (ids[i].load(std::memory_order_relaxed) == id) return true;
    return false;
}
static void Note(unsigned id) {
    std::lock_guard<std::mutex> l(mu);
    const int k = n.load();
    if (Has(id) || k >= kMax) return;
    ids[k].store(id), n.store(k + 1, std::memory_order_release);
}
static bool Cas(unsigned long long at, unsigned long long is, unsigned long long to) {
    __try { return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(at), static_cast<LONG64>(to), static_cast<LONG64>(is)) == static_cast<LONG64>(is); }
    __except (1) { return false; }
}
static unsigned long long Record(unsigned id) {
    unsigned long long st = 0, rec = 0, grp = 0;
    unsigned groups = 0;
    if (!vicat::QuietRead(&st, reinterpret_cast<unsigned long long>(base) + 0x0AB566C0u, 8) || !st || !vicat::QuietRead(&rec, st + 0x10, 8) || !vicat::QuietRead(&groups, st + 0x18, 4) ||
        !vicat::QuietRead(&grp, st + 0x20, 8) || !rec || !grp || !groups || groups > 0x100000u || (groups & (groups - 1))) return 0;
    for (unsigned g = (id >> 7) & (groups - 1), tries = 0; tries < groups; g = (g + 1) & (groups - 1), ++tries) {
        unsigned char b[0xD0];
        if (!vicat::QuietRead(b, grp + g * 0xD0ull, sizeof(b))) return 0;
        bool gap = false;
        for (int i = 0; i < 16; ++i) {
            gap |= b[i] == 0x80;
            unsigned key = 0, at = 0;
            std::memcpy(&key, b + 16 + 12 * i, 4), std::memcpy(&at, b + 20 + 12 * i, 4);
            if (!(b[i] & 0x80) && key == id) return rec + at * 0x58ull;
        }
        if (gap) return 0;
    }
    return 0;
}
static int Fit(unsigned id) {
    const unsigned long long r = Record(id);
    unsigned head[3] = {};
    unsigned long long parts = 0;
    if (!r || !vicat::QuietRead(head, r, 12) || head[0] != id || !head[2] || head[2] > 16 || !vicat::QuietRead(&parts, r + 0x10, 8) || !parts) return 0;
    int k = 0;
    for (unsigned i = 0; i < head[2]; ++i) {
        const unsigned long long at = parts + 184ull * i + 8;
        unsigned long long m[4] = {};
        if (!vicat::QuietRead(m, at, sizeof(m))) break;
        for (unsigned long long f : kFrom) if (m[0] == f && Cas(at, f, kMan)) {
            { std::lock_guard<std::mutex> l(mu); done.push_back({at, f}); }
            ++k;
            if (swapped.fetch_add(1) < 12) {
                char b[170];
                std::snprintf(b, sizeof(b), "trainer: nails: %08X now on Jason's own nail shape (was %016llX, look %016llX %016llX %016llX)", id, f, m[1], m[2], m[3]);
                shvi::api()->log(b);
            }
            break;
        }
    }
    return k;
}
static void (*hairAdd)(unsigned id) = nullptr;
static unsigned long long __fastcall AddHook(unsigned char store, void* rec, void* a, void* b) {
    unsigned hid = 0;
    if (store == 0 && hairAdd && vicat::QuietRead(&hid, reinterpret_cast<unsigned long long>(rec), 4)) hairAdd(hid); else hid = 0;
    const unsigned long long r = addOrig(store, rec, a, b);
    if (hid) hairAdd(hid);
    if (store == 0 && n.load(std::memory_order_acquire) && man.load(std::memory_order_relaxed)) {
        unsigned id = 0;
        if (vicat::QuietRead(&id, reinterpret_cast<unsigned long long>(rec), 4) && Has(id)) Fit(id);
    }
    return r;
}
static std::string File() {
    char p[MAX_PATH] = {};
    GetModuleFileNameA(GetModuleHandleA("shvi_core.dll"), p, MAX_PATH);
    std::string f = p;
    return f.substr(0, f.find_last_of(char(92)) + 1) + "trainer_nails.txt";
}
static void Tick(bool isMan, unsigned long long lo, unsigned long long hi) {
    if (!base) return;
    static bool first = true;
    if (first) {
        first = false;
        if (FILE* f = std::fopen(File().c_str(), "r")) { if (std::fscanf(f, "%x", &worn) != 1) worn = 0; std::fclose(f); }
        if (worn) Note(worn);
    }
    if (man.exchange(isMan) != isMan && !isMan) {
        std::lock_guard<std::mutex> l(mu);
        int k = 0;
        for (const Done& d : done) k += Cas(d.at, kMan, d.was);
        if (!done.empty()) shvi::api()->log(("trainer: nails: " + std::to_string(k) + " of " + std::to_string(done.size()) + " back to the game's own shape").c_str());
        done.clear();
    }
    if (!isMan) return;
    static int turn = 0;
    if (worn) Fit(worn);
    for (int j = 0, k = n.load(); j < 6 && j < k; ++j) Fit(ids[turn++ % k].load());
    if (wardhook::shopScreen.load()) return;
    static int at = 0;
    for (int j = 0, k = n.load(); j < 2 && k; ++j) {
        const unsigned id = ids[at++ % k].load();
        if (id == worn || !PedWearsKitOn(id, lo, hi)) continue;
        worn = id;
        if (FILE* f = std::fopen(File().c_str(), "w")) std::fprintf(f, "%08X\n", id), std::fclose(f);
        break;
    }
}
static void Install(unsigned char* b) {
    static constexpr unsigned char kHead[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68};
    unsigned char* p = b + 0x03E4A090u;
    const bool ok = std::memcmp(p, kHead, sizeof(kHead)) == 0 && MH_CreateHook(p, reinterpret_cast<void*>(&AddHook), reinterpret_cast<void**>(&addOrig)) == MH_OK && vyhook::On(p) == MH_OK;
    if (ok) base = b, wardhook::nailTick = &Tick;
    shvi::api()->log(ok ? "trainer: nails for Jason: ok" : "trainer: nails for Jason: FAILED (other game build)");
}
}
#include "trainer_hairfit.inc"
static void InsertHook(void* ctx) {
    NoteTile(ctx);
    g_insOrig(ctx);
}
static void FitWith(void* ctx, NativeFn orig) {
    NoteTile(ctx);
    orig(ctx);
}
static void FitHook(void* ctx) { FitWith(ctx, g_fitOrig); }
static void Fit2Hook(void* ctx) { FitWith(ctx, g_fit2Orig); }
static void GuidOfHook(void* ctx) {
    unsigned long long c[2] = {}, a[5] = {};
    const bool live = wardhook::unlockOn.load(std::memory_order_relaxed) >= 0 && vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(a, c[0], 40);
    g_guidOfOrig(ctx);
    if (wardhook::shopScreen.load(std::memory_order_relaxed)) {
        unsigned long long sc = 0, sa[3] = {};
        if (vicat::SnapRead(&sc, reinterpret_cast<unsigned long long>(ctx), 8) && vicat::SnapRead(sa, sc, 24) && static_cast<unsigned>(sa[0]) && wardtabs::ShopItem(static_cast<unsigned>(sa[2])))
{
            unsigned long long q[5] = {};
            ShopEqAsk k{};
            g_shopInv.store(sa[0], std::memory_order_relaxed);
            if (vicat::SnapRead(q, sc, 32) && vicat::SnapRead(k.q, q[1], 24)) {
                k.slot = q[3];
                const unsigned id = static_cast<unsigned>(q[2]);
                {
                    std::lock_guard<std::mutex> g(g_askMx);
                    if (const unsigned n = wardhook::shopOpens.load(); g_askOpen != n) g_askOpen = n, g_ask.clear();
                    g_ask[id] = k;
                }
                static std::atomic<unsigned> on{0};
                if (std::binary_search(std::begin(kMakeupItems), std::end(kMakeupItems), id)) {
                    const bool is = ShopEquippedAs(id) == 1;
                    unsigned was = on.load();
                    if ((is && was != id) || (!is && was == id)) {
                        on.store(is ? id : 0);
                        char mb[120];
                        std::snprintf(mb, sizeof(mb), "trainer: makeup %08X %s (slot %llX)", id, is ? "is picked" : "was taken off", static_cast<unsigned long long>(k.slot));
                        shvi::api()->log(mb);
                    }
                }
            }
        }
    }
    if (!live) return;
    const unsigned id = static_cast<unsigned>(a[2]);
    unsigned r = 0;
    if (!WardIdLive(id) || !vicat::SnapRead(&r, c[1], 4) || (r & 0xFF) || !PedWearsKit(id)) return;
    if (!RowIsDrawn()) {
        if (!SelectAsks()) return;
        char tb[96];
        std::snprintf(tb, sizeof(tb), "trainer: wardrobe: %08X is on and was pressed, take-off asked", id);
        shvi::api()->log(tb);
    }
    const std::uint64_t g[2] = {kWornLo | id, kWornHi}, yes = 1;
    vicat::SnapWrite(a[4], g, 16), vicat::SnapWrite(c[1], &yes, 8);
    g_wornYes.fetch_add(1, std::memory_order_relaxed);
}
static void InvItemHook(void* ctx) {
    unsigned long long c[2] = {}, a[3] = {}, g[2] = {};
    if (wardhook::unlockOn.load(std::memory_order_relaxed) >= 0 && vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(a, c[0], 24) &&
        vicat::SnapRead(g, a[1], 16) && g[1] == kWornHi && (g[0] >> 32) == 0x56594E45ull) {
        unsigned char out[0x40] = {};
        const unsigned id = static_cast<unsigned>(g[0]);
        const std::uint64_t yes = 1;
        std::memcpy(out, g, 16), std::memcpy(out + 0x10, &id, 4), out[0x28] = 1;
        vicat::SnapWrite(a[2], out, sizeof(out)), vicat::SnapWrite(c[1], &yes, 8);
        return;
    }
    g_invItemOrig(ctx);
}
using TxUnlockFn = bool (*)(std::uint32_t id, const std::uint8_t* flag, void* tx);
static TxUnlockFn g_txUnlockOrig = nullptr;
static std::atomic<int> g_txPassed{0};
static std::atomic<unsigned> g_bought[32], g_boughtAt{0};
static bool ShopBought(unsigned id) { for (const auto& b : g_bought) if (b.load() == id) return true; return false; }
static bool TxUnlockHook(std::uint32_t id, const std::uint8_t* flag, void* tx) {
    const bool ok = g_txUnlockOrig(id, flag, tx);
    if (wardhook::shopScreen.load(std::memory_order_relaxed)) g_bought[g_boughtAt.fetch_add(1) % std::size(g_bought)].store(id);
    if (ok) return ok;
    if (wardhook::gunShop.load(std::memory_order_relaxed)) {
        if (flag) for (auto& s : wardhook::gsSold) { unsigned none = 0; if (s.load(std::memory_order_relaxed) == id || s.compare_exchange_strong(none, id)) break; }
        return true;
    }
    if (!wardhook::shopScreen.load(std::memory_order_relaxed)) return ok;
    g_txPassed.fetch_add(1, std::memory_order_relaxed);
    return true;
}
static void TxUnlockInstall(unsigned char* base) {
    static constexpr unsigned char kHead[15] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x35};
    unsigned char* p = base + 0x02EC3CA0u;
    const bool ok = std::memcmp(p, kHead, sizeof(kHead)) == 0 && MH_CreateHook(p, reinterpret_cast<void*>(&TxUnlockHook), reinterpret_cast<void**>(&g_txUnlockOrig)) == MH_OK &&
                    vyhook::On(p) == MH_OK;
    shvi::api()->log(ok ? "trainer: shop purchase lock test hook: ok" : "trainer: shop purchase lock test hook: FAILED (bytes differ)");
}
static void WornInstall(unsigned char* base) {
    TxUnlockInstall(base);
    nailfit::Install(base);
    hairfit::Install(base);
    nailfit::hairAdd = &hairfit::OnAdd;
    wardhook::hairNote.store(&hairfit::Note);
    wardhook::hairTick = &hairfit::Tick;
    wardhook::nailNote.store(&nailfit::Note);
    wardhook::kitParts = &KitPartsOf;
    wardhook::pedWearsKitOn = &PedWearsKitOn;
    wardhook::pedWearsKit = &PedWearsKit;
    static constexpr unsigned char kNat[9] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x83, 0x79, 0x10};
    static constexpr unsigned char kPed[10] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x30, 0x83, 0x79, 0x10}, kKit[10] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x40, 0x83, 0x79, 0x10};
    static constexpr unsigned char kOn[16] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x44, 0x8b, 0xb1, 0x60, 0x01};
    const auto put = [&](unsigned rva, const unsigned char* head, std::size_t n, void* fn, void** orig) {
        unsigned char* p = base + rva;
        return std::memcmp(p, head, n) == 0 && MH_CreateHook(p, fn, orig) == MH_OK && vyhook::On(p) == MH_OK;
    };
    const auto same = [&](unsigned rva, const unsigned char* head, std::size_t n) { return base[rva] == 0xE9 || std::memcmp(base + rva, head, n) == 0; };
    const bool okPed = same(0x04504480u, kPed, 10), okKit = same(0x03E86040u, kKit, 10);
    const bool ok = okPed && okKit &&
                    put(0x03997F50u, kOn, 16, reinterpret_cast<void*>(&KitOnHook), reinterpret_cast<void**>(&g_kitOnOrig)) &&
                    put(0x03E8A4B0u, kNat, 9, reinterpret_cast<void*>(&InvItemHook), reinterpret_cast<void**>(&g_invItemOrig)) &&
                    put(0x03E8A200u, kNat, 9, reinterpret_cast<void*>(&GuidOfHook), reinterpret_cast<void**>(&g_guidOfOrig));
    char wb[140];
    std::snprintf(wb, sizeof(wb), "trainer: wardrobe wearing hooks: %s (ped %d kit %d kiton %d invitem %d guid %d)", ok ? "ok" : "FAILED", okPed, okKit, g_kitOnOrig != nullptr, g_invItemOrig != nullptr, g_guidOfOrig != nullptr);
    shvi::api()->log(wb);
    static constexpr unsigned char kF1[9] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10}, kF2[9] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x48, 0x83, 0x79, 0x10};
    const bool m1 = ok && put(0x03E82810u, kNat, 9, reinterpret_cast<void*>(&InsertHook), reinterpret_cast<void**>(&g_insOrig)),
               m2 = ok && put(0x03E84630u, kF1, 9, reinterpret_cast<void*>(&FitHook), reinterpret_cast<void**>(&g_fitOrig)),
               m3 = ok && put(0x03E845B0u, kF2, 9, reinterpret_cast<void*>(&Fit2Hook), reinterpret_cast<void**>(&g_fit2Orig));
    wardhook::makeupPart = &IsMakeupPart, wardhook::makeupPicked = &MakeupPicked;
    wardhook::shopEquipped = &ShopEquippedAs, wardhook::shopBought = &ShopBought;
    std::snprintf(wb, sizeof(wb), "trainer: Jason makeup hooks: insert %d fit %d fit2 %d", m1, m2, m3);
    shvi::api()->log(wb);
}
static bool KitPassesCounter(unsigned id) {
    unsigned long long size = 0;
    static unsigned char* base = vicat::TitleBase(&size);
    static constexpr unsigned char kHead[17] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x28, 0x89, 0xcd, 0x44, 0x89, 0xc1};
    if (!base || std::memcmp(base + 0x03E46150u, kHead, sizeof(kHead))) return true;
    std::uint32_t v[64] = {};
    struct { std::uint32_t cap, n; std::uint32_t* at; } s{64, 0, v};
    reinterpret_cast<unsigned char (__fastcall*)(unsigned, unsigned long long, unsigned, void*)>(base + 0x03E46150u)(0, id, 0x2F77D9u, &s);
    bool good = false;
    for (std::uint32_t i = 0; i < s.n && i < 64 && s.at; ++i) {
        if (s.at[i] == 0xC3A39A9Fu) return false;
        good |= s.at[i] == 0x8C5D7531u || s.at[i] == 0x70DDE480u || s.at[i] == 0x714F955Au;
    }
    return good;
}
static std::atomic<unsigned> g_goodKit{0}, g_propForced{0};
static void KitPropsAnswer(void* ctx, NativeFn orig) {
    unsigned long long c[2] = {}, a[3] = {};
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !vicat::SnapRead(a, c[0], 24) || static_cast<unsigned>(a[1]) != 0x2F77D9u) return;
    const unsigned id = static_cast<unsigned>(a[0]);
    if (KitPassesCounter(id)) { g_goodKit.store(id, std::memory_order_relaxed); return; }
    if (!WardIdLive(id)) return;
    unsigned good = g_goodKit.load(std::memory_order_relaxed);
    if (!good) {
        const auto* v = g_wardIds.load(std::memory_order_acquire);
        for (std::size_t i = 0; v && i < v->size() && i < 400 && !good; ++i) if (KitPassesCounter((*v)[i])) good = (*v)[i];
        if (!good) return;
        g_goodKit.store(good, std::memory_order_relaxed);
    }
    const unsigned long long want = good;
    vicat::SnapWrite(c[0], &want, 8);
    orig(ctx);
    vicat::SnapWrite(c[0], &a[0], 8);
    g_propForced.fetch_add(1, std::memory_order_relaxed);
}
