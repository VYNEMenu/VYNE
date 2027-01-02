constexpr std::uint32_t kSeTop = 0x5EAD0000u, kSeRows = 7, kSeCap = 400, kSeRing = 16;
static const char* const kSeName[kSeRows] = {"", "Outfits", "Tops", "Bottoms", "Shoes", "Hats & Masks", "Accessories"};
struct SeLine { std::uint32_t id; std::uint8_t kind; std::string name, words; std::array<unsigned char, 0x18> ref; };
struct SeRig {
    std::vector<SeLine> lines;
    CatNode* row[kSeRows] = {};
    std::unique_ptr<unsigned char[]> ring[kSeRows][kSeRing];
    int at = 0;
    std::uint16_t count[kSeRows] = {};
};
static SeRig g_se[2];
static std::mutex g_seMx;
static std::atomic<bool> g_seOn{false};
static TextEntry g_seText[kSeRows + 1];
static char g_seWords[kSeRing][kSeRows][80];
static int g_seWordsAt = 0;
static std::atomic<unsigned> g_seTitleAsked{0};

static int SeScore(const SeLine& l, const std::vector<std::string>& want) {
    int sum = 0;
    for (const std::string& w : want) {
        int best = 0;
        const auto look = [&](const std::string& in, int start, int mid) {
            for (std::size_t p = in.find(w); p != std::string::npos; p = in.find(w, p + 1)) {
                if (!p || in[p - 1] == ' ') { best = std::max(best, start); return; }
                if (w.size() >= 3) best = std::max(best, mid);
            }
        };
        look(l.name, 8, 3);
        if (best < 8) look(l.words, 4, 0);
        if (!best) return 0;
        sum += best;
    }
    return sum;
}
static void SeFind(int rig, const std::string& text, bool typing) {
    std::lock_guard<std::mutex> lk(g_seMx);
    SeRig& r = g_se[rig];
    std::vector<std::string> want;
    std::istringstream in(text);
    for (std::string w; in >> w;) want.push_back(w);
    std::vector<std::pair<int, const SeLine*>> hit;
    if (want.empty()) {
        const std::size_t step = std::max<std::size_t>(1, r.lines.size() / 1200);
        for (std::size_t i = 0; i < r.lines.size(); i += step) hit.push_back({1, &r.lines[i]});
    } else {
        for (const SeLine& l : r.lines) if (const int s = SeScore(l, want)) hit.push_back({s, &l});
        std::stable_sort(hit.begin(), hit.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    }
    r.at = (r.at + 1) % kSeRing;
    unsigned total[kSeRows] = {};
    for (unsigned k = 0; k < kSeRows; ++k) {
        unsigned char* to = r.ring[k][r.at].get();
        unsigned n = 0;
        for (const auto& h : hit) {
            if (k && h.second->kind + 1u != k) continue;
            ++total[k];
            if (n < kSeCap) std::memcpy(to + n++ * 0x18, h.second->ref.data(), 0x18);
        }
        if (!n) {
            std::memcpy(to, k ? r.ring[0][r.at].get() : r.ring[0][(r.at + kSeRing - 1) % kSeRing].get(), kSeCap * 0x18);
            n = r.count[0];
        }
        r.count[k] = static_cast<std::uint16_t>(n);
    }
    g_seWordsAt = (g_seWordsAt + 1) % static_cast<int>(kSeRing);
    for (unsigned k = 0; k < kSeRows; ++k) {
        char* w = g_seWords[g_seWordsAt][k];
        if (k) {
            if (want.empty()) std::snprintf(w, 80, "%s", kSeName[k]);
            else if (total[k]) std::snprintf(w, 80, "%s - %u", kSeName[k], total[k]);
            else std::snprintf(w, 80, "%s - none", kSeName[k]);
        } else if (text.empty()) std::snprintf(w, 80, "%s", typing ? "Type a word_" : "Press Tab to type");
        else if (typing) std::snprintf(w, 80, "%s_", text.c_str());
        else if (!total[0]) std::snprintf(w, 80, "%s - nothing found", text.c_str());
        else std::snprintf(w, 80, "%s - %u found", text.c_str(), total[0]);
    }
}
static void SeShow(int rig) {
    std::lock_guard<std::mutex> lk(g_seMx);
    SeRig& r = g_se[rig];
    for (unsigned k = 0; k < kSeRows; ++k) {
        if (!r.row[k]) return;
        r.row[k]->items = r.ring[k][r.at].get();
        r.row[k]->ni = r.row[k]->ci = r.count[k];
        g_seText[k + 1].words = g_seWords[g_seWordsAt][k];
    }
}
static const std::vector<SeLine>& SeFile(int rig) {
    static std::vector<SeLine> all[2];
    static bool read = false;
    if (read) return all[rig];
    read = true;
    HMODULE m = GetModuleHandleW(L"WardrobeStudioArchives.dll");
    char path[MAX_PATH] = {};
    if (!m || !GetModuleFileNameA(m, path, MAX_PATH)) return all[rig];
    std::string p = path;
    p = p.substr(0, p.find_last_of('\\') + 1) + "WardrobeStudio_search.txt";
    FILE* f = nullptr;
    if (fopen_s(&f, p.c_str(), "r") || !f) { LogLine("trainer: wardrobe search: no word list beside the clothes pack"); return all[rig]; }
    char line[1024];
    while (std::fgets(line, sizeof(line), f)) {
        unsigned id = 0, kind = 0; char who = 0; int at = 0;
        if (std::sscanf(line, "%c %x %u %n", &who, &id, &kind, &at) != 3 || !at || kind > 5 || (who != 'j' && who != 'l')) continue;
        std::string s(line + at);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        const std::size_t cut = s.find('|');
        if (cut == std::string::npos) continue;
        SeLine l{id, static_cast<std::uint8_t>(kind), s.substr(0, cut), s.substr(cut + 1), {}};
        for (char& c : l.name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        all[who == 'l'].push_back(std::move(l));
    }
    std::fclose(f);
    return all[rig];
}
static void SeAttach(std::uint32_t catHash, CatNode** rk, std::uint16_t rn, const std::vector<CatNode*>& leaves) {
    const int rig = catHash == 0x584369CBu ? 0 : catHash == kCatWardrobe ? 1 : -1;
    if (rig < 0) return;
    CatNode *bar = nullptr, *top = nullptr, *grid = nullptr, *fits = nullptr;
    for (int i = 0; i < rn && !bar; ++i) bar = FindByHash(rk[i], kNodeWardrobe, 0);
    if (!bar || !bar->kids || bar->nk < 5 || bar->nk > 30) return;
    for (int i = 0; i < bar->nk; ++i) { if (bar->kids[i]->hash == kSeTop) return; if (bar->kids[i]->hash == 0xF037FB2Cu) top = bar->kids[i]; if (bar->kids[i]->hash == kNodeOutfits) fits = bar->kids[i]; }
    for (CatNode* l : leaves) { std::uint32_t kind = 0; std::memcpy(&kind, l->meta, 4); if (kind == 0x89BA4F9Au && !l->nk) { grid = l; break; } }
    const std::vector<SeLine>& words = SeFile(rig);
    if (!top || !grid || words.empty() || !TextHook()) return;
    std::unordered_map<std::uint32_t, const unsigned char*> there;
    const auto note = [&](const CatNode* l) {
        if (!l || !l->items || !l->ni || !Readable(l->items, l->ni * 0x18u)) return;
        for (int i = 0; i < l->ni; ++i) { const unsigned char* e = l->items + i * 0x18; std::uint32_t id = 0; std::memcpy(&id, e, 4); there.emplace(id, e); }
    };
    for (const CatNode* l : leaves) note(l);
    note(fits);
    std::lock_guard<std::mutex> lk(g_seMx);
    SeRig& r = g_se[rig];
    r.lines.clear();
    for (const SeLine& w : words) if (const auto it = there.find(w.id); it != there.end()) { r.lines.push_back(w); std::memcpy(r.lines.back().ref.data(), it->second, 0x18); }
    if (r.lines.size() < 100) { r.lines.clear(); return; }
    for (unsigned k = 0; k < kSeRows; ++k) {
        for (auto& b : r.ring[k]) {
            if (!b) b = std::make_unique<unsigned char[]>(kSeCap * 0x18);
            unsigned n = 0;
            for (std::size_t i = 0; n < kSeCap; i = (i + 1) % r.lines.size()) std::memcpy(b.get() + n++ * 0x18, r.lines[i].ref.data(), 0x18);
        }
        auto* n = reinterpret_cast<CatNode*>(new unsigned char[sizeof(CatNode) + 8]());
        std::memcpy(n, grid, 0x18);
        n->hash = kSeTop + 1 + k;
        n->items = r.ring[k][0].get(), n->ni = n->ci = r.count[k] = 40;
        r.row[k] = n;
    }
    r.at = 0;
    const auto* vt = reinterpret_cast<const std::uintptr_t*>(g_base + 0x06501A20u);
    for (TextEntry& t : g_seText) t.vtable = vt;
    g_seText[0].words = "Search";
    for (unsigned k = 0; k < kSeRows; ++k) g_seText[k + 1].words = k ? kSeName[k] : "Type a word_";
    auto* n = reinterpret_cast<CatNode*>(new unsigned char[sizeof(CatNode) + 8]());
    std::memcpy(n, top, 0x18);
    n->hash = kSeTop;
    n->kids = new CatNode*[kSeRows];
    std::copy(r.row, r.row + kSeRows, n->kids);
    n->nk = n->ck = static_cast<std::uint16_t>(kSeRows);
    auto** ka = new CatNode*[bar->nk + 1u];
    std::copy(bar->kids, bar->kids + bar->nk, ka);
    ka[bar->nk] = n;
    g_seOn.store(true, std::memory_order_release);
    bar->kids = ka;
    bar->nk = bar->ck = static_cast<std::uint16_t>(bar->nk + 1);
    char b[160]; std::snprintf(b, sizeof(b), "trainer: wardrobe search: tab added for %s: %zu of %zu words lines are in this wardrobe", rig ? "Lucia" : "Jason", r.lines.size(), words.size()); LogLine(b);
}
