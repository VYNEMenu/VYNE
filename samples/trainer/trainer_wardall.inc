constexpr std::uint32_t kAllLabel = 0x5EAE0000u, kListPage = 0xB9FDE434u, kGridPage = 0x89BA4F9Au;
static TextEntry g_allText;
static std::atomic<bool> g_wardAllOn{false};
static std::uint32_t AllKind(const CatNode* n) { std::uint32_t k = 0; std::memcpy(&k, n->meta, 4); return k; }
static std::atomic<std::uint32_t> g_allN{0};
static TextEntry* AllText(std::uint32_t label) { return g_wardAllOn.load(std::memory_order_acquire) && label - kAllLabel - 1u < g_allN.load(std::memory_order_acquire) ? &g_allText : nullptr; }
struct AllSum { int pages = 0, rows = 0, longest = 0; };
static void AllRefs(const CatNode* n, int depth, std::unordered_set<std::uint32_t>& seen, std::vector<unsigned char>& to) {
    if (!n || depth > 6 || !Readable(n, sizeof(CatNode)) || (n->hash >> 16) == (kAllLabel >> 16)) return;
    if (n->items && n->ni && Readable(n->items, n->ni * 0x18u))
        for (int i = 0; i < n->ni; ++i) {
            const unsigned char* e = n->items + i * 0x18;
            std::uint32_t id = 0;
            std::memcpy(&id, e, 4);
            if (seen.insert(id).second) to.insert(to.end(), e, e + 0x18);
        }
    if (n->kids && n->nk && n->nk < 512 && Readable(n->kids, n->nk * sizeof(void*))) for (int i = 0; i < n->nk; ++i) AllRefs(n->kids[i], depth + 1, seen, to);
}
static void AllPages(CatNode* n, int depth, AllSum& sum) {
    if (!n || depth > 6 || !Readable(n, sizeof(CatNode)) || !n->kids || !n->nk || n->nk >= 500 || !Readable(n->kids, n->nk * sizeof(void*))) return;
    for (int i = 0; i < n->nk; ++i) AllPages(n->kids[i], depth + 1, sum);
    if (n->hash == kNodeWardrobe || AllKind(n) != kListPage || n->nk < 2 || g_allN.load() > 0xFFF0u) return;
    const CatNode* like = nullptr;
    for (int i = 0; i < n->nk; ++i) {
        const CatNode* k = n->kids[i];
        if (!Readable(k, sizeof(CatNode)) || (k->hash >> 16) == (kAllLabel >> 16)) return;
        if (!like && AllKind(k) == kGridPage) like = k;
    }
    if (!like) return;
    std::unordered_set<std::uint32_t> seen;
    std::vector<unsigned char> refs;
    for (int i = 0; i < n->nk; ++i) AllRefs(n->kids[i], 0, seen, refs);
    const std::size_t count = refs.size() / 0x18;
    if (!count || count > 0xFFFF) return;
    auto* arr = new unsigned char[refs.size()];
    std::memcpy(arr, refs.data(), refs.size());
    auto* a = reinterpret_cast<CatNode*>(new unsigned char[sizeof(CatNode) + 8]());
    std::memcpy(a, like, 0x18);
    a->hash = kAllLabel + g_allN.fetch_add(1) + 1;
    a->items = arr, a->ni = a->ci = static_cast<std::uint16_t>(count);
    auto** ka = new CatNode*[n->nk + 1u];
    ka[0] = a;
    std::copy(n->kids, n->kids + n->nk, ka + 1);
    n->kids = ka;
    n->nk = n->ck = static_cast<std::uint16_t>(n->nk + 1);
    ++sum.pages, sum.rows += static_cast<int>(count), sum.longest = std::max(sum.longest, static_cast<int>(count));
}
static void AllAttach(std::uint32_t catHash, CatNode** rk, std::uint16_t rn) {
    if ((catHash != 0x584369CBu && catHash != kCatWardrobe) || !TextHook()) return;
    CatNode* bar = nullptr;
    for (int i = 0; i < rn && !bar; ++i) bar = FindByHash(rk[i], kNodeWardrobe, 0);
    if (!bar) return;
    g_allText = {reinterpret_cast<const std::uintptr_t*>(g_base + 0x06501A20u), "All"};
    g_wardAllOn.store(true, std::memory_order_release);
    AllSum sum;
    AllPages(bar, 0, sum);
    char b[160]; std::snprintf(b, sizeof(b), "trainer: wardrobe All lists (%s): %d added, %d rows, the longest %d", catHash == kCatWardrobe ? "Lucia" : "Jason", sum.pages, sum.rows, sum.longest); LogLine(b);
}
