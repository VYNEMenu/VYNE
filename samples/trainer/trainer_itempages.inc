struct HaveCell { int kind = 0; unsigned id = 0; std::string text; };
std::map<std::pair<int, unsigned>, HaveCell> have_;
std::unordered_map<const std::string*, HaveCell*> haveOf_;
std::uint64_t haveAt_ = 0, haveInvAt_ = 0;
int haveInv_ = 0, haveCur_ = -1;
const void* havePage_ = nullptr;
const std::string* Have(int kind, unsigned id) {
    HaveCell& c = have_[{kind, id}];
    c.kind = kind, c.id = id;
    haveOf_[&c.text] = &c;
    return &c.text;
}
int HaveInv() {
    const std::uint64_t now = GetTickCount64();
    if (!haveInvAt_ || now - haveInvAt_ > 2000) haveInvAt_ = now, haveInv_ = Valid(ctx_.ped) ? InvInventoryId() : 0;
    return haveInv_;
}
int ItemCount(unsigned id) {
    const int inv = HaveInv();
    if (!inv || inv == -1 || !exists_("_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID")) return -1;
    return std::max(0, static_cast<int>(A::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, id, false)));
}
static std::vector<unsigned> ItemGrades(unsigned id) {
    for (const auto& g : item_cat::kWild) if (g[0] == id) return {g[0], g[1], g[2]};
    return {id};
}
int ItemAll(unsigned id) {
    int n = 0;
    for (const unsigned k : ItemGrades(id)) { const int c = ItemCount(k); if (c < 0) return -1; n += c; }
    return n;
}
int ThrownCount(unsigned gun) {
    if (!Valid(ctx_.ped) || !exists_("GET_PED_AMMO_TYPE_FROM_WEAPON")) return -1;
    if (!A::HAS_PED_GOT_WEAPON(ctx_.ped, gun, 0, false)) return 0;
    const unsigned type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(ctx_.ped, gun);
    return type ? A::GET_PED_AMMO_BY_TYPE(ctx_.ped, type) : -1;
}
void HaveRead(HaveCell& c) {
    int n = -1;
    if (c.kind == 2) n = ThrownCount(c.id);
    else if (c.kind != 3) {
        n = ItemAll(c.id);
        if (trunk_ && ItPlace(c.id) == 2 && n >= 0 && GetTickCount64() < trunkAt_ + 60000) n += TrunkCount(c.id);
    }
    else if (c.id == 0) n = ItemCount(rare_data::kTools[RarePick("rare.tool", std::size(rare_data::kTools))].id);
    else if (c.id == 1) n = ItemCount(rare_data::kDocs[RarePick("rare.doc", std::size(rare_data::kDocs))].id);
    else {
        const rare_data::Pack& s = rare_data::kSets[RarePick("rare.set", std::size(rare_data::kSets))];
        int got = 0;
        for (int i = 0; i < s.n; ++i) { const int k = ItemCount(rare_data::kCollect[s.from + i].id); if (k < 0) { c.text.clear(); return; } got += k > 0; }
        if (got) c.text = "Have " + std::to_string(got) + " of " + std::to_string(s.n);
        else c.text.clear();
        return;
    }
    if (n <= 0) c.text.clear();
    else c.text = "Have x" + std::to_string(n);
}
void HaveTick(shvi::ui::Menu& menu) {
    if (!menu.IsOpen() || !Valid(ctx_.ped)) return;
    const std::uint64_t now = GetTickCount64();
    const shvi::ui::Page& p = menu.Current();
    const int at = menu.Cursor();
    const bool moved = havePage_ != &p || haveCur_ != at;
    if (now - haveAt_ < (moved ? 80u : 500u)) return;
    haveAt_ = now, havePage_ = &p, haveCur_ = at;
    const auto& items = p.Items();
    for (int i = std::max(0, at - 13); i < static_cast<int>(items.size()) && i <= at + 13; ++i) {
        const std::string* s = items[static_cast<std::size_t>(i)].live;
        if (!s) continue;
        if (const auto it = haveOf_.find(s); it != haveOf_.end()) HaveRead(*it->second);
    }
}
const std::vector<unsigned>& LimitIds() {
    static const std::vector<unsigned> v = [] {
        std::vector<unsigned> o = {0x9AAA64ACu, 0x2144350Eu, 0x6D3194F3u, 0x5633F9D5u, 0xF84B15C2u, 0x03B11851u};
        for (const auto& r : item_cat::kItems) if (r.cat >= 8 && r.cat <= 13 && r.id != 0x7C407083u) o.push_back(r.id);
        for (const auto& g : item_cat::kWild) o.push_back(g[1]), o.push_back(g[2]);
        std::sort(o.begin(), o.end());
        return o;
    }();
    return v;
}
const Feature* itemPast_ = nullptr;
void LimitTick() {
    if (!itemPast_) itemPast_ = Find("item.past");
    const Feature* f = itemPast_;
    wardhook::limSet.store(f && f->on ? &LimitIds() : nullptr, std::memory_order_release);
}
void LimitLift(unsigned a, unsigned b, int ms) {
    const Feature* f = Find("item.past");
    if (!f || !f->on) return;
    wardhook::limItem[0].store(a), wardhook::limItem[1].store(b), wardhook::limEnd.store(GetTickCount64() + ms);
}

static constexpr unsigned kInBag[] = {
    0x0C464432u, 0x0E75D177u, 0x1447376Bu, 0x1D212B37u, 0x1E04E7AFu, 0x20B875FCu, 0x2344AD8Cu, 0x38AA25DFu, 0x3E0C42F6u, 0x446B2FFDu,
    0x4D394EFDu, 0x661B9048u, 0x700874C8u, 0x849EFA14u, 0x8F07F1C7u, 0x8F9D8CFAu, 0x961EDE90u, 0xB09043FBu, 0xB6FB86EDu, 0xB86E6A13u,
    0xBEFB879Fu, 0xC4068DE5u, 0xC79E8AFAu, 0xC7E59BACu, 0xCD1039BDu, 0xD298FD10u, 0xE60D02F5u, 0xE9B7B1C7u, 0xED5FEE9Fu, 0xF0C21B48u,
    0xF7E34C21u, 0xFAEF2A6Au,
};
static constexpr unsigned kInCar[] = {
    0x0043FA87u, 0x07152EAEu, 0x09B0EC87u, 0x0B16134Bu, 0x22E270EFu, 0x25AE7E2Eu, 0x2D3B4F13u, 0x2EE67FFCu, 0x40EF866Bu, 0x49128045u,
    0x65BBF8FBu, 0x6CC40F2Cu, 0x6D43D8E2u, 0x6DD5A792u, 0x8C703474u, 0x8DF809C7u, 0x92E263E5u, 0x9A821808u, 0x9CE8D88Du, 0xAF8C8D6Du,
    0xB12A1B9Du, 0xB15E672Fu, 0xB9118460u, 0xC8F1C812u, 0xDBEAE94Fu, 0xE03C56BAu, 0xE31BB532u, 0xE3248CD4u, 0xE7E30298u, 0xEE36F420u,
    0xF772480Au, 0xF8A4A41Bu,
};

static constexpr unsigned kHoldIds[] = {
    0x016F1802u, 0x02874CE7u, 0x08C43C79u, 0x0C6E5DB4u, 0x140FB29Au, 0x1B00D542u, 0x1B91FBFBu, 0x1BFBEE46u, 0x24E8FFC5u, 0x258B0101u,
    0x25AE7E2Eu, 0x2BEDA44Au, 0x2C9435B6u, 0x2E232A99u, 0x306775F6u, 0x367DE062u, 0x396F1939u, 0x3C9C3511u, 0x3F9C09B6u, 0x40E3C482u,
    0x40EF866Bu, 0x422829A1u, 0x5377EBC6u, 0x559C7B9Fu, 0x590FF684u, 0x644970A6u, 0x65F8D66Fu, 0x69BC5388u, 0x6CE9804Cu, 0x71368DCFu,
    0x74D97430u, 0x835296DDu, 0x84648FA4u, 0x980A7E5Eu, 0x9A004546u, 0x9ACF60DCu, 0xA1DE5A95u, 0xA3E67035u, 0xA8B4C17Au, 0xA97B9828u,
    0xAA685F49u, 0xAEF4A2D2u, 0xB1162090u, 0xB12A1B9Du, 0xB15E672Fu, 0xB34B51F9u, 0xB6332257u, 0xB81389FEu, 0xB8399391u, 0xB9118460u,
    0xBD76596Eu, 0xC2AF49A0u, 0xDBEAE94Fu, 0xDBECA8C0u, 0xDD0AC33Au, 0xE3248CD4u, 0xE4679774u, 0xE7DB948Fu, 0xE7E30298u, 0xEB2F2D22u,
    0xEE36F420u, 0xF1141769u, 0xF3B3957Bu, 0xF6267653u, 0xF6F998E4u, 0xF7680B7Au, 0xF8A4A41Bu, 0xFB46C2FDu,
};
template <std::size_t N> static bool ItIn(const unsigned (&t)[N], unsigned id) { return std::binary_search(std::begin(t), std::end(t), id); }
static unsigned ItemMain(unsigned id) {
    for (const auto& g : item_cat::kWild) if (g[1] == id || g[2] == id) return g[0];
    return id;
}
static int ItCat(unsigned id) { const unsigned m = ItemMain(id); for (const auto& r : item_cat::kItems) if (r.id == m) return r.cat; return -1; }
static bool ItHoldable(unsigned id) { return ItIn(kHoldIds, id); }
static constexpr unsigned kFoodHeld[] = {
    0x02EF44A1u, 0x13B4FEE7u, 0x154D89E3u, 0x18C045A9u, 0x19C81959u, 0x1AB9365Eu, 0x1B7B1428u, 0x208050A0u, 0x26363A74u, 0x2762C3F1u, 0x285FAF60u, 0x2F2D6317u, 0x2F972394u, 0x318A8CB6u,
    0x34E1CFDBu, 0x3F456D08u, 0x441E9C60u, 0x446678F4u, 0x44F7A328u, 0x4BDADCCDu, 0x52250AF6u, 0x53F3BBE1u, 0x5E20C5B8u, 0x61A7BD38u, 0x61E29415u, 0x6340267Au, 0x6628B0D3u, 0x6D88237Du,
    0x6F39624Bu, 0x76A21458u, 0x76C0DA68u, 0x79AAB4AFu, 0x8514ACF0u, 0x86A007DEu, 0x884D3CB0u, 0x8930C121u, 0x8EAC3184u, 0x8F4C46D5u, 0x907F3516u, 0x921841FBu, 0x93C9E1E9u, 0x9432A88Bu,
    0x9445D575u, 0xA0650EDAu, 0xAE2E2A2Cu, 0xB14C2573u, 0xB5386994u, 0xB57A5F69u, 0xB8DE0169u, 0xBC6B0DE8u, 0xBF00AE66u, 0xC247970Fu, 0xC79B41BFu, 0xCBF6DE6Cu, 0xCC0CB909u, 0xD1CCBB24u,
    0xD53DAB28u, 0xDD04D187u, 0xE035C879u, 0xE0C79FAEu, 0xEE7A5967u, 0xEEE076B4u, 0xF157ABB5u, 0xF7640713u, 0xFA1EEE7Cu, 0xFAAC7030u,
};
static bool ItFood(unsigned id) { const int c = ItCat(id); return c == 8 || c == 9; }
static bool ItToRead(unsigned id) { const int c = ItCat(id); return c >= 2 && c <= 5; }
static int ItPlace(unsigned id) { return ItIn(kInBag, id) ? 1 : ItIn(kInCar, id) || ItCat(id) == 12 ? 2 : 0; }


static constexpr unsigned kBagItems[] = {0x8C703474u, 0x7B719277u, 0xAE2777E2u, 0x970D49AEu, 0x48AF2CEBu, 0x352A05E1u, 0x5E735873u, 0x0F8B3AA4u, 0xFAE51158u, 0x1D37D4E9u, 0xCAF9B06Eu, 0xBD1414A3u, 0xEAC6F008u, 0xDFFCDA74u, 0x8F43B903u, 0x8C703474u, 0x8C703474u, 0x8C703474u, 0x8C703474u};
int bagCar_ = 0;
bool bagMine_ = false, bagOn_ = false;
bool bagPlain_ = false;
std::vector<std::pair<unsigned, int>> bagKept_;
std::uint64_t bagCheckAt_ = 0, bagRemoveAsk_ = 0;
std::uint64_t bagAt_ = 0, bagShowAt_ = 0, bagLeft_ = 0;
Ref BagNow() {
    if (wearStage_ == 7 && WearLives() && Same(wearPed_, ctx_.ped)) return wear_;
    if (!Valid(ctx_.ped) || !exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING")) return Ref{};
    const Ref c = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped);
    if (!Valid(c) || !A::DOES_ENTITY_EXIST(c)) return Ref{};
    const ModelKey m = ModelOf(c);
    return m == kDuffleA || m == kDuffleB ? c : Ref{};
}
static bool IsBag(unsigned id) { return std::find(std::begin(kBagItems), std::end(kBagItems), id) != std::end(kBagItems); }
unsigned BagIn(int inv) {
    if (!inv || inv == -1) return 0;
    for (std::size_t i = 0; i < 15; ++i) if (static_cast<int>(A::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, kBagItems[i], false)) > 0) return kBagItems[i];
    return 0;
}
unsigned BagOnMe() { return BagIn(HaveInv()); }
bool BagCar() {
    if (BagIn(bagCar_)) return true;
    bagCar_ = 0;
    if (!Valid(ctx_.ped)) return false;
    std::vector<Ref> cars;
    if (ctx_.inVehicle && Valid(ctx_.veh)) cars.push_back(ctx_.veh);
    else cars = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 10.0f, false);
    for (std::size_t i = 0; i < cars.size() && i < 6; ++i) {
        if (!A::DOES_ENTITY_EXIST(cars[i])) continue;
        const int inv = static_cast<int>(RawNative("_0xE4281958371DFEEC", {cars[i].lo, cars[i].hi})[0]);
        if (BagIn(inv)) { bagCar_ = inv; return true; }
    }
    return false;
}
bool bagLinkOk_ = false;
bool BagGuid(unsigned bag, unsigned char out[16]) { return bag && exists_("_INVENTORY_GET_INVENTORY_ITEM_CHILD") && InvFindGun(HaveInv(), bag, 0, out); }
bool ItemTake(unsigned id, bool all) {
    alignas(16) unsigned char g[32] = {};
    const int had = ItemCount(id);
    if (had <= 0) return false;
    if (!BagGuid(id, g)) { char e[90]; std::snprintf(e, sizeof(e), "trainer: item: %08X was not found among your things, not taken away", id); Log(e); return false; }
    const int rc = GrDelete(g, kGrWhy[0]);
    int now = ItemCount(id), rd = 0;
    if (all && now >= had) {
        rd = static_cast<int>(RawNative("_0x3785B81DE362C478", {InvArg(HaveInv()), reinterpret_cast<std::uint64_t>(g)})[0]);
        now = ItemCount(id);
    }
    char b[130]; std::snprintf(b, sizeof(b), "trainer: item: %08X taken away: %d then %d, %d -> %d", id, rc, rd, had, now); Log(b);
    return true;
}
void BagInside(std::vector<std::pair<unsigned, int>>& v) { v.clear(); for (unsigned id : kInBag) if (const int n = ItemCount(id); n > 0) v.push_back({id, n}); }
bool BagLink() {
    const unsigned bag = BagOnMe();
    bagLinkOk_ = false;
    if (!bag) return true;
    alignas(16) static unsigned char g[32];
    std::memset(g, 0, sizeof(g));
    BagInside(bagKept_);
    const bool ok = BagGuid(bag, g);
    if (ok) RawNative("_0x9B10D2F10DC7C11E", {InvArg(HaveInv()), wear_.lo, wear_.hi, reinterpret_cast<std::uint64_t>(g)});
    bagLinkOk_ = ok;
    bagCheckAt_ = ok ? GetTickCount64() + 1500 : 0;
    char b[150]; std::snprintf(b, sizeof(b), "trainer: stash bag: %s, %zu kinds of things in it", ok ? "the visible one is the one in your things" : "its own number was not found, no visible one", bagKept_.size()); Log(b);
    return ok;
}
void BagOff() {
    const Ref r = BagNow();
    if (wearStage_) WearDrop();
    else if (Valid(r)) { Ref o = r; A::DETACH_CARRIABLE_ENTITY(o, false, false); A::DETACH_ENTITY(o, true, true); A::DELETE_OBJECT(shvi_p2u(&o)); }
    wearGive_ = 0, bagCheckAt_ = 0, bagOn_ = false, bagLeft_ = 0;
    if (const unsigned bag = BagOnMe()) ItemTake(bag, true);
}
void BagCheck() {
    bagCheckAt_ = 0;
    std::vector<std::pair<unsigned, int>> lost;
    for (const auto& k : bagKept_) if (const int n = ItemCount(k.first); n < k.second) lost.push_back({k.first, k.second - std::max(0, n)});
    char b[120]; std::snprintf(b, sizeof(b), "trainer: stash bag: %zu of %zu kinds are gone after it went on your back", lost.size(), bagKept_.size()); Log(b);
    if (lost.empty()) return;
    BagOff();
    bagPlain_ = true;
    for (const auto& k : lost) { ItJob j; j.id = k.first, j.want = k.second, j.name = "Your things", j.quiet = true, j.at = GetTickCount64() + 500; itQ_.push_back(j); }
}
void BagRemove() {
    const std::uint64_t now = GetTickCount64();
    std::vector<std::pair<unsigned, int>> in;
    BagInside(in);
    const bool any = BagOnMe() || wearGive_ || wearStage_ || Valid(BagNow());
    if (!any) { WswSay(BagCar() ? "YOUR STASH BAG IS IN THE CAR. TAKE IT OUT FIRST" : "YOU HAVE NO STASH BAG ON"); return; }
    if (!in.empty() && now > bagRemoveAsk_) { bagRemoveAsk_ = now + 15000; WswSay("THIS ALSO REMOVES WHAT IS IN IT (" + std::to_string(in.size()) + " KINDS). PRESS AGAIN TO DO IT", 6000); return; }
    bagRemoveAsk_ = 0;
    std::erase_if(itQ_, [](const ItJob& j) { return ItPlace(j.id) == 1; });
    bagMine_ = false, bagKept_.clear(), BagForget();
    BagOff();
    WswSay(BagOnMe() ? "THE GAME KEEPS THIS STASH BAG" : "STASH BAG REMOVED", 2500);
}
std::vector<std::pair<unsigned, int>> bagHas_;
Ref bagPed_{};
std::uint64_t bagLow_ = 0, bagBackAt_ = 0;
int bagBack_ = 0;
bool bagGone_ = false;
static std::vector<std::pair<unsigned, int>> BagMissing(const std::vector<std::pair<unsigned, int>>& had, const std::vector<std::pair<unsigned, int>>& in) {
    std::vector<std::pair<unsigned, int>> o;
    for (const auto& h : had) {
        int n = 0;
        for (const auto& k : in) if (k.first == h.first) n = k.second;
        if (n < h.second) o.push_back({h.first, h.second - n});
    }
    return o;
}
void BagForget() { bagHas_.clear(), bagLow_ = 0, bagBack_ = 0, bagGone_ = false; }
void BagKeep(std::uint64_t now) {
    if (bagGone_) {
        bagGone_ = false, bagLow_ = 0;
        if (Same(bagPed_, ctx_.ped)) bagBack_ = bagHas_.empty() ? 0 : 4, bagBackAt_ = now + 900;
        else BagForget();
    }
    bagPed_ = ctx_.ped;
    std::vector<std::pair<unsigned, int>> in;
    BagInside(in);
    const auto miss = BagMissing(bagHas_, in);
    if (bagBack_ > 0) {
        if (now < bagBackAt_) return;
        char b[150];
        if (miss.empty()) { bagBack_ = 0; std::snprintf(b, sizeof(b), "trainer: stash bag: back on you with all %zu kinds in it", bagHas_.size()); Log(b); return; }
        --bagBack_, bagBackAt_ = now + 900;
        std::snprintf(b, sizeof(b), "trainer: stash bag: back on you without %zu of %zu kinds, %s", miss.size(), bagHas_.size(), bagBack_ ? "putting them back" : "the game does not take them"); Log(b);
        if (!bagBack_) { bagHas_ = in; WswSay("THE STASH BAG LOST SOME OF ITS THINGS", 4000); return; }
        unsigned long long size = 0;
        unsigned char* base = vicat::TitleBase(&size);
        LimitTick();
        if (base) for (const auto& k : miss) LimitLift(k.first, 0, 2500), vicat::GiveItem(base, k.first, k.second);
        haveAt_ = 0;
        return;
    }
    if (miss.empty()) { bagHas_ = in, bagLow_ = 0; return; }
    if (!bagLow_) bagLow_ = now;
    else if (now > bagLow_ + 3000) bagHas_ = in, bagLow_ = 0;
}
void BagTick(std::uint64_t now) {
    if (bagCheckAt_ && now >= bagCheckAt_ && wearStage_ == 7) BagCheck();
    if (now < bagAt_ || (!bagMine_ && !wearGive_)) return;
    bagAt_ = now + 500;
    if (!Valid(ctx_.ped)) return;
    const unsigned bag = BagOnMe();
    if (!bag) {
        if (bagOn_) bagOn_ = false, bagLeft_ = now, bagGone_ = true, Log("trainer: stash bag: no longer on you");
        if (bagLeft_ && now < bagLeft_ + 15000 && BagCar()) bagLeft_ = 0, Log("trainer: stash bag: it is in the vehicle, things go in there");
        return;
    }
    if (!bagOn_) bagOn_ = true, bagLeft_ = 0, bagCar_ = 0, bagShowAt_ = now + 1500;
    BagKeep(now);
    if (now < bagShowAt_ || ctx_.inVehicle) return;
    if (!Valid(BagNow())) { if (!wearGive_ && !bagPlain_) wearGive_ = BagStyle(bag), wearFails_ = 0, bagShowAt_ = now + 8000; return; }
}
static int BagStyle(unsigned bag) { for (int i = 0; i < 15; ++i) if (kBagItems[i] == bag) return i + 1; return 1; }
int trunk_ = 0;
std::uint64_t trunkAt_ = 0;
int TrunkCount(unsigned id) { return trunk_ && trunk_ != -1 ? std::max(0, static_cast<int>(A::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(trunk_, id, false))) : 0; }
bool LastCar() {
    trunk_ = 0;
    if (!Valid(ctx_.ped)) return false;
    const Ref v = ctx_.inVehicle && Valid(ctx_.veh) ? ctx_.veh : static_cast<Ref>(A::GET_PLAYERS_LAST_VEHICLE());
    if (!Valid(v) || !A::DOES_ENTITY_EXIST(v)) return false;
    const int inv = static_cast<int>(RawNative("_0xE4281958371DFEEC", {v.lo, v.hi})[0]);
    if (!inv || inv == -1) return false;
    trunk_ = inv, trunkAt_ = GetTickCount64();
    return true;
}
bool TrunkFind() {
    trunk_ = 0;
    if (!Valid(ctx_.ped)) return false;
    std::vector<Ref> cars;
    if (ctx_.inVehicle && Valid(ctx_.veh)) cars.push_back(ctx_.veh);
    else cars = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 10.0f, false);
    for (std::size_t i = 0; i < cars.size() && i < 4; ++i) {
        if (!A::DOES_ENTITY_EXIST(cars[i])) continue;
        const int inv = static_cast<int>(RawNative("_0xE4281958371DFEEC", {cars[i].lo, cars[i].hi})[0]);
        if (inv && inv != -1) { trunk_ = inv, trunkAt_ = GetTickCount64(); return true; }
    }
    return false;
}
struct ItJob { unsigned id = 0; int want = 0, before = 0, stage = 0; std::uint64_t at = 0; std::string name; int next = 0, inCar = 0; bool quiet = false; std::uint64_t end = 0; int mended = 0; bool last = false; };
std::deque<ItJob> itQ_;
std::map<unsigned, int> itMany_;
int& ItMany(unsigned id) { return itMany_.try_emplace(id, 1).first->second; }
void ItGive(unsigned id, const std::string& name, int n, bool last = false) {
    if (lpNow_ != LP_NONE) LpType(LP_NONE);
    if (!itQ_.empty() && itQ_.back().id == id && itQ_.back().last == last && itQ_.back().stage == 0) { itQ_.back().want = std::min(9999, itQ_.back().want + std::max(1, n)); return; }
    if (itQ_.size() >= 12) { WswSay("WAIT, THE LAST ONES ARE STILL COMING IN"); return; }
    ItJob j;
    j.last = last, j.id = id, j.want = std::max(1, n), j.name = name;
    itQ_.push_back(j);
}
static bool ItAmmo(unsigned id) { for (const auto& r : item_cat::kItems) if (r.id == id) return r.cat == 15; return false; }
void ItTick(std::uint64_t now) {
    if (itQ_.empty() || !Valid(ctx_.ped)) return;
    ItJob& j = itQ_.front();
    if (now < j.at) return;
    LimitTick();
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    char b[200];
    if (j.last && j.stage == 0) {
        const std::string up = SvUp(j.name);
        if (!LastCar()) { WswSay("DRIVE A VEHICLE FIRST: YOUR LAST ONE IS GONE OR KEEPS NOTHING", 3500); itQ_.pop_front(); return; }
        LimitLift(j.id, 0, 2500);
        j.inCar = TrunkCount(j.id);
        const int rv = base ? vicat::GiveItemTo(base, trunk_, j.id, j.want) : -1;
        std::snprintf(b, sizeof(b), "trainer: item: %08X x%d into the last vehicle (%d), had %d", j.id, j.want, rv, j.inCar); Log(b);
        if (rv == 1) { j.stage = 2, j.at = now + 50, j.end = now + 1500; return; }
        WswSay(up + (rv ? ": NOT POSSIBLE ON THIS GAME VERSION" : ": YOUR LAST VEHICLE CAN'T TAKE IT"), 3500);
        itQ_.pop_front();
        return;
    }
    if (j.stage == 0) {
        j.before = ItemCount(j.id);
        if (j.before >= 9999) { WswSay(SvUp(j.name) + ": YOU HAVE 9999, THAT IS THE MOST", 2500); itQ_.pop_front(); return; }
        if (j.before > 0) j.want = std::min(j.want, 9999 - j.before);
        LimitLift(j.id, 0, 2500);
        const bool bagged = ItPlace(j.id) == 1;
        if (IsBag(j.id)) { bagMine_ = true; if (!BagOnMe()) BagForget(); }
        if (bagged && !BagOnMe() && BagCar()) {
            trunk_ = bagCar_, trunkAt_ = now, j.inCar = TrunkCount(j.id);
            const int rv = base ? vicat::GiveItemTo(base, bagCar_, j.id, j.want) : -1;
            std::snprintf(b, sizeof(b), "trainer: item: %08X x%d into the bag in the vehicle (%d), had %d", j.id, j.want, rv, j.inCar); Log(b);
            if (rv == 1) { j.stage = 2, j.at = now + 50, j.end = now + 1500; return; }
            WswSay(SvUp(j.name) + ": YOUR STASH BAG IS IN THE CAR AND TAKES NO MORE OF IT", 3500);
            itQ_.pop_front();
            return;
        }
        const int rc = base ? vicat::GiveItem(base, j.id, j.want) : -1;
        std::snprintf(b, sizeof(b), "trainer: item: %08X x%d asked (%d), had %d", j.id, j.want, rc, j.before); Log(b);
        j.stage = 1, j.at = now + (rc == 1 ? 50 : 1), j.end = rc == 1 ? now + 1500 : 0;
        return;
    }
    const std::string up = SvUp(j.name);
    if (j.stage == 2) {
        const int in = TrunkCount(j.id);
        if (in <= j.inCar && now < j.end) { j.at = now + 50; return; }
        std::snprintf(b, sizeof(b), "trainer: item: %08X in the vehicle now %d (had %d)", j.id, in, j.inCar); Log(b);
        if (in > j.inCar) { if (j.last && holdBeast_ && holdId_ == j.id) HoldGone(); WswSay(up + (j.last ? ": IN YOUR LAST VEHICLE" : ": IN THE VEHICLE NEXT TO YOU") + (in > 1 ? ", " + std::to_string(in) + " THERE" : ""), 3000); haveAt_ = 0; itQ_.pop_front(); return; }
        if (j.last) { WswSay(up + ": YOUR LAST VEHICLE CAN'T TAKE IT, IT MAY BE FULL", 3500); itQ_.pop_front(); return; }
        j.stage = 1, j.end = 0;
    }
    if (j.stage == 6) {
        if (const unsigned bag = BagOnMe()) {
            Log("trainer: stash bag: it is among your things now");
            if (bagPlain_ || ctx_.inVehicle) { j.stage = 0, j.next = 0, j.at = now; return; }
            wearGive_ = BagStyle(bag);
            wearFails_ = 0, wearNext_ = 0, bagShowAt_ = now + 8000;
            j.stage = 7, j.at = now + 50, j.end = now + 6000;
            return;
        }
        if (now < j.end) { j.at = now + 50; return; }
        Log("trainer: stash bag: the game did not give it");
        WswSay(up + ": THE GAME DID NOT GIVE YOU A STASH BAG", 4000);
        itQ_.pop_front();
        return;
    }
    if (j.stage == 7) {
        const bool on = wearStage_ == 7 && now > wearAt_ + 400;
        if (!on && !bagPlain_ && now < j.end) { j.at = now + 50; return; }
        Log(on ? "trainer: stash bag: it is on your back, now the things" : "trainer: stash bag: no visible one, the things go in anyway");
        j.stage = 0, j.next = 0, j.at = now;
        return;
    }
    const int have = ItemCount(j.id), place = ItPlace(j.id);
    if (j.stage == 1 && have >= 0 && have <= j.before && now < j.end) { j.at = now + 50; return; }
    while (j.stage == 1 && have >= 0 && have <= j.before && base && j.next < 5) {
        const int step = j.next++;
        if (step == 0 && place == 2 && ItHoldable(j.id) && !ctx_.inVehicle) {
            const unsigned id = j.id;
            const std::string name = j.name;
            itQ_.pop_front();
            HoldItem(id, name, false);
            return;
        }
        if (place == 1) {
            if (step == 0 && !BagOnMe()) {
                const unsigned bag = kBagItems[0];
                BagForget();
                const int rc = vicat::GiveItem(base, bag, 1);
                std::snprintf(b, sizeof(b), "trainer: stash bag: %08X asked for (%d)", bag, rc); Log(b);
                bagMine_ = true;
                j.stage = 6, j.end = now + (rc == 1 ? 4000 : 0), j.at = now + 50;
                return;
            }
            if (step == 0 && j.mended < 2 && BagOnMe()) {
                std::vector<std::pair<unsigned, int>> in;
                BagInside(in);
                if (in.empty()) {
                    Log("trainer: stash bag: the one on you takes nothing, a new one instead");
                    if (bagLinkOk_ && wearStage_ == 7) bagPlain_ = true, Log("trainer: stash bag: linked and still refused: no visible one from now on");
                    BagOff();
                    ++j.mended, j.stage = 0, j.next = 0, j.at = now + 600;
                    return;
                }
            }
            break;
        }
        if (step == 1 && place == 2 && TrunkFind()) {
            j.inCar = TrunkCount(j.id);
            const int rc = vicat::GiveItemTo(base, trunk_, j.id, j.want);
            std::snprintf(b, sizeof(b), "trainer: item: %08X x%d into vehicle inventory %08X (%d), had %d", j.id, j.want, trunk_, rc, j.inCar); Log(b);
            if (rc == 1) { j.stage = 2, j.at = now + 50, j.end = now + 1500; return; }
        }
        if (step == 4 && !place && !ItAmmo(j.id)) {
            const int rc = vicat::GiveWeapon(base, j.id, 0);
            std::snprintf(b, sizeof(b), "trainer: item: %08X not in (have %d), tried as a gun part (%d)", j.id, have, rc); Log(b);
            if (rc == 1) { j.stage = 5, j.at = now + 900; return; }
        }
    }
    std::snprintf(b, sizeof(b), "trainer: item: %08X now %d", j.id, have); Log(b);
    if (have < 0) WswSay(up + ": COULD NOT READ YOUR INVENTORY");
    else if (have <= j.before && place == 2) WswSay(up + (trunk_ ? ": THAT VEHICLE HAS NO ROOM FOR IT" : ": TOO BIG FOR YOUR POCKETS, STAND NEXT TO A CAR AND IT GOES IN THERE"), 4500);
    else if (have <= j.before) WswSay(have > 0 ? up + ": THE GAME KEEPS NO MORE THAN " + std::to_string(have) : up + ": THE GAME DID NOT TAKE IT", 3500);
    else if (have < j.before + j.want) WswSay(up + ": ONLY " + std::to_string(have - j.before) + " FIT, YOU HAVE " + std::to_string(have), 3500);
    else WswSay(up + ": YOU HAVE " + std::to_string(have), 2500);
    haveAt_ = 0;
    itQ_.pop_front();
}
void ItAll(int c) {
    const std::string what = std::string("EVERYTHING IN ") + SvUp(item_cat::kCats[c]);
    if (!RareSure(what)) return;
    RareStart(what);
    std::size_t bag = 0;
    for (const auto& r : item_cat::kItems) if (r.cat == c && ItemCount(r.id) <= 0) {
        if (ItPlace(r.id) == 1) itQ_.push_back({r.id, 1, 0, 0, 0, r.name}), ++bag;
        else rareQ_.push_back({r.id, 1, 0, 0});
    }
    if (rareQ_.empty() && !bag) WswSay("YOU ALREADY HAVE ONE OF EACH");
}
Ref heldMine_{};
static constexpr unsigned kHoldWays[] = {0, 0x89406FF3u, 0x15205D74u, 0x43F18721u, 0x0D323CC0u, 0x54715E90u, 0x30BC764Eu, 0x9A0EB7BCu, 0xE963CBE4u, 0x8113545Au,
                                         0xDB25C84Au, 0x1747DD87u, 0x5EFDA085u, 0x2EF69454u, 0xC019D1BAu, 0x37698242u, 0xF381087Cu};
static constexpr unsigned kHoldHands[] = {0, 0xC9843C43u, 0xE4B1CF68u};
static const std::vector<std::string>& HoldWayNames() {
    static const std::vector<std::string> k = {"The item's own", "Like a snack", "Like a bottle", "Like a tall drink", "Like a coffee cup", "Like a 6-pack", "Like a joint", "Like a cigar", "Like a phone", "Like a wallet",
                                               "Like a package", "Like a grocery bag", "Like a tote bag", "Like a briefcase", "Like a paint can", "Like a propane tank", "Like a duffel bag"};
    return k;
}
static const std::vector<std::string>& HoldHandNames() { static const std::vector<std::string> k = {"The game picks", "Left hand", "Right hand"}; return k; }
int holdWay_ = 0, holdHand_ = 0;
unsigned holdId_ = 0;
std::string holdName_;
std::uint64_t holdAgain_ = 0;
bool holdPlain_ = false, holdAsked_ = false;
char holdPh_ = 0;
unsigned holdForce_ = 0;
void HoldMoved() { if (holdId_ && !holdBeast_ && Valid(heldMine_)) holdAgain_ = GetTickCount64() + 450; }
static constexpr struct { unsigned id; unsigned long long model; } kHoldModels[] = {
    {0x016F1802u, 0xF111A56D59B9260Aull}, {0x02874CE7u, 0xC5A1B1AAD79B45B7ull}, {0x08C43C79u, 0x5E0D05F1FA64E09Bull},
    {0x0C6E5DB4u, 0x22CABB3E8390326Eull}, {0x140FB29Au, 0xF98D6F3E7DF1BBA2ull}, {0x1B00D542u, 0xFB635F8B4968ED0Cull},
    {0x1B91FBFBu, 0x3D8CC59D3040AA0Aull}, {0x1BFBEE46u, 0x54CFF44E6D195BEDull}, {0x24E8FFC5u, 0x5B1FE133B841CA87ull},
    {0x258B0101u, 0x0051D56338443191ull}, {0x25AE7E2Eu, 0x77272339D49FD869ull}, {0x2BEDA44Au, 0x19974147931F8C1Cull},
    {0x2C9435B6u, 0xC3FD797A0FA6A16Cull}, {0x2E232A99u, 0xEDE3DDAAD73BF554ull}, {0x306775F6u, 0x1867BC106B694783ull},
    {0x367DE062u, 0x2A96DD16C7BC27D2ull}, {0x396F1939u, 0xBAAA505D66034FD3ull}, {0x3C9C3511u, 0x8D0D515E6493C977ull},
    {0x3F9C09B6u, 0x2EB3E4ACF88E2382ull}, {0x40E3C482u, 0xE370CBFD697A9F41ull}, {0x40EF866Bu, 0xC85F10B2ADAAB5B6ull},
    {0x422829A1u, 0x5E0D05F1FA64E09Bull}, {0x5377EBC6u, 0xB3169521DC556A0Cull}, {0x559C7B9Fu, 0x2B38A9516FC946FFull},
    {0x590FF684u, 0x3959129FBC478945ull}, {0x644970A6u, 0x9636C37B92D8F2B4ull}, {0x65F8D66Fu, 0x8F1F429493AB7C2Bull},
    {0x69BC5388u, 0x8007D21B0EA43A29ull}, {0x6CE9804Cu, 0x5C56D5C3B03D3829ull}, {0x71368DCFu, 0x63E67EF163119DEEull},
    {0x74D97430u, 0xEC82D40A1A6FD6E5ull}, {0x835296DDu, 0x9D3FA4F83A30EC23ull}, {0x84648FA4u, 0x27FF07A669B198F4ull},
    {0x980A7E5Eu, 0x5E0D05F1FA64E09Bull}, {0x9A004546u, 0x1450EA743A5583A9ull}, {0x9ACF60DCu, 0x63E67EF163119DEEull},
    {0xA1DE5A95u, 0x954972CC61470DE4ull}, {0xA3E67035u, 0xEBA1766A34A12F14ull}, {0xA8B4C17Au, 0x4024D3AD38AE6F91ull},
    {0xA97B9828u, 0x669133015EE23D27ull}, {0xAA685F49u, 0xF9813B3216A9D619ull}, {0xAEF4A2D2u, 0x8F8252DB856ED8F4ull},
    {0xB1162090u, 0x3A704BD50B8631C6ull}, {0xB12A1B9Du, 0xA6B842049FCDD461ull}, {0xB15E672Fu, 0x8A5F858AE77F6CA6ull},
    {0xB34B51F9u, 0x4F341E90BF8CBB20ull}, {0xB6332257u, 0xAD6934FC68B478EDull}, {0xB81389FEu, 0x79D5F9258DE58695ull},
    {0xB8399391u, 0xE1AAF843738BB8EDull}, {0xB9118460u, 0x3BE1B08615FBF1CEull}, {0xBD76596Eu, 0x6E6BBFBF28065B0Dull},
    {0xC2AF49A0u, 0x0819AF5D6B47C29Cull}, {0xDBEAE94Fu, 0x60338674346D1BE4ull}, {0xDBECA8C0u, 0x062C98419A15F437ull},
    {0xDD0AC33Au, 0x98FFB9E2F5613DDFull}, {0xE3248CD4u, 0xA4FBD63D9CC00FF0ull}, {0xE4679774u, 0x54CFF44E6D195BEDull},
    {0xE7DB948Fu, 0xB53C4450509382F0ull}, {0xE7E30298u, 0x77272339D49FD869ull}, {0xEB2F2D22u, 0x3A704BD50B8631C6ull},
    {0xEE36F420u, 0x273074FB26418A13ull}, {0xF1141769u, 0x41DA059CD58CCB42ull}, {0xF3B3957Bu, 0x54CFF44E6D195BEDull},
    {0xF6267653u, 0xA1BB9929E9154DA1ull}, {0xF6F998E4u, 0x5E0D05F1FA64E09Bull}, {0xF7680B7Au, 0x69E30E7FA7364863ull},
    {0xF8A4A41Bu, 0x77272339D49FD869ull}, {0xFB46C2FDu, 0x0632982217EFE590ull},
};
static unsigned long long HoldModel(unsigned id) {
    const char* why = "";
    unsigned long long size = 0;
    if (const unsigned long long m = vicat::ItemModel(vicat::TitleBase(&size), id, &why)) return m;
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: item %08X: no model from the game: %s", id, why); Log(b);
    for (const auto& r : kHoldModels) if (r.id == id) return r.model;
    return 0;
}
bool holdBeast_ = false;
struct HoldNow { int stage = 0; Ref before{}, it{}; ModelKey model = 0; std::uint64_t at = 0, end = 0; std::uint32_t grip = 0; std::string name; bool food = false; } hold_;
void HoldSay(const std::string& s) { hold_ = HoldNow{}; Log("trainer: hold: " + s); WswSay(s, 3500); }
bool Using() { return Valid(ctx_.ped) && exists_("IS_PED_RUNNING_TASK_ITEM_INTERACTION") && A::IS_PED_RUNNING_TASK_ITEM_INTERACTION(ctx_.ped, false); }
struct FoodNow { unsigned id = 0; std::string name; std::uint64_t at = 0, till = 0; bool hold = false, want = false, on = false; int had = 0; } food_;
std::uint64_t biteTill_ = 0, biteAsk_ = 0; bool foodDown_ = false; int foodSaid_ = 0;
void FoodEnd() { foodhook::ped.store(0), foodhook::bite.store(0), foodhook::step.store(0), food_.on = food_.want = false, biteTill_ = biteAsk_ = 0; }
bool FoodStart() {
    unsigned long long size = 0;
    const unsigned group = vicat::UseGroup(vicat::TitleBase(&size), food_.id);
    food_.had = -1;
    foodhook::bites.store(0), foodhook::bite.store(0), foodhook::step.store(0), foodhook::next.store(0);
    foodhook::ped.store(food_.hold ? reinterpret_cast<unsigned long long>(shvi::entity_ptr(ctx_.ped)) : 0);
    bool ok = false;
    char b[200];
    for (int hand = 1; hand >= 0 && !ok; --hand) {
        alignas(16) unsigned char how[0x80] = {};
        const auto put = [&how](int at, unsigned v) { std::memcpy(how + at, &v, 4); };
        put(0x00, food_.id), put(0x08, 0xFFFFFFFFu), put(0x0C, group), put(0x14, 0xFFFFFFFFu), put(0x2C, 0xBF800000u), put(0x34, static_cast<unsigned>(hand));
        how[0x3B] = how[0x3C] = how[0x3F] = how[0x40] = 1;
        ok = (RawNative("_0xABA16E88DDC31078", {ctx_.ped.lo, ctx_.ped.hi, shvi_p2u(how)})[0] & 0xFF) != 0;
        std::snprintf(b, sizeof(b), "trainer: food: %08X %s, %08X hand %d: %s", food_.id, food_.hold ? "held" : "eaten at once", group, hand, ok ? "started" : "refused"); Log(b);
    }
    return ok;
}
void FoodGo(unsigned id, const std::string& name, bool eat) {
    if (lpNow_ != LP_NONE && eat) LpType(LP_NONE);
    unsigned long long size = 0;
    const unsigned group = exists_("_0xABA16E88DDC31078") ? vicat::UseGroup(vicat::TitleBase(&size), id) : 0;
    const std::string up = SvUp(name);
    food_.id = id, food_.name = name;
    if (!group) { if (eat) WswSay(up + ": THE GAME HAS NO WAY TO EAT THIS ONE BY HAND", 3000); return; }
    if (!Valid(ctx_.ped) || ctx_.inVehicle || A::IS_ENTITY_IN_AIR(ctx_.ped)) { WswSay("GET OUT AND STAND ON THE GROUND TO TAKE IT IN YOUR HAND", 3000); return; }
    const bool hold = !eat && foodhook::ready.load() && ItIn(kFoodHeld, group);
    if (!eat && !hold) { WswSay(up + ": THE GAME CAN'T JUST HOLD THIS ONE. PRESS \"EAT OR DRINK IT\" TO HAVE IT", 3500); return; }
    if (hold_.stage || (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_))) {
        if (hold_.stage == 1) propWait_ = 0;
        Ref o = hold_.stage > 1 ? hold_.it : heldMine_;
        if (Valid(o) && A::DOES_ENTITY_EXIST(o)) HoldDelete(o);
        hold_ = HoldNow{}, heldMine_ = Ref{}, holdBeast_ = false;
    }
    ToolEnd();
    holdId_ = 0, holdAgain_ = 0;
    FoodEnd();
    if (Using()) A::CLEAR_PED_TASKS(ctx_.ped, true, false);
    food_.hold = hold, food_.want = true, food_.at = GetTickCount64() + 50, food_.till = food_.at + 2500;
}
void FoodBite() {
    if (food_.on && food_.hold) { foodhook::bite.store(1), biteAsk_ = GetTickCount64(), biteTill_ = biteAsk_ + 2500; return; }
    if (food_.on || food_.want) return;
    if (!food_.id) { WswSay("TAKE SOME FOOD OR A DRINK FIRST"); return; }
    if (ItemCount(food_.id) == 0) { WswSay("YOU HAVE NO " + SvUp(food_.name) + " LEFT"); return; }
    FoodGo(food_.id, food_.name, true);
}
void FoodTick(std::uint64_t now) {
    if (food_.want) {
        if (now < food_.at) return;
        if (!Valid(ctx_.ped) || ctx_.inVehicle || now > food_.till) { FoodEnd(); Log("trainer: food: the hand did not come free"); return; }
        if (Using()) { food_.at = now + 50; return; }
        food_.want = false;
        if (!FoodStart()) { FoodEnd(); WswSay(SvUp(food_.name) + ": THE GAME DOES NOT ALLOW IT RIGHT NOW", 3000); return; }
        food_.on = true, food_.at = now + 1500, foodDown_ = true;
        if (food_.hold && foodSaid_ < 3) ++foodSaid_, WswSay("CLICK OR R2: EAT OR DRINK.  REMOVE CURRENT ITEM: PUT IT AWAY", 3500);
        return;
    }
    if (!food_.on) return;
    if (food_.had < 0 && now > food_.at) food_.had = ItemCount(food_.id);
    if (!Valid(ctx_.ped) || (now > food_.at && !Using())) {
        char b[160]; std::snprintf(b, sizeof(b), "trainer: food: %s is out of the hand, %d bites", food_.name.c_str(), foodhook::bites.load()); Log(b);
        if (Valid(ctx_.ped) && (foodhook::bites.load() > 0 || !food_.hold) && food_.had > 0 && ItemCount(food_.id) >= food_.had) ItemTake(food_.id, false);
        FoodEnd();
        return;
    }
    if (!food_.hold) return;
    foodhook::ped.store(reinterpret_cast<unsigned long long>(shvi::entity_ptr(ctx_.ped)));
    static const std::uint32_t kHit[] = {HashName32("INPUT_ATTACK"), HashName32("INPUT_ATTACK2"), HashName32("INPUT_MELEE_ATTACK_ALTERNATE")};
    for (std::uint32_t k : kHit) A::DISABLE_CONTROL_ACTION(0, k, false);
    const bool down = mny::FireHeld(mny::ReadPad()) && !gcUp_ && !GcMenuUp(now);
    if (down && !foodDown_ && !foodhook::bite.load()) foodhook::bite.store(1), biteAsk_ = now, biteTill_ = now + 2500;
    foodDown_ = down;
    if (biteTill_ && !foodhook::bite.load()) { Log("trainer: food: a bite"); biteTill_ = biteAsk_ = 0; }
    else if (biteAsk_ && now > biteAsk_ + 60 && foodhook::step.load() && foodhook::next.load() && exists_("_SET_ITEM_INTERACTION_STATE")) {
        const float blend = -1.0f; unsigned bits = 0; std::memcpy(&bits, &blend, 4);
        RawNative("_SET_ITEM_INTERACTION_STATE", {ctx_.ped.lo, ctx_.ped.hi, foodhook::next.load(), bits});
        char b[120]; std::snprintf(b, sizeof(b), "trainer: food: bite %08X asked for by name", foodhook::next.load()); Log(b);
        foodhook::bite.store(0), foodhook::bites.fetch_add(1), biteTill_ = biteAsk_ = 0;
    } else if (biteTill_ && now > biteTill_) foodhook::bite.store(0), biteTill_ = biteAsk_ = 0;
}
bool HoldingMine() {
    return Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_) && (RawNative("IS_ENTITY_ATTACHED_TO_ENTITY", {heldMine_.lo, heldMine_.hi, ctx_.ped.lo, ctx_.ped.hi})[0] & 0xFF) != 0;
}
void HoldDelete(Ref r) {
    if (A::IS_ENTITY_A_PED(r)) A::DELETE_PED(shvi_p2u(&r));
    else A::DELETE_OBJECT(shvi_p2u(&r));
}
void HoldGone() {
    if (HoldingMine()) { A::DETACH_CARRIABLE_ENTITY(heldMine_, false, false); HoldDelete(heldMine_); }
    heldMine_ = Ref{}, holdBeast_ = false, holdId_ = 0;
}
Ref dropRef_{};
std::uint64_t dropLook_ = 0, dropDown_ = 0, dropAsk_ = 0;
bool dropWait_ = false;
int dropStep_ = 0, dropGone_ = 0;
Ref InHands() {
    if (HoldingMine()) return heldMine_;
    const Ref r = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped);
    return Valid(r) && A::DOES_ENTITY_EXIST(r) && !Same(r, wear_) ? r : Ref{};
}
bool DropAsk(Ref what, int how) {
    if (!Valid(what) || !exists_("_0x3DDECB7038C26DBE")) return false;
    alignas(16) unsigned char o[128] = {};
    std::memcpy(o, &how, 4), std::memcpy(o + 4, &what.lo, 8), std::memcpy(o + 12, &what.hi, 8);
    RawNative("_0x3DDECB7038C26DBE", {ctx_.ped.lo, ctx_.ped.hi, reinterpret_cast<std::uint64_t>(o)});
    return true;
}
void DropTick(std::uint64_t now) {
    static const bool can = exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING") && exists_("DISABLE_CONTROL_ACTION");
    if (!can || !Valid(ctx_.ped) || ctx_.inVehicle || hold_.stage) { dropRef_ = Ref{}, dropDown_ = dropAsk_ = 0, dropStep_ = dropGone_ = 0; return; }
    if (now >= dropLook_) {
        dropLook_ = now + 100;
        const Ref was = dropRef_, is = InHands();
        if (Valid(is)) dropRef_ = is, dropGone_ = 0;
        else if (Valid(was) && ++dropGone_ >= 3) {
            Log(dropStep_ ? "trainer: drop: put down (asked in the menu)" : "trainer: drop: out of the hands, by the game");
            if (Same(was, heldMine_)) heldMine_ = Ref{}, holdBeast_ = false, holdId_ = 0;
            dropRef_ = Ref{}, dropAsk_ = 0, dropStep_ = dropGone_ = 0;
        }
    }
    const bool f = mny::Key('F');
    if (!f) dropDown_ = 0, dropWait_ = false;
    else if (Valid(dropRef_)) dropWait_ = true;
    if (f && dropWait_) {
        static const std::uint32_t kOff[] = {HashName32("INPUT_ENTER"), HashName32("INPUT_MELEE_ATTACK"), HashName32("INPUT_MELEE_ATTACK_LIGHT"), HashName32("INPUT_MELEE_ATTACK_HEAVY"),
                                             HashName32("INPUT_MELEE_GRAPPLE_ATTACK"), HashName32("INPUT_MELEE_GRAPPLE_ATTACK_LIGHT"), HashName32("INPUT_MELEE_GRAPPLE_ATTACK_HEAVY"), HashName32("INPUT_MELEE_GRAPPLE")};
        for (std::uint32_t k : kOff) A::DISABLE_CONTROL_ACTION(0, k, false);
        if (!dropDown_) dropDown_ = now;
        else if (dropDown_ != 1 && now > dropDown_ + 2500 && Valid(dropRef_)) dropDown_ = 1, Log("trainer: drop: F held for 2.5 s and the game did not put it down");
    }
    if (Valid(dropRef_) && dropAsk_ && now >= dropAsk_) {
        dropAsk_ = 0;
        if (dropStep_ == 1) { dropStep_ = 2, dropAsk_ = now + 2000; Log("trainer: drop: still carried, the game's quick way"); DropAsk(dropRef_, 4); }
        else { dropStep_ = 0; Log("trainer: drop: the game keeps it in the hands"); WswSay("THE GAME WON'T PUT IT DOWN HERE. STAND STILL OR MOVE A LITTLE AND TRY AGAIN", 3000); }
    }
}
void HoldDown() {
    if (!Valid(ctx_.ped) || !exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING")) return;
    const Ref r = InHands();
    if (!Valid(r)) { WswSay("YOU ARE NOT HOLDING ANYTHING"); return; }
    if (holdPh_ && Same(r, heldMine_)) { ToolEnd(), heldMine_ = Ref{}; A::DETACH_ENTITY(r, true, true), A::SET_ENTITY_COLLISION(r, true, true, false); return; }
    if (dropAsk_) return;
    dropRef_ = r, dropStep_ = 1, dropAsk_ = GetTickCount64() + 4000;
    Log("trainer: drop: asked in the menu");
    DropAsk(r, 0);
}
void HoldRemove() {
    if (hold_.stage) {
        if (hold_.stage == 1) propWait_ = 0;
        else if (Valid(hold_.it) && A::DOES_ENTITY_EXIST(hold_.it)) heldMine_ = hold_.it;
        hold_ = HoldNow{};
    }
    if (!Valid(ctx_.ped)) return;
    bool any = ToolRodAway();
    ToolEnd();
    if (exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING")) if (const Ref r = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped); Valid(r) && A::DOES_ENTITY_EXIST(r) && !Same(r, wear_)) A::DETACH_CARRIABLE_ENTITY(r, false, false), any = true;
    if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) { HoldDelete(heldMine_); any = true; }
    heldMine_ = Ref{}, holdBeast_ = false;
    FoodEnd();
    if (Using()) A::CLEAR_PED_TASKS(ctx_.ped, true, false), any = true;
    WswSay(any ? "REMOVED FROM YOUR HAND" : "THERE IS NOTHING IN YOUR HAND", 2000);
}


void HoldItem(unsigned id, const std::string& name, bool food, bool beast = false) {
    if (lpNow_ != LP_NONE) LpType(LP_NONE);
    if (!exists_("TASK_CARRIABLE") || !exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING")) { if (!food) WswSay("NOT POSSIBLE ON THIS GAME VERSION"); return; }
    if (hold_.stage) { WswSay("WAIT, THE LAST ONE IS STILL COMING"); return; }
    if (!Valid(ctx_.ped) || ctx_.inVehicle || A::IS_ENTITY_IN_AIR(ctx_.ped)) { if (!food) WswSay("STAND ON THE GROUND FIRST, NOT IN A VEHICLE"); return; }
    if (food_.on || food_.want) { FoodEnd(); if (Using()) A::CLEAR_PED_TASKS(ctx_.ped, true, false); }
    ToolEnd();
    const Ref r = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped);
    if (Valid(r) && A::DOES_ENTITY_EXIST(r) && !Same(r, wear_)) A::DETACH_CARRIABLE_ENTITY(r, false, false);
    if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) HoldDelete(heldMine_);
    heldMine_ = Ref{}, holdBeast_ = false;
    const Ref before = lastSpawned_;
    const ModelKey model = static_cast<ModelKey>(HoldModel(id));
    if (!model) { if (!food) WswSay(SvUp(name) + ": THE GAME HAS NO MODEL FOR IT"); return; }
    if (beast) {
        if (!ModelQuery("IS_MODEL_A_PED", model)) { WswSay(SvUp(name) + ": THE GAME HAS NO BODY FOR IT"); return; }
        hold_.stage = 11, hold_.before = before, hold_.model = model, hold_.end = GetTickCount64() + 20000, hold_.name = SvUp(name);
        holdId_ = id, holdName_ = name, holdPlain_ = true, holdAsked_ = false, holdAgain_ = 0;
        Log("trainer: hold: a dead " + name + " is asked for");
        SpawnPed(ctx_, model);
        return;
    }
    PropSpawnKey(model, name.c_str());
    if (!propWait_) return;
    hold_.stage = 1, hold_.before = before, hold_.model = propWait_, hold_.end = GetTickCount64() + 25000, hold_.name = SvUp(name), hold_.food = food;
    holdId_ = id, holdName_ = name, holdPlain_ = holdAsked_ = false, holdAgain_ = 0;
}
void HoldRowGo(unsigned id, const std::string& name) {
    if (ItFood(id)) { ItGive(id, name, 1); FoodGo(id, name, false); return; }
    HoldItem(id, name, false);
}
void HoldTick(std::uint64_t now) {
    if (holdAgain_ && now >= holdAgain_ && !hold_.stage) {
        holdAgain_ = 0;
        if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) HoldItem(holdId_, holdName_, ItFood(holdId_));
    }
    if (!hold_.stage) return;
    if (!Valid(ctx_.ped) || ctx_.inVehicle) { hold_ = HoldNow{}; return; }
    if (hold_.stage == 1) {
        if (now > hold_.end) { HoldSay(hold_.name + ": DID NOT APPEAR"); return; }
        if (!Valid(lastSpawned_) || Same(lastSpawned_, hold_.before) || ModelOf(lastSpawned_) != hold_.model) return;
        hold_.it = lastSpawned_, hold_.stage = 2, hold_.at = now + 350, hold_.end = now + 4000;
        return;
    }
    if (hold_.stage == 11) {
        if (now > hold_.end) { retry_.active = false; HoldSay(hold_.name + ": DID NOT APPEAR"); return; }
        if (!Valid(lastSpawned_) || Same(lastSpawned_, hold_.before) || ModelOf(lastSpawned_) != hold_.model || !A::DOES_ENTITY_EXIST(lastSpawned_)) return;
        hold_.it = lastSpawned_, hold_.stage = 12, hold_.at = now + 700, hold_.end = now + 5000;
        A::SET_ENTITY_HEALTH(hold_.it, 0, Ref{}, false, false);
        return;
    }
    if (now < hold_.at) return;
    if (hold_.stage == 12) {
        if (!A::DOES_ENTITY_EXIST(hold_.it)) { HoldSay(hold_.name + ": THE GAME TOOK IT AWAY, NOT HELD"); return; }
        if (!A::IS_ENTITY_DEAD(hold_.it)) {
            if (now > hold_.end) { HoldSay(hold_.name + ": IT WOULD NOT DIE"); return; }
            A::SET_ENTITY_HEALTH(hold_.it, 0, Ref{}, false, false);
            hold_.at = now + 300;
            return;
        }
        holdBeast_ = true, hold_.stage = 2, hold_.at = now + 300, hold_.end = now + 4000;
        return;
    }
    if (!A::DOES_ENTITY_EXIST(hold_.it)) { HoldSay(hold_.name + ": THE GAME TOOK IT AWAY, NOT HELD"); return; }
    if (hold_.stage == 2) {
        hold_.at = now + 100;
        if (holdPh_) {
            const int bone = A::GET_PED_BONE_INDEX(ctx_.ped, holdPh_ == 'L' ? 37709 : 7966);
            Log("trainer: hold: " + hold_.name + " goes to the point in the hand, bone " + std::to_string(bone));
            if (bone > 0) {
                A::FREEZE_ENTITY_POSITION(hold_.it, false);
                A::SET_ENTITY_COLLISION(hold_.it, false, false, false);
                A::ATTACH_ENTITY_TO_ENTITY(hold_.it, ctx_.ped, bone, V(0, 0, 0), V(0, 0, 0), false, false, false, false, 2);
                hold_.stage = 3, hold_.end = now + 3000;
                return;
            }
            holdPh_ = 0;
        }
        unsigned long long size = 0;
        const long long own = vicat::CarryGrip(vicat::TitleBase(&size), shvi::entity_ptr(hold_.it)), grip = own > 0 ? own : holdForce_ ? static_cast<long long>(holdForce_) : own;
        if (grip > 0) {
            unsigned way = static_cast<unsigned>(grip), hand = 0;
            if (!holdPlain_) {
                hand = kHoldHands[std::clamp(holdHand_, 0, 2)];
                if (const unsigned w = kHoldWays[std::clamp(holdWay_, 0, static_cast<int>(std::size(kHoldWays)) - 1)]) way = w;
            }
            if ((way != static_cast<unsigned>(grip) || own <= 0) && exists_("_REQUEST_CARRIABLE_CONFIG") && exists_("_HAS_REQUESTED_CARRIABLE_CONFIG_LOADED")) {
                if (!holdAsked_) { if (CarryAsk(way, hold_.it)) holdAsked_ = true, hold_.end = now + 4000; else if (now > hold_.end) holdForce_ = 0, holdPlain_ = true, hold_.end = now + 4000; return; }
                if (!A::_HAS_REQUESTED_CARRIABLE_CONFIG_LOADED(way, hold_.it)) {
                    if (now > hold_.end) { holdForce_ = 0, holdPlain_ = true, hold_.end = now + 4000; Log("trainer: hold: that way did not come, the item's own"); }
                    return;
                }
            }
            char b[200];
            std::snprintf(b, sizeof(b), "trainer: hold: %s is carried with %08X (its own %08llX), hand %08X, into the hands", hold_.name.c_str(), way, grip, hand); Log(b);
            A::FREEZE_ENTITY_POSITION(hold_.it, false);
            A::TASK_CARRIABLE(hold_.it, way, ctx_.ped, hand, 0);
            hold_.stage = 3, hold_.end = now + (way != static_cast<unsigned>(grip) || hand ? 3000 : 6000);
        } else if (now > hold_.end) {
            if (holdBeast_) { holdBeast_ = false; HoldSay(hold_.name + ": CAN'T BE CARRIED. THE BODY IS IN FRONT OF YOU"); return; }
            HoldDelete(hold_.it);
            if (hold_.food) { Log("trainer: hold: " + hold_.name + " has no grip, given only"); hold_ = HoldNow{}; return; }
            HoldSay(hold_.name + (grip ? ": NOT POSSIBLE ON THIS GAME VERSION" : ": THE GAME HAS NO WAY TO HOLD THIS ONE"));
        }
        return;
    }
    hold_.at = now + 200;
    const Ref r = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped);
    if ((Valid(r) && Same(r, hold_.it)) || (RawNative("IS_ENTITY_ATTACHED_TO_ENTITY", {hold_.it.lo, hold_.it.hi, ctx_.ped.lo, ctx_.ped.hi})[0] & 0xFF) != 0) { Log("trainer: hold: " + hold_.name + " is in the hands"); heldMine_ = hold_.it; hold_ = HoldNow{}; }
    else if (now > hold_.end && !holdPlain_ && (holdWay_ || holdHand_)) {
        holdPlain_ = true, hold_.stage = 2, hold_.at = now + 200, hold_.end = now + 4000;
        Log("trainer: hold: " + hold_.name + " can not be held like that, its own way");
        WswSay("THIS ONE CAN'T BE HELD LIKE THAT. HELD ITS OWN WAY", 3000);
    }
    else if (now > hold_.end) {
        if (holdBeast_) { holdBeast_ = false; HoldSay(hold_.name + ": CAN'T BE CARRIED. THE BODY IS IN FRONT OF YOU"); return; }
        HoldDelete(hold_.it);
        if (hold_.food) { Log("trainer: hold: " + hold_.name + " was not picked up, given only"); hold_ = HoldNow{}; }
        else HoldSay(hold_.name + ": COULD NOT BE PICKED UP");
    }
}
int animalTo_ = 0;
static const std::vector<std::string>& AnimalToNames() { static const std::vector<std::string> k = {"In your hands", "In your last vehicle"}; return k; }
void AnimalGo(unsigned id, const std::string& name, int n) {
    if (animalTo_ == 1) ItGive(id, name, n, true);
    else HoldItem(id, name, false, true);
}
void AnimalToCar() {
    if (!holdBeast_ || !holdId_ || !HoldingMine()) { WswSay("HOLD AN ANIMAL FROM THIS LIST FIRST"); return; }
    ItGive(holdId_, holdName_, 1, true);
}
std::vector<Feature*> itemRows_;
shvi::ui::Page* itemCat_[item_cat::kCatN] = {};
shvi::ui::Page* holdPage_ = nullptr;
static const char* ItemNote(int c) {
    static constexpr const char* const k[item_cat::kCatN] = {
        "Every STAKS trading card, in each of its colours", "Relics, doubloons, meteorites and the rest", "Magazines and comics, issue by issue", "Books to read and films",
        "Notes, letters, photos, maps and logbooks from around the world", "Gym and club memberships, passes, tickets and cards", "Watches, rings, chains and phones to sell",
        "Things missions hand you. They stay in your save and can confuse a mission: save first", "Food, drinks and snacks", "Health kits, adrenaline, smokes and boosts",
        "Lockpicks, jammers, the parachute and fishing lures", "Bags of cash, marked bills, gold and drugs. They come in a stash bag on your back", "Hunted animals to sell. A dead one in your hands, or straight into your last vehicle", "Propane, car batteries, paint, fuel and stash bags. They go into your hands or the vehicle next to you",
        "In the game's files without a name of their own. They may do nothing and stay in your save", "Ammo packs for every kind of gun, grenades, molotovs and things to throw"};
    return k[c];
}
static constexpr unsigned kEatToo[] = {0x2C9435B6u, 0x3C9C3511u, 0x71368DCFu, 0x9323DAC4u, 0x98C9086Du, 0xA1DE5A95u, 0xB01C5EE2u, 0xD8FFFDE9u, 0xDBECA8C0u, 0xFFB8AD1Bu};
static bool ItEaten(unsigned id) { return ItCat(id) == 8 || ItIn(kEatToo, id); }
auto HaveRow(unsigned id) { return ItEaten(id) ? decltype(Have(0, id)){} : Have(0, id); }
void ItemRow(shvi::ui::Page& p, const item_cat::Row& r) {
    const std::string name = r.name;
    const unsigned id = r.id;
    int& n = ItMany(id);
    if (r.cat == 12) { p.Int(name, &n, 1, 9999, 1, [this, name, id, &n] { AnimalGo(id, name, n); }).EnterOnly().Amount().Live(HaveRow(id)).Id(PkHex("item:%llx", id)); return; }
    p.Int(name, &n, 1, 9999, 1, [this, name, id, &n] { ItGive(id, name, n); if (ItFood(id)) FoodGo(id, name, false); }).EnterOnly().Amount().Live(HaveRow(id)).Id(PkHex("item:%llx", id));
    p.Hint(r.cat == 7 || r.cat == 14 ? "It stays in your save, so save first" : "");
}
void HoldRowAdd(shvi::ui::Page& p, const item_cat::Row& r) {
    const std::string name = r.name;
    const unsigned id = r.id;
    p.Button(name, [this, id, name] { HoldRowGo(id, name); }).Hint(ItFood(id) ? "Enter gives you one and puts it in your hand. It waits there: click or R2 takes a bite" : "Enter puts it in your hands. Hold F to put it down").Id(PkHex("use:%llx", id)).Live(HaveRow(id));
}
void RemoveRow(shvi::ui::Page& p) {
    p.Button("Remove Current Item", [this] { HoldRemove(); }).Hint("Takes away what you are holding").Id("row:hold.remove");
    p.Button("Eat or drink it", [this] { FoodBite(); }).Hint("A bite or a sip of what is in your hand. In the game: click, or R2 on a controller").Id("row:hold.eat");
    p.Button("Remove stash bag", [this] { BagRemove(); }).Hint("Takes the stash bag off you, with everything in it. It asks first when something is in it").Id("row:hold.bagoff");
}
void ItemFill() {
    shvi::ui::Page& p = *lp_[LP_ITEM].page;
    LpRow(LP_ITEM, "Search all items...", "The list below follows what you type. Enter gives you the marked one at once, Esc shows the normal page again");
    const std::string& s = lp_[LP_ITEM].filter;
    const std::vector<std::string> words = QWords(s);
    if (words.empty()) {
        RemoveRow(p);
        if (rmPage_[1]) p.Submenu("Remove items", *rmPage_[1]).Hint("Everything you have, one row each. Enter takes it away, Left and Right set how many");
        p.Section("Money");
        for (Feature* f : itemRows_) if (f->id != "item.past") FeatureRow(p, *f);
        p.Section("Items");
        p.Submenu("Hold in your hands", *holdPage_).Tag(std::to_string(std::count_if(std::begin(item_cat::kItems), std::end(item_cat::kItems), [](const item_cat::Row& r) { return r.cat == 8 || ItHoldable(r.id); })), kTagCount).Hint("The game's own items you can carry: propane tanks, briefcases, bags and boxes, and food, drinks and smokes");
        if (toolPage_) p.Submenu("Tools you can use", *toolPage_).Tag(std::to_string(std::size(kWorkTools)), kTagCount).Hint("Leaf blower, hose, hammer, drill and more. Hold click and they really do something");
        if (thingPage_) p.Submenu("Everything you can hold", *thingPage_).Tag(std::to_string(std::size(kThings) + std::size(kGear)), kTagCount).Hint("Food, drinks, phones, books, bags, balls, the dog poop bag and more. Use them or throw them");
        for (int c = 0; c < item_cat::kCatN; ++c) {
            const int n = static_cast<int>(std::count_if(std::begin(item_cat::kItems), std::end(item_cat::kItems), [c](const item_cat::Row& r) { return r.cat == c; }));
            if (itemCat_[c]) p.Submenu(item_cat::kCats[c], *itemCat_[c]).Tag(std::to_string(n), kTagCount).Hint(ItemNote(c));
        }
        for (Feature* f : itemRows_) if (f->id == "item.past") FeatureRow(p, *f);
        p.Button("Stop giving", [this] { itQ_.clear(); RareStop(); }).Hint("Stops a long list that is still coming in");
        return;
    }
    struct Hit { int score; const item_cat::Row* item; bool hold; };
    std::vector<Hit> hits;
    for (const auto& r : item_cat::kItems) if (const int n = QScore(Lower(r.name), Lower(s), words); n > 0) {
        hits.push_back({n, &r, false});
        if (ItHoldable(r.id)) hits.push_back({n, &r, true});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.score > b.score; });
    const int least = hits.empty() ? 0 : QCut(hits[0].score);
    int shown = 0, tools = 0;
    for (int i = 0; i < static_cast<int>(std::size(kGear)); ++i) if (QScore(Lower(kGear[i].name), Lower(s), words) > 0) ++tools, GearRowAdd(p, i);
    for (int i = 0; i < kTkAll && tools < 60; ++i) if (QScore(Lower(TkRow(i).name), Lower(s), words) > 0) ++tools, ToolRowAdd(p, i);
    for (const Hit& h : hits) {
        if (h.score < least || ++shown > 150) break;
        if (!h.hold) ItemRow(p, *h.item);
        else { HoldRowAdd(p, *h.item); p.Live(nullptr); p.Tag("In your hands", kTagCount); }
    }
    if (hits.empty() && !tools) p.Button("No item is called that", [] {}).Dim(true);
}
void ItemPages(shvi::ui::Menu& menu) {
    if (!lp_[LP_ITEM].page) return;
    rmPage_[1] = &menu.AddPage("Remove items");
    ToolPage(menu);
    holdPage_ = &menu.AddPage("Hold in your hands");
    holdPage_->shelf = true;
    RemoveRow(*holdPage_);
    holdPage_->Button("Put it down", [this] { HoldDown(); }).Hint("Lets go of what you are holding").Id("row:hold.down");
    holdPage_->Section("Holding position");
    holdPage_->Choice("Hold it", &holdWay_, HoldWayNames(), [this] { HoldMoved(); }).Hint("Left and Right change how you hold it. What you are holding now changes with it").Id("row:hold.way");
    holdPage_->Choice("Hand", &holdHand_, HoldHandNames(), [this] { HoldMoved(); }).Hint("Which hand takes it. Big things need both").Id("row:hold.hand");
    holdPage_->Section("Things to carry");
    for (const auto& r : item_cat::kItems) if (ItHoldable(r.id) && !ItFood(r.id)) HoldRowAdd(*holdPage_, r);
    holdPage_->Section("Food, drinks and smokes");
    for (const auto& r : item_cat::kItems) if (r.cat == 8 || (r.cat == 9 && ItHoldable(r.id))) HoldRowAdd(*holdPage_, r);
    for (int c = 0; c < item_cat::kCatN; ++c) {
        shvi::ui::Page& p = menu.AddPage(item_cat::kCats[c]);
        itemCat_[c] = &p, p.shelf = true;
        if (c != 15 && c != 12 && c != 13) p.Button("Give me one of each I don't have", [this, c] { ItAll(c); }).Hint("Asks twice, because it stays in your save");
        if (c == 12) {
            p.Choice("Enter puts it", &animalTo_, AnimalToNames(), [] {}).Hint("In your hands: a dead one appears and you carry it. Some are too big for that and stay on the ground. In your last vehicle: as many as the amount says").Id("row:animal.to");
            p.Button("Put it in my last vehicle", [this] { AnimalToCar(); }).Hint("Moves the animal you are holding into the last vehicle you drove").Id("row:animal.car");
            p.Button("Put it down", [this] { HoldDown(); }).Hint("Lets go of it. F does the same").Id("row:animal.down");
            p.Section("Animals");
        }
        for (const auto& r : item_cat::kItems) if (r.cat == c) ItemRow(p, r);
    }
    LpFill(LP_ITEM);
}
