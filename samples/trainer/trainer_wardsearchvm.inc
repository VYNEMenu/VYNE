struct SePage { unsigned long long prog = 0, list = 0; std::uint32_t key = 0, cat = 0, tab = 0; };
bool SeTabHere(const SePage& p) { return p.key == wardtabs::kSeTop || (p.key == wardtabs::kNodeWardrobe && p.tab == wardtabs::kSeTop); }
bool SeWhere(unsigned long long scr, SePage& p) {
    unsigned long long head = 0, h = 0, node = 0, ent = 0;
    unsigned fl = 0;
    if (!scr || !vicat::WardIs(scr) || !vicat::SnapRead(&head, scr, 8) || !vicat::SnapRead(&fl, scr + 0x20, 4) || !(fl & 4) || (fl & 2)) return false;
    p.prog = head - 0xAC0648;
    if (head != vicat::VmType(p.prog, 0x1BFF)) return false;
    if (!vicat::SnapRead(&p.list, scr + 0x70, 8) || !vicat::Plausible(p.list) || !vicat::SnapRead(&h, p.list, 8) || h != vicat::VmType(p.prog, 0x1451)) return false;
    if (!vicat::SnapRead(&node, p.list + 0x18, 8) || !vicat::Plausible(node) || !vicat::SnapRead(&h, node, 8) || h != vicat::VmType(p.prog, 0x2E1C)) return false;
    unsigned long long cam = 0, ch = 0;
    const unsigned long long t0 = vicat::VmType(p.prog, 0);
    if (vicat::SnapRead(&cam, scr + 0x130, 8) && vicat::Plausible(cam) && vicat::SnapRead(&ch, cam, 8) && t0 && ch >= t0 && (ch - t0) % 0x88 == 0) vicat::SnapRead(&p.tab, cam + 0x88, 4);
    return vicat::SnapRead(&p.cat, node + 8, 4) && vicat::SnapRead(&ent, node + 0x10, 8) && vicat::Plausible(ent) && vicat::SnapRead(&p.key, ent + 8, 4);
}
int SeForget(const SePage& p) {
    const unsigned long long type = vicat::VmType(p.prog, 0x2E1C);
    const auto kids = [&](unsigned long long page, unsigned long long (&out)[40]) {
        unsigned long long arr = 0, h = 0;
        int n = 0;
        if (!vicat::SnapRead(&arr, page + 0x18, 8) || !vicat::Plausible(arr)) return 0;
        for (; n < 40; ++n) if (!vicat::SnapRead(&out[n], arr + 0x28 + 8ull * n, 8) || !vicat::Plausible(out[n]) || !vicat::SnapRead(&h, out[n], 8) || h != type) break;
        return n;
    };
    const auto key = [](unsigned long long page) { unsigned long long ent = 0; std::uint32_t k = 0; return vicat::SnapRead(&ent, page + 0x10, 8) && vicat::Plausible(ent) && vicat::SnapRead(&k, ent + 8, 4) ? k : 0u; };
    unsigned long long tab = 0, h = 0, list[40];
    if (!type || !vicat::SnapRead(&tab, p.list + 0x18, 8) || !vicat::Plausible(tab) || !vicat::SnapRead(&h, tab, 8) || h != type) return 0;
    if (key(tab) != wardtabs::kSeTop) {
        const int n = kids(tab, list);
        tab = 0;
        for (int i = 0; i < n && !tab; ++i) if (key(list[i]) == wardtabs::kSeTop) tab = list[i];
        if (!tab) return 0;
    }
    int done = 0;
    const unsigned long long none = 0;
    for (int i = 0, n = kids(tab, list); i < n; ++i) {
        const std::uint32_t k = key(list[i]);
        if (k > wardtabs::kSeTop && k <= wardtabs::kSeTop + wardtabs::kSeRows && vicat::SnapWrite(list[i] + 0x18, &none, 8)) ++done;
    }
    return done;
}
std::atomic<unsigned long long> g_seAsk{0};
std::atomic<int> g_seRig{0};
std::atomic<bool> g_seOff{false};
void SearchAsk(void* ctx) {
    static std::atomic<long long> next{0};
    if (!ScriptLook(next)) return;
    GsTurn turn;
    if (!turn.Begin(ctx)) return;
    if (const unsigned long long scr = g_seAsk.exchange(0)) {
        SePage p;
        if (SeWhere(scr, p) && SeTabHere(p)) {
            wardtabs::SeShow(g_seRig.load());
            const int fresh = SeForget(p);
            const std::uint64_t in[2] = {p.list, 0};
            const bool ok = MechStep(turn.base, turn.thr, p.prog, 0x78567Du, 2, in);
            if (!ok) g_seOff.store(true);
            static int said = 0;
            if (said < 12 || !ok) {
                ++said;
                char b[150]; std::snprintf(b, sizeof(b), "trainer: wardrobe search: page drawn again: %s; %d of %u lists read anew, %u hits", ok ? "done" : "FAILED, no more live typing", fresh, wardtabs::kSeRows, static_cast<unsigned>(wardtabs::g_se[g_seRig.load()].count[0]));
                shvi::api()->log(b);
            }
        }
    }
    turn.End();
}
bool WardSearchStep(unsigned long long scr, bool mayType, std::string& chars) {
    static constexpr int kStop[5] = {VK_RETURN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
    static bool typing = false, was = false, held[6] = {};
    static std::string text;
    std::string in;
    in.swap(chars);
    SePage p;
    const bool here = wardtabs::g_seOn.load(std::memory_order_acquire) && !g_seOff.load() && SeWhere(scr, p);
    if (here && p.key > wardtabs::kSeTop && p.key <= wardtabs::kSeTop + wardtabs::kSeRows) { typing = false; return false; }
    if (!here || !SeTabHere(p)) { typing = was = false; return false; }
    static std::uint64_t since = 0;
    if (!was) since = GetTickCount64();
    if (GetTickCount64() - since < 250) in.clear();
    bool down[6], changed = false;
    for (int i = 0; i < 6; ++i) down[i] = (GetAsyncKeyState(i < 5 ? kStop[i] : VK_TAB) & 0x8000) != 0;
    if (!was) typing = mayType, text.clear(), changed = true;
    else if (mayType) {
        if (typing) {
            for (const char c : in) {
                if (text.empty() && (c == 'q' || c == 'Q')) { typing = false, changed = true; break; }
                if (c == 0x1B) typing = false, changed = true;
                else if (c == 8) { if (!text.empty()) text.pop_back(), changed = true; }
                else if ((std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '\'' || c == '&') && text.size() < 28 && !(c == ' ' && (text.empty() || text.back() == ' ')))
                    text += static_cast<char>(std::tolower(static_cast<unsigned char>(c))), changed = true;
            }
            for (int i = 0; i < 5; ++i) if (down[i] && !held[i]) typing = false, changed = true;
        } else if (down[5] && !held[5]) typing = true, changed = true;
    } else if (typing) typing = false, changed = true;
    was = true;
    std::copy(down, down + 6, held);
    if (changed) {
        const int rig = p.cat == 0x584369CBu ? 0 : 1;
        wardtabs::SeFind(rig, text, typing);
        g_seRig.store(rig), g_seAsk.store(scr);
    }
    return typing;
}
