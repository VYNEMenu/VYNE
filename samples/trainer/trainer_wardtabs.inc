static int ItemSynthBuild(const std::vector<std::pair<unsigned, std::string>>& gs, const std::vector<std::vector<unsigned>>& like);

namespace cosall { unsigned SubOf(unsigned id); unsigned char GroomCatOf(unsigned id); void NoteAdded(const std::vector<unsigned>& ids); }
namespace wardtabs {

struct CatNode {
    std::uint32_t hash;
    unsigned char meta[13];
    unsigned char pad0[7];
    CatNode** kids;
    std::uint16_t nk, ck;
    std::uint32_t pad1;
    unsigned char* items;
    std::uint16_t ni, ci;
    std::uint32_t pad2;
};
static_assert(sizeof(CatNode) == 0x38, "catalogue node is 0x38 bytes");

constexpr std::uint32_t kCatWardrobe = 0xD1F7F979u, kNodeWardrobe = 0x8B4AFEEFu, kNodeOutfits = 0x0EBAFD9Bu, kRefKind = 0xD3B360C4u;

static const std::vector<std::vector<const char*>>& Families() {
    static const std::vector<std::vector<const char*>> f = {
        {"masks"}, {"necklace", "bracelet", "rings", "earrings", "piercing", "anklets", "bodychains", "pins", "neckwear", "teethaccs"},
        {"watch"}, {"tshirt", "tanktop", "shirt", "sweatshirt", "hoodie", "basetops", "bodice", "bra", "top"},
        {"jacket", "coat", "gilet"}, {"pants", "basebottoms"}, {"shorts"}, {"skirt"},
        {"dress", "fullbody", "swimsuit", "romper", "bodysuit"}, {"undies", "knickers", "briefs", "boxers", "lingerie"},
        {"shoes", "trainers", "sandals", "heels"}, {"boots"}, {"socks"}, {"hat", "fitted"}, {"helmet"}, {"bandana", "wrap"},
        {"shades", "specs", "goggles"}, {"headphones"}, {"bag", "backpack"}, {"belt", "holsters", "gunstraps"}, {"armor"},
        {"gloves"}, {"hairaccs"},
    };
    return f;
}
static int FamilyOf(const std::string& t) {
    const auto& f = Families();
    for (std::size_t i = 0; i < f.size(); ++i)
        for (const char* p : f[i]) if (t.compare(0, std::strlen(p), p) == 0) return static_cast<int>(i);
    return -1;
}

struct Garm { std::uint32_t id; std::string type; int rig; int model; };
static std::vector<Garm> g_garms;
static bool g_loaded = false;
static std::mutex g_mx;
struct Saved { unsigned char* items; std::uint16_t ni, ci; };
static std::unordered_map<unsigned char*, Saved> g_ours;
static unsigned char* g_base = nullptr;
static std::atomic<int> g_lastRig{-1};

using SubcatsFn = std::uint64_t (*)(std::uint32_t, std::uint64_t, std::uint32_t);
static SubcatsFn o_subcats = nullptr;

static void LogLine(const char* s) { shvi::api()->log(s); }

static bool Load() {
    std::unordered_set<std::uint32_t> have;
    for (const vyneknown::Garment& g : vyneknown::kGarments) if (have.insert(g.hash).second) g_garms.push_back({g.hash, vyneknown::kGarmentNames[g.type], g.lucia, g.model});
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return true;
    std::string dir = path;
    dir = dir.substr(0, dir.find_last_of(char(92)) + 1);
    FILE* f = std::fopen((dir + "garments.txt").c_str(), "r");
    if (!f) return true;
    char type[96], rg[8];
    int model = 0, variant = 0;
    unsigned hash = 0;
    while (std::fscanf(f, "%x %95s %7s %d %d", &hash, type, rg, &model, &variant) == 5) {
        const int r = !std::strcmp(rg, "mr1") ? 0 : !std::strcmp(rg, "fr1") ? 1 : -1;
        if (r >= 0 && have.insert(hash).second) g_garms.push_back({hash, type, r, model});
    }
    std::fclose(f);
    return !g_garms.empty();
}

static bool Readable(const void* p, std::size_t n) {
    MEMORY_BASIC_INFORMATION m{};
    if (!p || !VirtualQuery(p, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    return static_cast<const unsigned char*>(p) + n <= static_cast<const unsigned char*>(m.BaseAddress) + m.RegionSize;
}

static void Leaves(CatNode* n, int depth, std::vector<CatNode*>& out) {
    if (!n || depth > 6 || !Readable(n, sizeof(CatNode))) return;
    if (n->hash == kNodeOutfits || n->hash == 0x5EAD0000u || (n->hash >> 16) == 0x5EAEu) return;
    if (n->ni && n->items) out.push_back(n);
    if (n->kids && n->nk && n->nk < 512 && Readable(n->kids, n->nk * sizeof(void*)))
        for (int i = 0; i < n->nk; ++i) Leaves(n->kids[i], depth + 1, out);
}

static std::unordered_map<std::uint32_t, std::uint32_t> g_garmIdx;
static std::unordered_set<std::uint32_t> g_logged;
static int g_synthDone[2] = {0, 0};

struct ExtraTab { const char* title; std::vector<const char*> starts; std::uint32_t key; std::vector<const char*> like; };
static const std::vector<ExtraTab>& ExtraTabs() {
    static const std::vector<ExtraTab> t = {
        {"Bags", {"bag", "backpack"}, 0x5EAB1001u, {"jacket", "watch"}},
        {"Helmets", {"helmet"}, 0x5EAB1002u, {"hat", "masks"}},
        {"Gloves", {"gloves"}, 0x5EAB1003u, {"watch", "bracelet"}},
        {"Body Armor", {"armor"}, 0x5EAB1004u, {"jacket", "gilet"}},
        {"Belts & Holsters", {"belt", "holsters", "gunstraps"}, 0x5EAB1005u, {"watch", "bracelet"}},
        {"Other", {"towel", "tagname", "lights", "hairaccs"}, 0x5EAB1006u, {"necklace", "watch"}},
    };
    return t;
}
static bool Starts(const std::string& t, const std::vector<const char*>& ps) {
    for (const char* p : ps) if (t.compare(0, std::strlen(p), p) == 0) return true;
    return false;
}
struct TextEntry { const void* vtable; const char* words; };
using TextFn = TextEntry* (*)(std::uint64_t*, std::uint32_t, bool, void*);
static TextFn o_text = nullptr;
static TextEntry g_tabText[16];
static std::unordered_map<std::uint32_t, TextEntry> g_mechText;
static std::atomic<bool> g_mechTextOn{false};
static std::atomic<unsigned> g_mechTextAsked{0};
static std::atomic<const std::unordered_map<std::uint32_t, TextEntry*>*> g_mechNames{nullptr};
static std::atomic<const std::unordered_map<std::uint32_t, TextEntry*>*> g_gsNames{nullptr};
static std::atomic<const std::unordered_map<std::uint32_t, std::uint32_t>*> g_gsHeads{nullptr};
static std::atomic<const std::unordered_map<std::uint32_t, TextEntry*>*> g_gsMineNames{nullptr};
static std::atomic<bool> g_gsMine{false};
static std::vector<TextEntry> g_ownText;
constexpr std::uint32_t kOwnLabel = 0x5EAC0000u;
static TextEntry* SearchText(std::uint32_t label);
static TextEntry* AllText(std::uint32_t label);
static TextEntry* D_text(std::uint64_t* sel, std::uint32_t label, bool isHash, void* unused) {
    if ((label >> 16) == 0x5EADu) if (TextEntry* s = SearchText(label)) return s;
    if ((label >> 16) == 0x5EAEu) if (TextEntry* s = AllText(label)) return s;
    if (const auto* hd = g_gsHeads.load(std::memory_order_acquire)) {
        if (const auto it = hd->find(label); it != hd->end()) {
            if (g_gsMine.exchange(it->second != 0) != (it->second != 0)) {
                static std::atomic<int> told{0};
                if (told.fetch_add(1) < 20) LogLine(it->second ? "trainer: gun shop: tile names: Your Guns" : "trainer: gun shop: tile names: the shop's own");
            }
            if (it->second > 1) return o_text(sel, it->second, isHash, unused);
        }
        if (g_gsMine.load(std::memory_order_relaxed))
            if (const auto* mn = g_gsMineNames.load(std::memory_order_acquire)) if (const auto m = mn->find(label); m != mn->end()) return m->second;
    }
    if (const auto* gs = g_gsNames.load(std::memory_order_acquire)) if (const auto it = gs->find(label); it != gs->end()) return it->second;
    TextEntry* e = o_text(sel, label, isHash, unused);
    if (!e && g_mechTextOn.load(std::memory_order_acquire))
        if (const auto m = g_mechText.find(label); m != g_mechText.end()) {
            g_mechTextAsked.fetch_add(1, std::memory_order_relaxed);
            return &m->second;
        }
    if (!e && (label >> 24) == 0x5Du)
        if (const auto* nm = g_mechNames.load(std::memory_order_acquire))
            if (const auto it = nm->find(label); it != nm->end()) return it->second;
    if (!e && label >= kOwnLabel && label - kOwnLabel < g_ownText.size()) return &g_ownText[label - kOwnLabel];
    if (e || label < 0x5EAB1001u || label - 0x5EAB1001u >= ExtraTabs().size()) return e;
    return &g_tabText[label - 0x5EAB1001u];
}
static bool TextHook() {
    static int state = 0;
    if (state) return state > 0;
    state = -1;
    static const unsigned char kText[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78};
    unsigned char* at = g_base + 0x037580D0u;
    const auto* vt = reinterpret_cast<const std::uintptr_t*>(g_base + 0x06501A20u);
    const bool plain = std::memcmp(at, kText, sizeof(kText)) == 0, hooked = at[0] == 0xE9 || (at[0] == 0xFF && at[1] == 0x25);
    if ((!plain && !hooked) || vt[1] != reinterpret_cast<std::uintptr_t>(g_base) + 0x03756770u) { LogLine("trainer: wardrobe extra tabs: OFF (text code differs)"); return false; }
    for (std::size_t i = 0; i < ExtraTabs().size(); ++i) g_tabText[i] = {vt, ExtraTabs()[i].title};
    if (MH_CreateHook(at, reinterpret_cast<void*>(&D_text), reinterpret_cast<void**>(&o_text)) != MH_OK || vyhook::On(at) != MH_OK) {
        LogLine("trainer: wardrobe extra tabs: OFF (text hook could not be placed)");
        return false;
    }
    state = 1;
    return true;
}
#include "trainer_wardui.inc"
static CatNode* ParentOf(CatNode* n, CatNode* kid, int depth) {
    if (!n || depth > 6 || !Readable(n, sizeof(CatNode)) || !n->kids || !n->nk || n->nk >= 512 || !Readable(n->kids, n->nk * sizeof(void*))) return nullptr;
    for (int i = 0; i < n->nk; ++i) if (n->kids[i] == kid) return n;
    for (int i = 0; i < n->nk; ++i) if (CatNode* p = ParentOf(n->kids[i], kid, depth + 1)) return p;
    return nullptr;
}
static CatNode* FindByHash(CatNode* n, std::uint32_t h, int depth) {
    if (!n || depth > 6 || !Readable(n, sizeof(CatNode))) return nullptr;
    if (n->hash == h) return n;
    if (n->kids && n->nk && n->nk < 512 && Readable(n->kids, n->nk * sizeof(void*)))
        for (int i = 0; i < n->nk; ++i) if (CatNode* r = FindByHash(n->kids[i], h, depth + 1)) return r;
    return nullptr;
}

#include "trainer_wardsearch.inc"
#include "trainer_wardall.inc"
static TextEntry* SearchText(std::uint32_t label) {
    if (!g_seOn.load(std::memory_order_acquire) || label - kSeTop > kSeRows) return nullptr;
    if (label != kSeTop) g_seTitleAsked.fetch_add(1, std::memory_order_relaxed);
    return &g_seText[label - kSeTop];
}

#include "trainer_catalogue.inc"
static void FillCatalogue(std::uint32_t catHash, unsigned long long root) {
    if (!root || !Readable(reinterpret_cast<void*>(root), 0x18)) return;
    CatNode** rk = *reinterpret_cast<CatNode***>(root + 8);
    const std::uint16_t rn = *reinterpret_cast<std::uint16_t*>(root + 0x10);
    if (!rk || !rn || rn > 256 || !Readable(rk, rn * sizeof(void*))) return;
    std::vector<CatNode*> leaves;
    for (int i = 0; i < rn; ++i) Leaves(rk[i], 0, leaves);
    if (leaves.empty()) return;
    for (CatNode* l : leaves) if (g_ours.count(l->items)) return;
    std::unordered_map<std::uint32_t, CatNode*> at;
    int rigN[2] = {0, 0};
    for (CatNode* l : leaves) {
        if (!Readable(l->items, l->ni * 0x18u)) continue;
        for (int i = 0; i < l->ni; ++i) {
            const std::uint32_t id = *reinterpret_cast<std::uint32_t*>(l->items + i * 0x18);
            at.emplace(id, l);
            if (auto g = g_garmIdx.find(id); g != g_garmIdx.end()) ++rigN[g_garms[g->second].rig];
        }
    }
    const int rig = rigN[1] > rigN[0] ? 1 : 0;
    if (rigN[rig] < 50) {
        if (g_logged.insert(catHash).second) {
            char b[200];
            std::snprintf(b, sizeof(b), "trainer: wardrobe fill: catalogue %08X: %zu lists, %zu items, Jason garments %d, Lucia garments %d: not a wardrobe, left alone",
                          catHash, leaves.size(), at.size(), rigN[0], rigN[1]);
            LogLine(b);
        }
        return;
    }
    std::unordered_map<std::string, std::unordered_map<CatNode*, int>> byType, byModel;
    std::unordered_map<int, std::unordered_map<CatNode*, int>> byFam;
    std::vector<const Garm*> missing;
    for (const Garm& g : g_garms) {
        if (g.rig != rig) continue;
        auto it = at.find(g.id);
        if (it != at.end()) { ++byType[g.type][it->second], ++byModel[g.type + "#" + std::to_string(g.model)][it->second]; if (int f = FamilyOf(g.type); f >= 0) ++byFam[f][it->second]; }
        else missing.push_back(&g);
    }
    std::unordered_set<const CatNode*> fresh, freshNpc;
    for (const std::uint32_t h : {0xFA38C07Au, 0x9B070C11u, 0xB8B0F1BCu, 0xF6A54D13u, 0x8A820AB2u, 0x227742D8u, 0x038C65EFu, 0x909A015Bu}) {
        CatNode* top = nullptr;
        for (int i = 0; i < rn && !top; ++i) top = FindByHash(rk[i], h, 0);
        std::vector<CatNode*> in;
        if (top) Leaves(top, 0, in);
        (h == 0x9B070C11u || h == 0xB8B0F1BCu ? freshNpc : fresh).insert(in.begin(), in.end());
    }
    auto best = [&fresh, &freshNpc](const std::unordered_map<CatNode*, int>& m) {
        CatNode *b = nullptr, *f = nullptr, *p = nullptr;
        int n = 0, k = 0, q = 0;
        for (auto& kv : m) {
            if (kv.second > n) b = kv.first, n = kv.second;
            if (kv.second > k && fresh.count(kv.first)) f = kv.first, k = kv.second;
            if (kv.second > q && freshNpc.count(kv.first)) p = kv.first, q = kv.second;
        }
        return f ? f : p ? p : b;
    };
    std::unordered_map<CatNode*, std::vector<std::uint32_t>> add;
    std::vector<std::pair<unsigned, std::string>> synth;
    std::vector<std::vector<unsigned>> like;
    std::unordered_map<std::string, std::vector<unsigned>> listed;
    for (const Garm& g : g_garms) if (g.rig == rig && at.count(g.id)) listed[g.type].push_back(g.id);
    std::vector<std::vector<const Garm*>> extra(ExtraTabs().size());
    int noPlace = 0;
    CatNode *hockey = nullptr, *unique = nullptr, *faces = nullptr;
    for (CatNode* l : leaves) { if (l->hash == 0xA5CC6B0Fu) hockey = l; else if (l->hash == 0x094D9085u) unique = l; else if (l->hash == 0x1119DAE2u) faces = l; }
    CatNode *uniqueNew = unique, *facesNew = faces;
    for (CatNode* l : leaves) { if (l->hash == 0x4A228E70u) uniqueNew = l; else if (l->hash == 0x1AA00782u) facesNew = l; }
    std::unordered_set<std::uint32_t> moved;
    if (hockey && unique && Readable(hockey->items, hockey->ni * 0x18u))
        for (int i = 0; i < hockey->ni; ++i) {
            const std::uint32_t id = *reinterpret_cast<std::uint32_t*>(hockey->items + i * 0x18);
            if (auto g = g_garmIdx.find(id); g != g_garmIdx.end() && g_garms[g->second].type == "masksdiving") moved.insert(id), add[unique].push_back(id), add[hockey];
        }
    for (const Garm* g : missing) {
        CatNode* l = nullptr;
        const bool known = byModel.count(g->type + "#" + std::to_string(g->model)) != 0;
        if (g->type == "masksdiving" && uniqueNew) l = uniqueNew;
        else if (g->type == "masksmasquerade" && facesNew) l = facesNew;
        else if (g->type == "maskstactical" && !known && uniqueNew) l = uniqueNew;
        else if (known) l = best(byModel[g->type + "#" + std::to_string(g->model)]);
        if (l) {}
        else if (auto t = byType.find(g->type); t != byType.end()) l = best(t->second);
        if (!l) { const int f = FamilyOf(g->type); if (auto u = byFam.find(f); f >= 0 && u != byFam.end()) l = best(u->second); }
        std::vector<unsigned> lk;
        auto take = [&](const std::vector<unsigned>& v) { for (std::size_t i = 0; i < v.size() && i < 12; ++i) lk.push_back(v[i]); };
        if (auto t = listed.find(g->type); t != listed.end()) take(t->second);
        if (!l) {
            std::size_t x = 0;
            for (; x < extra.size(); ++x) if (Starts(g->type, ExtraTabs()[x].starts)) break;
            if (x == extra.size()) { ++noPlace; continue; }
            extra[x].push_back(g);
            for (const char* p : ExtraTabs()[x].like) for (auto& kv : listed) if (kv.first.compare(0, std::strlen(p), p) == 0) take(kv.second);
        } else {
            add[l].push_back(g->id);
            if (Readable(l->items, l->ni * 0x18u)) for (int i = 0; i < l->ni && i < 40; ++i) lk.push_back(*reinterpret_cast<std::uint32_t*>(l->items + i * 0x18));
        }
        like.push_back(std::move(lk));
        synth.push_back({g->id, g->type + (rig ? " fr1" : " mr1")});
    }
    int catAdded = 0;
    {
        static std::unordered_map<std::uint32_t, std::pair<std::uint8_t, std::uint32_t>> catMap;
        if (catMap.empty()) for (const CatItem& c : kCatalogueClothing) catMap.emplace(c.id, std::make_pair(c.rig, c.sub));
        std::unordered_map<std::uint32_t, std::unordered_map<CatNode*, int>> bySub;
        for (auto& kv : at) { auto c = catMap.find(kv.first); if (c != catMap.end() && c->second.first == rig) ++bySub[c->second.second][kv.second]; }
        for (const CatItem& c : kCatalogueClothing) {
            if (c.rig != rig || at.count(c.id) || g_garmIdx.count(c.id)) continue;
            auto s = bySub.find(c.sub); if (s == bySub.end()) continue;
            CatNode* l = best(s->second); if (!l) continue;
            add[l].push_back(c.id); at.emplace(c.id, l); ++catAdded;
        }
    }
    int added = 0;
    for (auto& kv : add) {
        CatNode* l = kv.first;
        if (l->ni + kv.second.size() > 0xFFFF) continue;
        auto* arr = new unsigned char[(l->ni + kv.second.size()) * 0x18]();
        std::size_t kept = 0;
        for (int i = 0; i < l->ni; ++i) {
            if (l == hockey && moved.count(*reinterpret_cast<std::uint32_t*>(l->items + i * 0x18))) continue;
            std::memcpy(arr + kept++ * 0x18, l->items + i * 0x18, 0x18);
        }
        const std::size_t n = kept + kv.second.size();
        for (std::size_t i = 0; i < kv.second.size(); ++i) {
            unsigned char* r = arr + (kept + i) * 0x18;
            std::memcpy(r, &kv.second[i], 4), std::memcpy(r + 4, &kRefKind, 4);
        }
        g_ours[arr] = {l->items, l->ni, l->ci};
        added += static_cast<int>(kv.second.size());
        l->items = arr, l->ni = l->ci = static_cast<std::uint16_t>(n);
    }
    static const Garm kChute[2] = {{0x916416E4u, "bagparachute", 0, 0}, {0x4E50A4A8u, "bagparachute", 0, 1}};
    if (!extra[0].empty()) for (const Garm& c : kChute) if (!at.count(c.id)) extra[0].push_back(&c);
    int tabs = 0, inTabs = 0;
    {
        CatNode *model = nullptr, *parent = nullptr;
        if (auto w = byFam.find(FamilyOf("watch")); w != byFam.end()) {
            int n = 0;
            for (auto& kv : w->second) if (kv.second > n && !fresh.count(kv.first) && !freshNpc.count(kv.first)) model = kv.first, n = kv.second;
        }
        for (int i = 0; model && !parent && i < rn; ++i) parent = ParentOf(rk[i], model, 0);
        if (parent && model && Readable(parent, sizeof(CatNode)) && parent->nk < 500 && TextHook()) {
            std::vector<CatNode*> kids(parent->kids, parent->kids + parent->nk);
            for (std::size_t x = 0; x < extra.size(); ++x) {
                if (extra[x].empty()) continue;
                auto* n = reinterpret_cast<CatNode*>(new unsigned char[sizeof(CatNode) + 8]());
                std::memcpy(n, model, 0x18);
                n->hash = ExtraTabs()[x].key;
                auto* arr = new unsigned char[extra[x].size() * 0x18]();
                for (std::size_t i = 0; i < extra[x].size(); ++i) std::memcpy(arr + i * 0x18, &extra[x][i]->id, 4), std::memcpy(arr + i * 0x18 + 4, &kRefKind, 4);
                n->items = arr, n->ni = n->ci = static_cast<std::uint16_t>(extra[x].size());
                g_ours[arr] = {arr, n->ni, n->ci};
                kids.push_back(n);
                ++tabs, inTabs += n->ni;
            }
            if (tabs) {
                auto** ka = new CatNode*[kids.size()];
                std::copy(kids.begin(), kids.end(), ka);
                parent->kids = ka, parent->nk = parent->ck = static_cast<std::uint16_t>(kids.size());
            }
        } else for (auto& e : extra) noPlace += static_cast<int>(e.size());
    }
    AllAttach(catHash, rk, rn);
    SeAttach(catHash, rk, rn, leaves);
    int copies = 0;
    if (!synth.empty() && g_synthDone[rig] < 4) ++g_synthDone[rig], copies = ItemSynthBuild(synth, like);
    char b[340];
    std::snprintf(b, sizeof(b), "trainer: wardrobe fill (%s, catalogue %08X): %d hidden garments added into %zu categories (%zu lists in the new tabs), %d more in %d extra tabs, %d catalogue clothing added, %d with no matching category, %d already listed, %d item copies",
                  rig ? "Lucia" : "Jason", catHash, added, add.size(), fresh.size() + freshNpc.size(), inTabs, tabs, catAdded, noPlace, rigN[rig], copies);
    LogLine(b);
}

#include "trainer_shopmerge.inc"
#include "trainer_gunshoplists.inc"
static void FillAll() {
    UiBuild();
    const unsigned long long tree = *reinterpret_cast<unsigned long long*>(g_base + 0x0ABB8E50u);
    if (!tree || !Readable(reinterpret_cast<void*>(tree), 0x20)) return;
    const unsigned long long arr = *reinterpret_cast<unsigned long long*>(tree + 0x10);
    const std::uint16_t count = *reinterpret_cast<std::uint16_t*>(tree + 0x18);
    if (!arr || !count || count > 256 || !Readable(reinterpret_cast<void*>(arr), count * 40u)) return;
    std::unordered_map<std::uint32_t, unsigned long long> cat;
    for (int i = 0; i < count; ++i) cat.emplace(*reinterpret_cast<std::uint32_t*>(arr + 40ull * i), arr + 40ull * i);
    ShopMerge(cat);
    for (int i = 0; i < count; ++i) {
        const unsigned long long c = arr + 40ull * i;
        FillCatalogue(*reinterpret_cast<std::uint32_t*>(c), c);
    }
}

static bool Prepare() {
    if (g_mechSlots.load(std::memory_order_acquire)) return true;
    if (!g_base || !o_subcats) return false;
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_loaded) {
        g_loaded = Load();
        for (std::uint32_t i = 0; i < g_garms.size(); ++i) g_garmIdx.emplace(g_garms[i].id, i);
    }
    if (!g_loaded) return false;
    vyhook::Begin();
    FillAll();
    vyhook::End();
    return g_mechSlots.load(std::memory_order_acquire) != nullptr;
}

static std::uint64_t D_subcats(std::uint32_t catalog, std::uint64_t path, std::uint32_t flags) {
    static std::uint64_t last = 0;
    const std::uint64_t now = GetTickCount64();
    const bool opening = wardhook::mechOwn.load(std::memory_order_relaxed) && !wardhook::moUp.load(std::memory_order_relaxed) && g_mechSlots.load(std::memory_order_acquire) && !g_mechStale;
    if (!opening && now - last > 1500) {
        last = now;
        std::lock_guard<std::mutex> lk(g_mx);
        if (!g_loaded) {
            g_loaded = Load();
            for (std::uint32_t i = 0; i < g_garms.size(); ++i) g_garmIdx.emplace(g_garms[i].id, i);
        }
        if (g_loaded) FillAll();
    }
    return o_subcats(catalog, path, flags);
}

static void Install(unsigned char* base) {
    g_base = base;
    static const unsigned char kSub[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    static const unsigned char kRoot[] = {0x56, 0x31, 0xC0, 0x45, 0x85, 0xC0, 0x74, 0x3E};
    if (std::memcmp(base + 0x05EBBD30u, kRoot, sizeof(kRoot)) != 0) { LogLine("trainer: wardrobe fill: OFF (catalogue code differs)"); return; }
    MH_Initialize();
    const bool s = std::memcmp(base + 0x03E9B500u, kSub, sizeof(kSub)) == 0 &&
                   MH_CreateHook(base + 0x03E9B500u, reinterpret_cast<void*>(&D_subcats), reinterpret_cast<void**>(&o_subcats)) == MH_OK && vyhook::On(base + 0x03E9B500u) == MH_OK;
    TileFix();
    LogLine(s ? "trainer: wardrobe fill: on (hidden garments go into the game's own categories when a wardrobe opens)" : "trainer: wardrobe fill: OFF (hook could not be placed)");
}

}
