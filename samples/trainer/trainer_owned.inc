struct OwnedCar { GcGuid guid{}; int id = 0; std::uint32_t item = 0, look = 0, home = 0; ModelKey model = 0; std::string name, plate; std::vector<unsigned> parts; };
std::vector<OwnedCar> owCars_;
std::vector<Own> owGuns_;
shvi::ui::Page* owPage_[2] = {};
bool owIn_[2] = {}, owHere_[2] = {};
int owCur_[2] = {}; std::string owRow_[2];
int owLook_ = 0;
std::uint64_t owTo_ = 0, owGunAt_ = 0;
struct { OwnedCar car; int tries = 0; std::uint64_t next = 0; } owGone_;
static bool OwStory(int id) { const auto h = static_cast<std::uint32_t>(id); return h == 0x58AA0CBEu || h == 0xFBC312FDu || h == 0xFDC63D86u; }
bool OwData(int inv, const GcGuid& guid, std::uint32_t out[16]) {
    static const unsigned char kInv[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8d, 0xb1, 0x00, 0x78, 0x00, 0x00, 0x48, 0x89, 0xcb, 0x89, 0xd7, 0x48, 0x89, 0xf1, 0xe8, 0xd5}, kItem[] = {0x48, 0x83, 0x3a, 0x00, 0x74, 0x18, 0x48, 0x83, 0x7a, 0x08, 0x00, 0x49, 0x89, 0xd0, 0x74, 0x0e, 0x8b, 0x41, 0x60, 0x48, 0x8b, 0x51, 0x68, 0x89}, kGuid[] = {0x44, 0x8b, 0x01, 0x48, 0x89, 0xd0, 0x8b, 0x51, 0x04, 0x44, 0x8b, 0x49, 0x08, 0x49, 0xc1, 0xe0, 0x20, 0x49, 0xc1, 0xe1, 0x20, 0x4c, 0x09, 0xc2};
    auto* inventory = reinterpret_cast<unsigned long long (*)(unsigned long long, unsigned)>(vicat::GameAt(0x00B44D50, kInv, sizeof(kInv)));
    auto* thing = reinterpret_cast<unsigned long long (*)(unsigned long long, const unsigned long long*)>(vicat::GameAt(0x05416470, kItem, sizeof(kItem)));
    auto* engine = reinterpret_cast<void (*)(const void*, unsigned long long*)>(vicat::GameAt(0x010FF7B0, kGuid, sizeof(kGuid)));
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    if (!base || !inventory || !thing || !engine || size < 0x0AAD44E8u) return false;
    auto lock = reinterpret_cast<void (*)(void*)>(base + 0x00004B40u), unlock = reinterpret_cast<void (*)(void*)>(base + 0x04D9DAB0u);
    bool ok = false;
    __try {
        lock(base + 0x0AAD44E0u);
        __try {
            unsigned long long mgr = 0, set = 0, kind = 0;
            alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid.data(), 16);
            alignas(16) unsigned long long e[4] = {};
            engine(g, e);
            if (vicat::SnapRead(&mgr, reinterpret_cast<unsigned long long>(base) + 0x0A922BD8u, 8) && mgr) {
                const unsigned long long i = inventory(mgr, static_cast<unsigned>(inv));
                const unsigned long long t = i && vicat::SnapRead(&set, i + 0x10, 8) && set ? thing(set, e) : 0;
                ok = t && vicat::SnapRead(&kind, t + 0x48, 8) && kind == reinterpret_cast<unsigned long long>(base) + 0x0655D0B0u && vicat::SnapRead(out, t + 0x48, 60);
            }
        } __finally { unlock(base + 0x0AAD44E0u); }
    } __except (1) { return false; }
    return ok;
}
ModelKey OwNameModel(std::uint32_t joaat) {
    if (!joaat) return 0;
    if (vehicleCount_ == 0) LoadGameVehicles(true);
    for (const ModelKey m : models_) if (const auto it = modelJoaat_.find(m); it != modelJoaat_.end() && it->second == joaat) return m;
    return 0;
}
ModelKey OwItemModel(std::uint32_t item) {
    if (item < 0x1000u || !exists_("_0x745232A5EAF4CDBF")) return 0;
    const ModelKey m = RawNative("_0x745232A5EAF4CDBF", {item})[0];
    return m && ModelQuery("IS_MODEL_VALID", m) && ModelQuery("IS_MODEL_A_VEHICLE", m) ? m : 0;
}
static const char* OwItemText(std::uint32_t item) {
    const auto* e = itemnames::kItemDispNames + itemnames::kItemDispNamesN;
    const auto* i = std::lower_bound(itemnames::kItemDispNames, e, item, [](const itemnames::ItemDispName& a, std::uint32_t h) { return a.hash < h; });
    return i != e && i->hash == item ? i->name : "";
}
void OwCarsRead() {
    std::vector<std::array<unsigned char, 16>> ids;
    { std::lock_guard<std::mutex> l(wardhook::ownMu); ids = wardhook::ownCars; }
    owCars_.clear();
    const int inv = HaveInv();
    char b[220];
    std::map<std::string, int> same;
    for (const auto& g : ids) {
        unsigned char r[128];
        std::uint32_t d[16] = {};
        const bool rec = InvRecOf(inv, g.data(), r), data = OwData(inv, g, d);
        if (!rec || !data || !d[5]) { std::snprintf(b, sizeof(b), "trainer: your cars: one left out: in the inventory %d, its data %d, number %08X", rec, data, d[5]); Log(b); continue; }
        OwnedCar c; c.guid = g, c.item = RecItem(r), c.id = static_cast<int>(d[5]), c.look = d[8], c.home = d[10];
        std::uint32_t kept = 0;
        char plate[9] = {};
        if (c.look && wardhook::ownLookGet && wardhook::ownLookGet(c.look, kept, c.parts, plate)) c.plate = plate;
        const char* how = "its look";
        if (!(c.model = OwNameModel(kept))) how = "its item", c.model = OwItemModel(c.item);
        if (!c.model) how = "its number", c.model = OwItemModel(d[5]);
        if (!c.model) how = "NOT FOUND";
        c.name = OwItemText(c.item);
        if (c.name.empty() && c.model) c.name = NiceName(SvCarName(c.model), false);
        if (c.name.empty()) c.name = "Car";
        static constexpr struct { std::uint32_t id; const char* name; } kStory[] = {{0x58AA0CBEu, "Daisy Stanier"}, {0xFBC312FDu, "Vapid Dominator Buggy"}, {0xFDC63D86u, "Venturas BLVD Elegy"}};
        for (const auto& k : kStory) if (static_cast<std::uint32_t>(c.id) == k.id) c.name = k.name;
        if (const int k = ++same[c.name]; k > 1) c.name += " " + std::to_string(k);
        std::snprintf(b, sizeof(b), "trainer: your cars: %08X %s, item %08X, look %08X, home %08X, flags %08X%s", d[5], c.name.c_str(), c.item, c.look, c.home, d[9], OwStory(c.id) ? ", story car" : ""); Log(b);
        std::snprintf(b, sizeof(b), "trainer: your cars:   model 0x%llX by %s, %zu parts kept, plate '%s'", static_cast<unsigned long long>(c.model), how, c.parts.size(), c.plate.c_str()); Log(b);
        owCars_.push_back(std::move(c));
    }
    std::snprintf(b, sizeof(b), "trainer: your cars: %zu listed, %zu read", ids.size(), owCars_.size()); Log(b);
}
bool OwMission() { std::vector<SvInst> body; int inv = 0; SvBodyNow(body, inv); return static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u; }
void OwAskCars() {
    if (!Valid(ctx_.ped) || !wardhook::ownFind || OwMission()) { Log(std::string("trainer: your cars: not asked: ") + (!Valid(ctx_.ped) ? "no player" : !wardhook::ownFind ? "no hook" : OwMission() ? "a mission" : "function missing")); owLook_ = -1; return; }
    if (ownStep_) return;
    owLook_ = 1, owTo_ = GetTickCount64() + 9000;
    wardhook::ownDone.store(0), wardhook::ownList.store(true);
    wardhook::ownFind();
}
void OwGunsRead() {
    owGuns_.clear(), owGunAt_ = GetTickCount64();
    std::vector<GcGun> all; int inv = 0;
    if (!Valid(ctx_.ped) || !SvInvOk() || !GcRead(all, inv, true) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) return;
    std::map<std::string, int> same;
    unsigned char r[128];
    for (const GcGun& g : all) {
        if (!GsMineToUse(inv, g) || !InvRecOf(inv, g.guid.data(), r) || RecSlot(r) != kWeaponLockerSlot) continue;
        std::string s = GcName(g);
        s.erase(0, std::min(s.size(), s.find_first_not_of("* ")));
        if (const int k = ++same[s]; k > 1) s += " " + std::to_string(k);
        owGuns_.push_back({0, g.hash, g.guid, s, g.place >= 0 ? 1 : 0});
    }
    std::stable_sort(owGuns_.begin(), owGuns_.end(), [](const Own& a, const Own& b) { return a.name < b.name; });
}
void OwCarGo(const OwnedCar& c) {
    if (OwStory(c.id)) { OwnSay("THIS ONE BELONGS TO THE STORY, THE GAME KEEPS IT"); return; }
    if (owGone_.tries || ownStep_) { OwnSay("WAIT, THE LAST ONE IS STILL BEING DONE", 3000); return; }
    if (OwMission()) { OwnSay("NOT DURING A MISSION", 3000); return; }
    owGone_ = {c, 1, 0};
}
void OwCarSpawn(const OwnedCar& c) {
    if (!c.model) { OwnSay("THE GAME DOES NOT SAY WHICH CAR THIS IS"); return; }
    if (svCar_.stage) { OwnSay("WAIT, THE LAST CAR IS STILL BEING PUT TOGETHER", 3000); return; }
    if (CarComing(c.model, [this, c] { OwCarSpawn(c); })) return;
    if (SpawnTooSoon()) return;
    SnapshotPreSpawn(ctx_);
    if (!CheatSpawnVehicle(c.model, SpawnKeepPrevious())) { OwnSay(cheatNote_.empty() ? "THE GAME DID NOT SPAWN THIS CAR" : cheatNote_); return; }
    VgArm(c.model);
    const Ref car = NewSpawned(ctx_, c.model);
    if (!Valid(car) || !A::DOES_ENTITY_EXIST(car)) { Log("trainer: your cars: spawned, but the new car was not found"); return; }
    if (FeatOn("veh.spawninside") && Valid(ctx_.ped)) { A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, true); A::SET_PED_INTO_VEHICLE(ctx_.ped, car, -1); }
    Log("trainer: your cars: spawned " + c.name + (c.parts.empty() ? ", no look kept: as it comes from the factory" : ""));
    if (c.parts.empty()) return;
    svCar_ = SvCarJob{}; svCar_.stage = 1; svCar_.car = car; svCar_.d.model = c.model; svCar_.d.plate = c.plate; svCar_.want = c.parts; svCar_.name = c.name; svCar_.from = GetTickCount64();
}
void OwTick(std::uint64_t now) {
    if (owLook_ == 1) {
        const int d = wardhook::ownDone.load();
        if (d == 2) wardhook::ownList.store(false), owLook_ = 2, OwCarsRead(), owIn_[1] = false;
        else if (d < 0 || now > owTo_) {
            Log("trainer: your cars: no list, answer " + std::to_string(d));
            wardhook::ownAsk.store(0), wardhook::ownList.store(false), owLook_ = -1, owIn_[1] = false;
        }
    }
    if (!owGone_.tries || now < owGone_.next) return;
    const int inv = HaveInv();
    unsigned char r[128];
    const OwnedCar& c = owGone_.car;
    const bool there = InvRecOf(inv, c.guid.data(), r);
    char b[200];
    if (there && owGone_.tries <= 5) {
        std::uint32_t d[16] = {};
        if (OwMission() || !OwData(inv, c.guid, d) || static_cast<int>(d[5]) != c.id || OwStory(c.id)) { Log("trainer: your cars: not the same thing any more, left alone"); OwnSay("NOTHING REMOVED, OPEN THE PAGE AGAIN"); owGone_ = {}, owLook_ = 0, owIn_[1] = false; return; }
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, c.guid.data(), 16);
        const int rc = GrDelete(g, kGrWhy[(owGone_.tries - 1) % std::size(kGrWhy)]);
        std::snprintf(b, sizeof(b), "trainer: your cars: removing %08X %s, try %d -> %d", static_cast<unsigned>(c.id), c.name.c_str(), owGone_.tries, rc); Log(b);
        ++owGone_.tries, owGone_.next = now + 500;
        return;
    }
    std::snprintf(b, sizeof(b), "trainer: your cars: %08X %s", static_cast<unsigned>(c.id), there ? "DOES NOT GO" : "is gone"); Log(b);
    if (!there) {
        std::vector<Ref> near1 = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 300.0f, false);
        if (Valid(ctx_.veh)) near1.push_back(ctx_.veh);
        for (const Ref& v : near1) {
            if (!Valid(v) || !A::DECOR_EXIST_ON(v, static_cast<std::int32_t>(0x45EEBD7Du)) || static_cast<int>(RawNative("DECOR_GET_INT", {v.lo, v.hi, 0x45EEBD7Du})[0]) != c.id) continue;
            A::DECOR_SET_INT(v, static_cast<std::int32_t>(0x45EEBD7Du), 0);
            A::DECOR_SET_BOOL(v, static_cast<std::int32_t>(0x2819DF1Cu), false);
        }
    }
    OwnSay(there ? SvUp(c.name) + ": THE GAME KEEPS IT, NOT REMOVED" : SvUp(c.name) + " IS NOT YOURS ANY MORE", 5000);
    owGone_ = {}, owLook_ = 0, owIn_[1] = false;
}
void OwnSay(const std::string& s, int ms = 6000) { flash_ = s, flashUntil_ = GetTickCount64() + static_cast<std::uint64_t>(ms); }
void OwFill(int k) {
    shvi::ui::Page& p = *owPage_[k];
    p.Clear();
    if (k == 0) {
        if (Feature* f = Find("weapon.ownthis")) FeatureRow(p, *f);
        p.Section(owGuns_.empty() ? "No guns of your own" : "Enter twice removes one");
        for (const Own& o : owGuns_)
            p.Button(o.name, [this, o] {
                const auto& g = o.guid;
                if (SvSure("own" + std::string(g.begin(), g.end()), "PRESS AGAIN TO REMOVE IT FROM YOUR GUNS")) OgLend(o.id), GrOne(o), owGunAt_ = 0;
            }).Hint(o.n ? "Yours and on you now. Press Enter twice and it is gone" : "Yours, at home. Press Enter twice and it is gone").Id("");
        return;
    }
    if (Feature* f = Find("veh.own")) FeatureRow(p, *f);
    if ((owLook_ == 1 || !owLook_) && owCars_.empty()) { p.Button("Looking for your cars...", [] {}).Dim(true); return; }
    if (owLook_ < 0) { p.Button("Not possible now, press to try again", [this] { owLook_ = 0, owIn_[1] = false; }).Hint("The game has no list during a mission or while it loads"); return; }
    if (owCars_.empty()) p.Section("No cars of your own");
    for (const OwnedCar& c : owCars_) {
        p.Section(c.name);
        p.Button("Spawn " + c.name, [this, c] { OwCarSpawn(c); }).Hint(c.parts.empty() ? "Brings one next to you. Its look is not loaded now, so it comes plain" : "Brings one next to you with its parts, colours and plate").Id("");
        if (OwStory(c.id)) continue;
        p.Button("Remove " + c.name, [this, c] {
            if (SvSure("car" + std::string(c.guid.begin(), c.guid.end()), "PRESS AGAIN TO REMOVE IT FROM YOUR CARS")) OwCarGo(c);
        }).Hint("Yours. Press Enter twice and it is not yours any more. One that is parked at home now goes away when the game loads again").Id("");
    }
}
void OwLive(shvi::ui::Menu& menu) {
    for (int k = 0; k < 2; ++k) {
        const bool here = owPage_[k] && menu.IsOpen() && &menu.Current() == owPage_[k];
        if (!here) { if (k == 1 && owLook_ != 1) owLook_ = 0; owIn_[k] = owHere_[k] = false; continue; }
        if (k == 1 && !owLook_ && !owGone_.tries) OwAskCars();
        const auto keep = [&] {
            const auto& rows = owPage_[k]->Items();
            owCur_[k] = menu.Cursor(), owHere_[k] = true;
            owRow_[k] = owCur_[k] >= 0 && owCur_[k] < static_cast<int>(rows.size()) ? rows[static_cast<std::size_t>(owCur_[k])].label : std::string();
        };
        if (owIn_[k] && !(k == 0 && !owGunAt_ && !gr_.stage)) { keep(); continue; }
        int at = owHere_[k] ? owCur_[k] : menu.Cursor();
        if (k == 0) OwGunsRead();
        OwFill(k), ScAgain(owPage_[k]);
        if (owHere_[k] && !owRow_[k].empty()) {
            const auto& rows = owPage_[k]->Items();
            const auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.label == owRow_[k]; });
            if (it != rows.end()) at = static_cast<int>(it - rows.begin());
        }
        menu.SetCursor(std::clamp(at, 0, std::max(0, static_cast<int>(owPage_[k]->Items().size()) - 1)));
        owIn_[k] = true;
        keep();
    }
}
