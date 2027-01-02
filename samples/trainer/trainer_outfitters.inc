struct OfPiece { std::uint32_t id; char who; };
std::vector<OfPiece> ofList_;
int ofState_ = 0;
unsigned long long ofNext_ = 0;
int ofSeen_ = 0;
bool ofTold_ = false;
bool OfOn() {
    if (ofState_) return ofState_ > 0;
    ofState_ = -1;
    HMODULE m = GetModuleHandleW(L"WardrobeStudioArchives.dll");
    if (!m) return false;
    const auto serving = reinterpret_cast<int (*)()>(GetProcAddress(m, "wsArchivesServing"));
    char path[MAX_PATH] = {};
    if (!serving || !serving() || !GetModuleFileNameA(m, path, MAX_PATH)) { Log("trainer: outfitters: the pack's loader is there but serves nothing"); return false; }
    std::string p = path;
    p = p.substr(0, p.find_last_of(char(92)) + 1);
    FILE* f = nullptr;
    for (const char* name : {"WardrobeStudio_added.txt", "WardrobeStudio_outfits.txt"}) {
        if (fopen_s(&f, (p + name).c_str(), "r") || !f) { Log((std::string("trainer: outfitters: not beside the loader: ") + name).c_str()); continue; }
        char line[128];
        while (std::fgets(line, sizeof(line), f)) {
            unsigned id = 0, like = 0; char who = 0;
            if (std::sscanf(line, "%x %x %c", &id, &like, &who) == 3 && id) ofList_.push_back({id, who});
        }
        std::fclose(f);
    }
    ofState_ = 1;
    wardhook::packOn.store(true, std::memory_order_release);
    char b[120]; std::snprintf(b, sizeof(b), "trainer: outfitters: pack loaded, %zu pieces listed", ofList_.size()); Log(b);
    return true;
}
void OfUse(const std::string& rig) {
    const char who = rig == "mr1" ? 'j' : 'l';
    static const std::vector<unsigned>* made[2] = {};
    const std::vector<unsigned>*& v = made[who == 'l'];
    if (!v) {
        auto* n = new std::vector<unsigned>();
        for (const OfPiece& p : ofList_) if (p.who == who || p.who == '?') n->push_back(p.id);
        std::sort(n->begin(), n->end());
        v = n;
    }
    wardhook::packIds.store(v, std::memory_order_release);
    char b[120]; std::snprintf(b, sizeof(b), "trainer: outfitters: %zu pieces of the pack for this character", v->size()); Log(b);
}
static int OfPayouts(unsigned char* base, bool mend, int* lists) {
    int doubled = 0;
    *lists = 0;
    __try {
        auto at = [](const void* p, unsigned o) { return *reinterpret_cast<unsigned char* const*>(static_cast<const unsigned char*>(p) + o); };
        const unsigned char* root = at(base, 0x0ABB81F8u);
        if (!root) return -1;
        const unsigned char* aw = at(root, 0x18);
        const unsigned na = *reinterpret_cast<const std::uint16_t*>(root + 0x20);
        if (!aw || !na) return -1;
        for (unsigned a = 0; a < na; ++a, aw += 0x70) {
            unsigned char* e = at(aw, 0x20);
            const unsigned ne = *reinterpret_cast<const std::uint16_t*>(aw + 0x28);
            for (unsigned i = 0; e && i < ne; ++i, e += 0x30) {
                const std::uint32_t room = *reinterpret_cast<std::uint32_t*>(e + 0x20), n = *reinterpret_cast<std::uint32_t*>(e + 0x24);
                auto* link = reinterpret_cast<std::uint64_t*>(at(e, 0x28));
                if (!link || !n || n > 64 || n > room) continue;
                ++*lists;
                std::uint64_t keep[64];
                std::uint32_t k = 0;
                for (std::uint32_t j = 0; j < n; ++j) {
                    bool dup = false;
                    for (std::uint32_t q = 0; q < k && !dup; ++q) dup = keep[q] == link[j];
                    if (!dup) keep[k++] = link[j];
                }
                if (k == n) continue;
                doubled += static_cast<int>(n - k);
                if (!mend) continue;
                for (std::uint32_t j = 0; j < k; ++j) link[j] = keep[j];
                *reinterpret_cast<std::uint32_t*>(e + 0x24) = k;
            }
        }
    } __except (1) { return -2; }
    return doubled;
}
void OfTick() {
    const unsigned long long now = GetTickCount64();
    if (now < ofNext_ || !OfOn()) return;
    ofNext_ = now + 1000;
    static unsigned long long size = 0;
    static unsigned char* base = vicat::TitleBase(&size);
    if (!base || size != 0x0B06D000ull) return;
    int lists = 0;
    const int d = OfPayouts(base, false, &lists);
    if (d < 0) { ofSeen_ = 0; return; }
    if (!d) {
        ofSeen_ = 0;
        if (!ofTold_) { ofTold_ = true; char b[110]; std::snprintf(b, sizeof(b), "trainer: outfitters: payouts are the game's own (%d lists)", lists); Log(b); }
        return;
    }
    if (d != ofSeen_) { ofSeen_ = d, ofNext_ = now + 250; return; }
    int l2 = 0;
    OfPayouts(base, true, &l2);
    const int left = OfPayouts(base, false, &l2);
    char b[150]; std::snprintf(b, sizeof(b), "trainer: outfitters: %d doubled payout amounts put back to once (left %d of %d lists)", d, left, l2); Log(b);
    ofSeen_ = 0, ofTold_ = true;
}
