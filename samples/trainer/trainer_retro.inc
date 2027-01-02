static constexpr unsigned kRetroSlot = 0x8821AB7Cu, kHeadSlot = 0x378AD10Cu;
struct RetroPart { unsigned id, slot; };
std::vector<RetroPart> retroWas_;
unsigned retroKeep_ = 0;
ModelKey retroModel_ = 0;
bool retroBare_ = false, retroCopyBare_ = false;
unsigned long long retroNext_ = 0, retroSeen_ = 0, retroGoodAt_ = 0, retroCopy_ = 0, retroUntil_ = 0, retroTold_ = 0;
unsigned retroH_ = 0;
Ref retroFor_{};
int retroTries_ = 0;
std::vector<RetroPart> RetroParts(const Ref& ped) {
    std::vector<RetroPart> v;
    unsigned long long size = 0;
    const auto base = reinterpret_cast<unsigned long long>(vicat::TitleBase(&size));
    const auto obj = reinterpret_cast<unsigned long long>(shvi::entity_ptr(ped));
    unsigned id = 0, mul = 0, n = 0;
    unsigned long long tab = 0, pool = 0, at = 0, step = 0;
    unsigned short slot = 0xFFFF;
    if (!base || !obj || !vicat::SnapRead(&id, obj + 0x9C, 4) || (id & 0x3E0000u) != 0x60000u) return v;
    if (!vicat::SnapRead(&mul, base + 0x0ABBEECCu, 4) || !vicat::SnapRead(&tab, base + 0x0ABBEED8u, 8) || !vicat::SnapRead(&pool, base + 0x0ABBEEE8u, 8)) return v;
    if (!vicat::SnapRead(&slot, tab + (static_cast<unsigned long long>(id & 0x1FFFFu) * mul + 7) * 2, 2) || slot == 0xFFFF) return v;
    if (!vicat::SnapRead(&at, pool + 0x70, 8) || !vicat::SnapRead(&step, pool + 0x78, 8)) return v;
    const unsigned long long list = at + slot * step + 0xC8;
    if (!vicat::SnapRead(&n, list + 0x98, 4) || n > 300) return v;
    for (unsigned i = 0; i < n; ++i) {
        unsigned long long chunk = 0, kit = 0;
        RetroPart p{};
        if (!vicat::SnapRead(&chunk, list + 0xA0 + (i / 3) * 8, 8) || !vicat::SnapRead(&kit, chunk + (i % 3) * 0x28, 8) || !kit || !vicat::SnapRead(&p, kit + 0x50, 8)) return {};
        v.push_back(p);
    }
    return v;
}
static bool RetroHas(const std::vector<RetroPart>& v, unsigned slot) { for (const auto& p : v) if (p.slot == slot) return true; return false; }
static bool RetroKnown(const std::vector<RetroPart>& v, unsigned id) { for (const auto& p : v) if (p.id == id) return true; return false; }
bool RetroClothes(unsigned id) {
    const unsigned s = vicat::ItemSub(id);
    for (const unsigned k : {0u, 0xA8D87F11u, 0xA666BB3Du, 0x7C51462Au, 0x4BDD4939u, 0x2610E645u, 0x2282608Fu, 0x33F2E126u, 0x81DA4472u, 0x0C1E65EEu}) if (s == k) return false;
    return true;
}
std::string RetroFile() const { return WearFile(retroModel_ == 0xFBF1DAE41545B75Dull ? "trainer_retro_a.txt" : "trainer_retro_b.txt"); }
static std::string RetroLoad(const std::string& path, std::vector<RetroPart>* parts) {
    std::ifstream f(path);
    std::string pack, list;
    if (!std::getline(f, pack) || !std::getline(f, list)) return {};
    parts->clear();
    for (std::size_t a = 0; a + 17 <= list.size(); a += 18)
        parts->push_back({static_cast<unsigned>(std::strtoul(list.substr(a, 8).c_str(), nullptr, 16)), static_cast<unsigned>(std::strtoul(list.substr(a + 9, 8).c_str(), nullptr, 16))});
    return RetroHas(*parts, kHeadSlot) ? pack : std::string{};
}
bool RetroRemember(const std::vector<RetroPart>& parts) {
    const unsigned h = OutfitCreate();
    if ((h & 0xFFFF) == 0xFFFF) return false;
    static vicat::OutfitRaw r;
    if (!OutfitCapture(ctx_.ped, h)) { OutfitRelease(h); return false; }
    std::vector<RetroPart> mine;
    for (const auto& p : parts) if (p.slot != kRetroSlot) mine.push_back(p); else OutfitRemove(h, p.id);
    if (!vicat::OutfitDump(h, &r) || !r.nItems) { OutfitRelease(h); return false; }
    std::string pack = OutfitPack(r), list;
    for (const auto& p : mine) { char b[24]; std::snprintf(b, sizeof(b), "%08X:%08X,", p.id, p.slot); list += b; }
    const std::string path = RetroFile();
    { std::ofstream f(path, std::ios::trunc); f << pack << "\n" << list << "\n"; }
    std::vector<RetroPart> back;
    if (RetroLoad(path, &back) != pack || back.size() != mine.size()) { OutfitRelease(h); return false; }
    if (retroKeep_) OutfitRelease(retroKeep_);
    retroKeep_ = h, retroWas_ = mine;
    return true;
}
bool RetroBack(const Ref& who, const std::vector<RetroPart>& now, const char* why) {
    if (retroH_) return false;
    unsigned h = retroKeep_;
    bool ours = false;
    if (h) {
        static vicat::OutfitRaw r;
        if (vicat::OutfitDump(h, &r)) h = OutfitFromRaw(r, "you, as before the Retro Character"), ours = true; else h = 0;
    }
    if (!h) {
        static vicat::OutfitRaw r;
        const std::string pack = RetroLoad(RetroFile(), &retroWas_);
        if (pack.empty() || !OutfitUnpack(pack, &r)) return false;
        h = OutfitFromRaw(r, "you, from the file"), ours = true;
    }
    if (!h || !ours) return false;
    int in = 0;
    for (const auto& p : retroWas_) if (p.slot == kRetroSlot) OutfitRemove(h, p.id);
    for (const auto& p : now) {
        if (p.slot == kRetroSlot || RetroKnown(retroWas_, p.id)) continue;
        for (const auto& o : retroWas_) if (o.slot == p.slot) OutfitRemove(h, o.id);
        in += OutfitAdd(h, p.id, 0x44E21C90u) ? 1 : 0;
    }
    if (!vicat::OutfitRequest(h)) { OutfitRelease(h); return false; }
    retroH_ = h, retroFor_ = who, retroUntil_ = GetTickCount64() + 10000;
    Log(std::string("trainer: retro character: your own body goes back on (") + why + "), new pieces " + std::to_string(in));
    return true;
}
int RetroStrip(const Ref& who, const std::vector<RetroPart>& parts) {
    int n = 0;
    for (const auto& p : parts) if (p.slot != kRetroSlot) RawNative("_0xD91AA37E72B91618", {who.lo, who.hi, p.id}), ++n;
    return n;
}
void RetroOffNow() {
    const auto parts = Valid(ctx_.ped) ? RetroParts(ctx_.ped) : std::vector<RetroPart>{};
    const unsigned long long now = GetTickCount64();
    if (Valid(ShownCopy())) { flash_ = "CLOSE THE WARDROBE FIRST", flashUntil_ = now + 3000; return; }
    if (!RetroHas(parts, kRetroSlot) && (parts.empty() || RetroHas(parts, kHeadSlot))) { flash_ = "NO RETRO CHARACTER IS ON", flashUntil_ = now + 2500; return; }
    flash_ = RetroBack(ctx_.ped, {}, "from the menu") ? "BACK TO YOUR OWN BODY" : "COULD NOT LOAD YOUR BODY, PICK AN OUTFIT IN THE WARDROBE", flashUntil_ = now + 3000;
}
bool RetroOn() const { return retroBare_ || retroH_; }
void RetroTick() {
    const unsigned long long now = GetTickCount64();
    if (!Valid(ctx_.ped)) return;
    if (retroH_) {
        const std::uint64_t* id = RawNative("_0xAFA09F8BEEEE7FB7", {retroH_});
        const std::uint64_t id0 = id[0], id1 = id[1] & 0xFFFFFFFFull;
        const bool gone = !Valid(retroFor_) || !A::DOES_ENTITY_EXIST(retroFor_);
        if (!gone && (RawNative("_0xFCB8DFE9665755DB", {id0, id1})[0] & 0xFF)) {
            const bool ok = (RawNative("_0x33E80177B03DA5B6", {retroFor_.lo, retroFor_.hi, id0, id1, 0})[0] & 0xFF) != 0;
            for (const auto& p : RetroParts(retroFor_)) if (p.slot == kRetroSlot) RawNative("_0xD91AA37E72B91618", {retroFor_.lo, retroFor_.hi, p.id});
            Log(ok ? "trainer: retro character: off, your own body is on" : "trainer: retro character: the game did not dress you");
        } else if (!gone && now < retroUntil_) return;
        OutfitRelease(retroH_);
        retroH_ = 0, retroNext_ = now + 1200;
        if (Same(retroFor_, ctx_.ped)) retroBare_ = false; else retroCopyBare_ = false;
        return;
    }
    if (now < retroNext_ || outfitPending_ || wardhook::shopScreen.load()) return;
    retroNext_ = now + 250;
    const ModelKey model = ModelOf(ctx_.ped);
    if (!MaskCan(model)) return;
    if (model != retroModel_) {
        if (retroKeep_) OutfitRelease(retroKeep_);
        retroModel_ = model, retroKeep_ = 0, retroWas_.clear(), retroBare_ = false, retroSeen_ = 0, retroTries_ = 0;
    }
    const Ref shown = ShownCopy();
    const Ref who = Valid(shown) ? shown : ctx_.ped;
    const bool copy = Valid(shown);
    if (copy && retroCopy_ != copySince_) retroCopy_ = copySince_, retroCopyBare_ = false, retroTries_ = 0;
    if (!copy && (!A::IS_SCREEN_FADED_IN() || !A::IS_ENTITY_VISIBLE(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped))) return;
    const auto parts = RetroParts(who);
    if (parts.empty()) return;
    const bool retro = RetroHas(parts, kRetroSlot), head = RetroHas(parts, kHeadSlot);
    bool& bare = copy ? retroCopyBare_ : retroBare_;
    if (!retro && head) {
        bare = false, retroTries_ = 0;
        if (copy || parts.size() < 20) return;
        unsigned long long sum = parts.size();
        for (const auto& p : parts) sum += p.id * 0x9E3779B97F4A7C15ull;
        if (sum != retroSeen_) { retroSeen_ = sum, retroGoodAt_ = now + 3000; return; }
        if (retroGoodAt_ && now >= retroGoodAt_) {
            retroGoodAt_ = 0;
            if (!RetroRemember(parts) && now > retroTold_) retroTold_ = now + 60000, Log("trainer: retro character: your look could not be kept");
        }
        return;
    }
    if (retro) {
        if (bare) {
            for (const auto& p : parts) if (p.slot != kRetroSlot && !RetroKnown(retroWas_, p.id) && RetroClothes(p.id)) {
                if (retroTries_ < 3) { ++retroTries_; if (RetroBack(who, parts, "other clothes picked")) return; }
                break;
            }
        }
        if (parts.size() < 2) { bare = true; return; }
        std::vector<RetroPart> file;
        if (!retroKeep_ && RetroLoad(RetroFile(), &file).empty()) {
            if (copy || !head || !RetroRemember(parts)) {
                if (now > retroTold_) retroTold_ = now + 60000, Log("trainer: retro character: your body is not hidden, it could not be kept first");
                retroNext_ = now + 2000;
                return;
            }
        }
        if (retroWas_.empty()) retroWas_ = file;
        const int n = RetroStrip(who, parts);
        static int said = 0;
        if (said < 12) ++said, Log(std::string("trainer: retro character: ") + (copy ? "shown alone in the wardrobe, " : "on you alone, ") + std::to_string(n) + " parts hidden");
        bare = true, retroTries_ = 0, retroNext_ = now + (copy ? 300 : 1000);
        return;
    }
    if (retroTries_ < 3) { ++retroTries_; if (RetroBack(who, parts, "taken off")) return; }
    if (now > retroTold_) retroTold_ = now + 30000, Log("trainer: retro character: no head and no way to put it back; pick an outfit in the wardrobe");
}
