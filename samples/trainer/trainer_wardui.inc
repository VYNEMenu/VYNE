struct UiRow { std::uint32_t id, z0, id2, z1; unsigned char* labels; std::uint16_t nl, cl; std::uint32_t z2; unsigned char* images; std::uint16_t ni, ci; std::uint32_t z3; };
static_assert(sizeof(UiRow) == 48, "ui row is 48 bytes");
struct UiExtra { std::uint32_t donor = 0, swatch = 0, title = 0, variant = 0; };
static std::atomic<const std::unordered_map<std::uint32_t, UiExtra>*> g_ui{nullptr};
static std::vector<std::string> g_ownWords;
static std::atomic<unsigned> g_uiServed{0};
using UiFn = long long (__fastcall*)(std::uint32_t, unsigned char*);
using SwatchFn = void* (__fastcall*)(std::uint32_t);
static UiFn o_ui = nullptr;
static SwatchFn o_sw1 = nullptr, o_sw2 = nullptr;
static std::atomic<const std::unordered_map<std::uint32_t, UiExtra>*> g_mechUi{nullptr};
static const UiExtra* UiOf(std::uint32_t id) {
    if ((id >> 24) == 0x5Du)
        if (const auto* mm = g_mechUi.load(std::memory_order_acquire))
            if (const auto mi = mm->find(id); mi != mm->end()) return &mi->second;
    const auto* m = g_ui.load(std::memory_order_acquire);
    if (!m) return nullptr;
    const auto it = m->find(id);
    return it == m->end() ? nullptr : &it->second;
}
static long long __fastcall D_ui(std::uint32_t id, unsigned char* out) {
    const UiExtra* x = UiOf(id);
    if (!x) return o_ui(id, out);
    const long long r = o_ui(x->donor, out);
    if (*reinterpret_cast<std::uint32_t*>(out) != x->donor) return r;
    *reinterpret_cast<std::uint32_t*>(out) = id;
    g_uiServed.fetch_add(1, std::memory_order_relaxed);
    if ((id >> 24) == 0x5Du && x->title) if (unsigned char* t = *reinterpret_cast<unsigned char**>(out + 16)) {
        const std::uint32_t tn = *reinterpret_cast<std::uint32_t*>(t + 8), ts = *reinterpret_cast<std::uint32_t*>(t + 16);
        for (std::uint32_t i = 0; ts == 8 && tn <= 32 && i < tn; ++i) {
            auto* e = reinterpret_cast<std::uint32_t*>(t + 40 + i * ts);
            if (e[1] == 0x00DCA6E6u || e[1] == 0x73186832u || e[1] == 0x1E32A1BBu) e[0] = x->title;
        }
    }
    unsigned char* arr = *reinterpret_cast<unsigned char**>(out + 8);
    if (!arr) return r;
    const std::uint32_t n = *reinterpret_cast<std::uint32_t*>(arr + 8), step = *reinterpret_cast<std::uint32_t*>(arr + 16);
    if (n > 32 || step != 24) return r;
    for (std::uint32_t i = 0; i < n; ++i) {
        unsigned char* e = arr + 40 + i * step;
        const std::uint32_t kind = *reinterpret_cast<std::uint32_t*>(e);
        const std::uint32_t* own = kind == 0x00DCA6E6u ? (x->title ? &x->title : nullptr) : kind == 0x73186832u || (kind == 0x1E32A1BBu && (id >> 24) == 0x5Du) ? &x->variant : nullptr;
        if (!own) continue;
        *reinterpret_cast<const std::uint32_t**>(e + 8) = own;
        *reinterpret_cast<std::uint32_t*>(e + 16) = 0x00010001u;
    }
    return r;
}
using TileFn = void (__fastcall*)(std::uint32_t*);
static TileFn o_tile = nullptr;
static std::atomic<int> g_tileTurn{0};
static std::atomic<unsigned> g_tilesTurned{0};
static thread_local bool t_tile = false;
static void* TurnedTile(void* r) {
    if (!t_tile || !r) return r;
    static thread_local unsigned char e[32], layer[88];
    std::memcpy(e, r, 32);
    const unsigned char* l = *reinterpret_cast<unsigned char**>(e + 16);
    if (!l) return r;
    std::memcpy(layer, l, 88);
    *reinterpret_cast<std::uint32_t*>(layer + 0x44) ^= 0x88u;
    *reinterpret_cast<unsigned char**>(e + 16) = layer;
    g_tilesTurned.fetch_add(1, std::memory_order_relaxed);
    return e;
}
static void __fastcall D_tile(std::uint32_t* a) {
    const bool was = t_tile;
    t_tile = g_tileTurn.load(std::memory_order_acquire) == 1;
    o_tile(a);
    t_tile = was;
}
static DWORD WINAPI TileLook(void*) {
    wchar_t f[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, f, MAX_PATH);
    wchar_t* cut = std::wcsrchr(f, L'\\');
    if (!cut || cut - f > MAX_PATH - 20) return 0;
    wcscpy_s(cut + 1, static_cast<std::size_t>(f + MAX_PATH - cut - 1), L"shaders.bin");
    const HANDLE h = CreateFileW(f, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER size{};
    int got = 0;
    if (h != INVALID_HANDLE_VALUE && GetFileSizeEx(h, &size) && size.QuadPart > 0) {
        static const unsigned char want[3][20] = {
            {0x44, 0x58, 0x42, 0x43, 0x8f, 0x94, 0xec, 0x9b, 0xee, 0x9e, 0xc8, 0xa3, 0x49, 0x68, 0x12, 0x88, 0x42, 0xe2, 0xb4, 0x92},
            {0x44, 0x58, 0x42, 0x43, 0xdf, 0x67, 0x64, 0xb3, 0xc9, 0x95, 0x9d, 0x08, 0x92, 0x05, 0x78, 0xae, 0x51, 0x61, 0x62, 0x0a},
            {0x44, 0x58, 0x42, 0x43, 0x23, 0x6d, 0x82, 0x4d, 0xda, 0xa2, 0x15, 0x36, 0x2f, 0xd2, 0xe7, 0xc9, 0x51, 0x5b, 0x5c, 0xa4}};
        static const long long at[3] = {33194080, 65707952, 6146112};
        const auto read = [&](long long where, unsigned char* to, DWORD n) -> DWORD {
            OVERLAPPED o{};
            o.Offset = static_cast<DWORD>(where), o.OffsetHigh = static_cast<DWORD>(where >> 32);
            DWORD r = 0;
            return ReadFile(h, to, n, &r, &o) ? r : 0;
        };
        unsigned char b[20];
        for (int i = 0; i < 3; ++i) got += read(at[i], b, 20) == 20 && !std::memcmp(b, want[i], 20);
        if (got < 3) {
            got = 0;
            bool have[3] = {};
            std::vector<unsigned char> buf(4u << 20);
            for (long long p = 0; p < size.QuadPart && got < 3; p += static_cast<long long>(buf.size()) - 64) {
                const DWORD n = read(p, buf.data(), static_cast<DWORD>(buf.size()));
                for (DWORD k = 0; k + 20 <= n; k += 4)
                    if (*reinterpret_cast<const std::uint32_t*>(buf.data() + k) == 0x43425844u)
                        for (int i = 0; i < 3; ++i) if (!have[i] && !std::memcmp(buf.data() + k, want[i], 20)) have[i] = true, ++got;
                if (n < buf.size()) break;
            }
        }
    }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    g_tileTurn.store(got == 3 ? 1 : 2, std::memory_order_release);
    char t[160];
    std::snprintf(t, sizeof(t), "trainer: shop tiles: %d of cnf's 3 tile programs read the colour switch backwards: %s", got, got == 3 ? "the menu turns it back" : "nothing to do");
    LogLine(t);
    return 0;
}
static void* __fastcall D_sw1(std::uint32_t id) {
    void* r = o_sw1(id);
    if (r) return TurnedTile(r);
    const UiExtra* x = UiOf(id);
    return x && x->swatch ? TurnedTile(o_sw1(x->swatch)) : nullptr;
}
static void* __fastcall D_sw2(std::uint32_t id) {
    void* r = o_sw2(id);
    if (r) return r;
    const UiExtra* x = UiOf(id);
    return x && x->swatch ? o_sw2(x->swatch) : nullptr;
}
static std::string NiceType(const std::string& t) {
    struct N { const char* key; const char* words; };
    static const N whole[] = {{"maskstactical", "Tactical Mask"}, {"masksdiving", "Diving Mask"}, {"masksmasquerade", "Masquerade Mask"}, {"masksnovelty", "Novelty Mask"},
        {"masksrespirator", "Respirator"}, {"bagstrapbackpack", "Backpack Straps"}, {"bagstrapcanvas", "Canvas Bag Strap"}, {"bagstraptote", "Tote Bag Strap"},
        {"backpacktank", "Tank Backpack"}, {"armortorsolaw", "Police Body Armor"}, {"armortorsoswat", "SWAT Body Armor"}, {"towelneck", "Neck Towel"}, {"tagname", "Name Tag"},
        {"lightssports", "Sports Light"}, {"headphonesinner", "Earphones"}, {"hairaccsband", "Hair Band"}, {"gunstrapswoven", "Gun Strap"}, {"holsterslegtactical", "Leg Holster"},
        {"wrapbalaclava", "Balaclava"}, {"wrapbandana", "Bandana"}, {"gogglestech", "Tech Goggles"}, {"glovessports", "Sports Gloves"}, {"gloveschemical", "Chemical Gloves"}};
    for (const N& w : whole) if (t == w.key) return w.words;
    static const N start[] = {{"basebottoms", "Base Bottoms"}, {"basetops", "Base Top"}, {"necklace", "Necklace"}, {"bracelet", "Bracelet"}, {"piercings", "Piercing"},
        {"fullbody", "Outfit"}, {"sweatshirt", "Sweatshirt"}, {"swimsuit", "Swimsuit"}, {"tanktop", "Tank Top"}, {"tshirt", "T-Shirt"}, {"bandana", "Bandana"}, {"bodice", "Bodice"},
        {"boots", "Boots"}, {"bra", "Bra"}, {"dress", "Dress"}, {"gilet", "Vest"}, {"hat", "Hat"}, {"helmet", "Helmet"}, {"hoodie", "Hoodie"}, {"jacket", "Jacket"},
        {"pants", "Pants"}, {"shades", "Shades"}, {"shirt", "Shirt"}, {"shoes", "Shoes"}, {"shorts", "Shorts"}, {"skirt", "Skirt"}, {"socks", "Socks"}, {"specs", "Glasses"},
        {"undies", "Underwear"}, {"watch", "Watch"}, {"rings", "Ring"}, {"gloves", "Gloves"}, {"masks", "Mask"}, {"belt", "Belt"}, {"holsters", "Holster"}};
    for (const N& s : start) {
        const std::size_t k = std::strlen(s.key);
        if (t.compare(0, k, s.key)) continue;
        std::string rest = t.substr(k);
        if (rest.empty()) return s.words;
        rest[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rest[0])));
        return rest + " " + s.words;
    }
    std::string r = t;
    if (!r.empty()) r[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(r[0])));
    return r;
}
static int UiHooks() {
    static int got = -1;
    if (got >= 0) return got;
    got = 0;
    static const unsigned char kUi[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x4C, 0x8D};
    static const unsigned char kSw1[] = {0x56, 0x57, 0x85, 0xC9, 0x0F, 0x84, 0xB7, 0, 0, 0, 0x48, 0x8B, 0x15};
    static const unsigned char kSw2[] = {0x56, 0x57, 0x85, 0xC9, 0x0F, 0x84, 0xB6, 0, 0, 0, 0x48, 0x8B, 0x15};
    const auto put = [](std::uint32_t rva, const unsigned char* head, std::size_t n, void* fn, void** orig) {
        unsigned char* p = g_base + rva;
        return std::memcmp(p, head, n) == 0 && MH_CreateHook(p, fn, orig) == MH_OK && vyhook::On(p) == MH_OK;
    };
    if (put(0x01A87A70u, kUi, sizeof(kUi), reinterpret_cast<void*>(&D_ui), reinterpret_cast<void**>(&o_ui))) got |= 1;
    if (put(0x035E4200u, kSw1, sizeof(kSw1), reinterpret_cast<void*>(&D_sw1), reinterpret_cast<void**>(&o_sw1))) got |= 2;
    if (put(0x035E4320u, kSw2, sizeof(kSw2), reinterpret_cast<void*>(&D_sw2), reinterpret_cast<void**>(&o_sw2))) got |= 4;
    return got;
}
static void TileFix() {
    static bool done = false;
    if (done || !g_base) return;
    done = true;
    wchar_t f[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, f, MAX_PATH);
    const wchar_t* name = std::wcsrchr(f, L'\\');
    if (_wcsicmp(name ? name + 1 : f, L"cnf.exe")) return;
    static const unsigned char kTile[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48, 0x01, 0, 0};
    unsigned char* p = g_base + 0x035E2060u;
    const bool ok = (UiHooks() & 2) && !std::memcmp(p, kTile, sizeof(kTile)) && MH_CreateHook(p, reinterpret_cast<void*>(&D_tile), reinterpret_cast<void**>(&o_tile)) == MH_OK && vyhook::On(p) == MH_OK;
    if (!ok) { LogLine("trainer: shop tiles: cnf, the colour fix could not be placed"); return; }
    if (const HANDLE t = CreateThread(nullptr, 0, &TileLook, nullptr, 0, nullptr)) CloseHandle(t);
}
static void MechNames(const std::vector<std::pair<unsigned, std::string>>& names, unsigned donor) {
    if (!g_base || !TextHook()) return;
    const auto* ot = g_mechNames.load();
    const auto* ou = g_mechUi.load();
    auto* t = ot ? new std::unordered_map<std::uint32_t, TextEntry*>(*ot) : new std::unordered_map<std::uint32_t, TextEntry*>();
    auto* u = ou ? new std::unordered_map<std::uint32_t, UiExtra>(*ou) : new std::unordered_map<std::uint32_t, UiExtra>();
    for (const auto& n : names) {
        t->emplace(n.first, new TextEntry{g_base + 0x06501A20u, (new std::string(n.second))->c_str()});
        UiExtra x;
        x.donor = x.swatch = donor, x.title = x.variant = n.first;
        u->emplace(n.first, x);
    }
    g_mechNames.store(t, std::memory_order_release);
    g_mechUi.store(u, std::memory_order_release);
    if (!(UiHooks() & 1)) LogLine("trainer: mechanic sizes: no titles (name hook could not be placed)");
}
static void UiBuild() {
    static bool done = false;
    if (done) return;
    unsigned char* db = *reinterpret_cast<unsigned char**>(g_base + 0x0ABB75A0u);
    if (!db || !Readable(db, 0x120)) return;
    const UiRow* rows = *reinterpret_cast<UiRow**>(db + 0x110);
    const std::uint16_t count = *reinterpret_cast<std::uint16_t*>(db + 0x118);
    if (!rows || count < 1000 || !Readable(rows, count * sizeof(UiRow))) return;
    done = true;
    if (!TextHook()) { LogLine("trainer: wardrobe pictures: OFF (no text hook)"); return; }
    const auto rowOf = [&](std::uint32_t id) -> const UiRow* {
        const UiRow* e = std::lower_bound(rows, rows + count, id, [](const UiRow& a, std::uint32_t v) { return a.id < v; });
        return e != rows + count && e->id == id ? e : nullptr;
    };
    struct Have { const Garm* g; bool pic; };
    std::unordered_map<std::string, std::vector<Have>> by;
    for (const Garm& g : g_garms) if (const UiRow* r = rowOf(g.id); r && r->nl) by[g.type].push_back({&g, r->ni > 0});
    auto* m = new std::unordered_map<std::uint32_t, UiExtra>();
    std::unordered_map<std::string, int> num;
    int withPic = 0, none = 0, sameModel = 0;
    const UiRow* bag = rowOf(0x65BBF8FBu);
    for (const Garm& g : g_garms) {
        if (rowOf(g.id)) continue;
        const Garm* best = nullptr;
        bool pic = false;
        int bestScore = -1;
        const auto look = [&](const std::vector<Have>& v, int bonus) {
            for (const Have& h : v) {
                const int sc = bonus + (h.g->model == g.model && bonus >= 100 ? 40 : 0) + (h.pic ? 20 : 0) + (h.g->rig == g.rig ? 10 : 0);
                if (sc > bestScore) bestScore = sc, best = h.g, pic = h.pic;
            }
        };
        if (auto t = by.find(g.type); t != by.end()) look(t->second, 100);
        if (!best) {
            const int fam = FamilyOf(g.type);
            for (auto& kv : by) {
                if (fam < 0 || FamilyOf(kv.first) != fam) continue;
                std::size_t k = 0;
                while (k < kv.first.size() && k < g.type.size() && kv.first[k] == g.type[k]) ++k;
                look(kv.second, static_cast<int>(std::min<std::size_t>(k, 19)));
            }
        }
        UiExtra x;
        if (best) x.donor = x.swatch = best->id;
        if (bag && (!g.type.compare(0, 3, "bag") || !g.type.compare(0, 8, "backpack"))) x.donor = x.swatch = bag->id, pic = bag->ni > 0, best = nullptr;
        if (!x.donor) { ++none; continue; }
        const bool same = best && best->type == g.type && best->model == g.model;
        const int k = ++num[g.type + (g.rig ? "f" : "m")];
        const bool hasVariant = [&] {
            const UiRow* r = rowOf(x.donor);
            for (int i = 0; i < r->nl && Readable(r->labels, r->nl * 24u); ++i) if (*reinterpret_cast<std::uint32_t*>(r->labels + i * 24) == 0x73186832u) return true;
            return false;
        }();
        const auto word = [&](const std::string& s) { g_ownWords.push_back(s); return kOwnLabel + static_cast<std::uint32_t>(g_ownWords.size() - 1); };
        if (!same || !hasVariant) x.title = word(NiceType(g.type) + (hasVariant ? "" : " " + std::to_string(k)));
        x.variant = word("Style " + std::to_string(k));
        withPic += pic, sameModel += same;
        m->emplace(g.id, x);
    }
    for (const std::string& s : g_ownWords) g_ownText.push_back({g_base + 0x06501A20u, s.c_str()});
    g_ui.store(m, std::memory_order_release);
    const int hk = UiHooks();
    const bool u = (hk & 1) != 0, a = (hk & 2) != 0, c = (hk & 4) != 0;
    char b[260];
    std::snprintf(b, sizeof(b), "trainer: wardrobe pictures: %zu hidden items got a name, %d with a picture, %d of the very same model, %d nothing to copy from; hooks names %s, colours %s %s",
                  m->size(), withPic, sameModel, none, u ? "ok" : "FAILED", a ? "ok" : "FAILED", c ? "ok" : "FAILED");
    LogLine(b);
}
