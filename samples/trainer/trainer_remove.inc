struct Own { int kind = 0; unsigned id = 0; GcGuid guid{}; std::string name; int n = 1; };
std::vector<Own> own_;
std::uint64_t ownAt_ = 0, rmAt_ = 0;
bool ownWant_ = false, rmIn_[2] = {};
shvi::ui::Page* rmPage_[2] = {};
std::map<std::pair<int, unsigned>, int> rmMany_;
int rmAll_ = 0, giveAskN_ = 0, qMany_ = 0;
struct RmJob { unsigned id = 0; int left = 0; std::string name; int tries = 0, had = -1; };
std::vector<RmJob> rmQ_;
struct GiRow { int kind; unsigned id; };
std::vector<GiRow> gi_;
void OwnRead() {
    own_.clear(), ownAt_ = GetTickCount64();
    if (Valid(ctx_.ped)) {
        std::vector<GcGun> all; int inv = 0;
        std::unordered_set<unsigned> seen, ammo;
        std::map<std::string, int> same;
        if (SvInvOk() && GcRead(all, inv, true) && static_cast<std::uint32_t>(inv) - 0xC0000006u >= 3u)
            for (const GcGun& g : all) {
                if (!GsMineToUse(inv, g)) continue;
                std::string s = GcName(g);
                s.erase(0, std::min(s.size(), s.find_first_not_of("* ")));
                if (g.place < 0) s += ", stored";
                if (const int k = ++same[s]; k > 1) s += " " + std::to_string(k);
                own_.push_back({0, g.hash, g.guid, s, 1}), seen.insert(g.hash);
            }
        EachGun([&](const std::string& raw, unsigned give, unsigned rare) {
            if (rare || seen.count(give)) return;
            if (WCatOf(give) == kWCatThrown) {
                if (exists_("GET_PED_AMMO_TYPE_FROM_WEAPON")) if (const unsigned type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(ctx_.ped, give)) ammo.insert(type);
                if (const int n = ThrownCount(give); n > 0) { own_.push_back({1, give, {}, NiceName(raw, false), n}), ammo.insert(give); return; }
            }
            if (const int n = ItemCount(give); n > 0) own_.push_back({2, give, {}, NiceName(raw, false), n}), ammo.insert(give);
        });
        for (const auto& r : item_cat::kItems) {
            if (ammo.count(r.id)) continue;
            if (const int n = ItemAll(r.id); n > 0) own_.push_back({2, r.id, {}, r.name, n});
        }
    }
    if (Feature* f = Find("cmd.remove")) {
        f->options.clear();
        for (const Own& o : own_) f->options.push_back(o.name);
        f->i = 0;
    }
}
void RmItem(unsigned id, int n, const std::string& name) { if (id && n > 0) rmQ_.push_back({id, n, name}); }
void GrOne(const Own& o) {
    if (gr_.stage) { WswSay("WAIT, THE LAST ONE IS STILL BEING REMOVED"); return; }
    if (gc_.stage || svGun_.stage || vf_.phase || gcUp_) { WswSay("WAIT, A GUN IS STILL BEING PUT ON"); return; }
    const std::uint64_t now = GetTickCount64();
    alignas(16) std::uint32_t cur[4] = {};
    if (exists_("GET_CURRENT_PED_WEAPON")) A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(cur), 0, true);
    if (cur[0] == o.id) A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0), heldWeapon_ = 0;
    kwList_.clear(), kwCur_ = 0, ghAt_ = 0, ghLeft_ = 0;
    std::erase_if(gbWas_, [&](const GcGun& g) { return g.guid == o.guid; });
    gbHad_.erase(o.guid);
    gr_ = GrJob{}, gr_.one = o.guid, gr_.what = o.name, gr_.stage = 1, gr_.start = 1, gr_.next = now + 100, gr_.until = now + 8000;
    Log("trainer: remove: " + o.name + " asked for");
}
void OwnGo(const Own& o, int n) {
    if (!Valid(ctx_.ped)) return;
    if (o.kind == 0) { GrOne(o); return; }
    int had = 0;
    if (o.kind == 1) {
        if (gunOwed_.gun == o.id) gunOwed_ = GunOwed{};
        const unsigned type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(ctx_.ped, o.id);
        had = std::max(0, ThrownCount(o.id));
        if (!type || !had) { WswSay("YOU HAVE NO " + SvUp(o.name)); return; }
        const int want = n <= 0 || n >= had ? 0 : had - n;
        if (!want) A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0), heldWeapon_ = 0;
        A::SET_PED_AMMO_BY_TYPE(ctx_.ped, type, want, 0x518E5C1C);
        const int is = A::GET_PED_AMMO_BY_TYPE(ctx_.ped, type);
        char b[140]; std::snprintf(b, sizeof(b), "trainer: remove: %s %d -> %d, wanted %d", o.name.c_str(), had, is, want); Log(b);
        if (is > want) RmItem(type, is - want, o.name);
        if (!want) RmItem(o.id, std::max(1, ItemCount(o.id)), o.name);
    } else {
        had = std::max(0, ItemAll(o.id));
        if (!had) { WswSay("YOU HAVE NO " + SvUp(o.name)); return; }
        int left = n <= 0 ? had : std::min(n, had);
        for (const unsigned id : ItemGrades(o.id)) if (const int c = std::min(left, std::max(0, ItemCount(id))); c > 0) RmItem(id, c, o.name), left -= c;
    }
    ownAt_ = 0;
    WswSay("REMOVED " + std::to_string(n <= 0 ? had : std::min(n, had)) + " " + SvUp(o.name), 2000);
}
void RmTick(std::uint64_t now) {
    if (ownWant_) {
        ownWant_ = false;
        if (searching_ && (!ownAt_ || now > ownAt_ + 8000)) { OwnRead(); SearchUpdate(); ownWant_ = false; }
    }
    if (rmQ_.empty() || now < rmAt_ || !Valid(ctx_.ped)) return;
    rmAt_ = now + 200;
    RmJob& j = rmQ_.front();
    const int had = std::max(0, ItemCount(j.id));
    if (j.had >= 0) { if (had < j.had) j.left -= j.had - had, j.tries = 0; else ++j.tries; }
    j.had = had;
    alignas(16) unsigned char g[32] = {};
    const bool found = had > 0 && j.left > 0 && j.tries < 6 && BagGuid(j.id, g);
    if (!found) {
        char b[150]; std::snprintf(b, sizeof(b), "trainer: remove: item %08X %s: %d left%s", j.id, j.name.c_str(), had, had && j.left > 0 ? ", IT DOES NOT GO" : ""); Log(b);
        if (had && j.left > 0) WswSay(SvUp(j.name) + ": COULD NOT BE REMOVED, THE GAME KEEPS IT", 3000);
        rmQ_.erase(rmQ_.begin()), ownAt_ = 0;
        return;
    }
    if (j.left >= had && !(j.tries & 1)) { RawNative("_0x3785B81DE362C478", {InvArg(HaveInv()), reinterpret_cast<std::uint64_t>(g)}); return; }
    for (int q = 0; q < std::min(j.left, 200); ++q) if (GrDelete(g, kGrWhy[j.tries / 2 % std::size(kGrWhy)]) < 0) break;
}
void RmHand() {
    if (!Valid(ctx_.ped)) return;
    alignas(16) std::uint32_t cur[4] = {};
    if (exists_("GET_CURRENT_PED_WEAPON")) A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(cur), 0, true);
    OwnRead();
    const Own* best = nullptr;
    std::vector<GcGun> all; int inv = 0;
    GcRead(all, inv, true);
    for (const Own& o : own_) {
        if (o.id != cur[0]) continue;
        const bool here = o.kind != 0 || std::any_of(all.begin(), all.end(), [&](const GcGun& g) { return g.guid == o.guid && g.place >= 0; });
        if (here && !best) best = &o;
    }
    if (!best) { WswSay("YOU ARE NOT HOLDING A WEAPON"); return; }
    const Own o = *best;
    OwnGo(o, 0);
}
void RmFill(int k) {
    shvi::ui::Page& p = *rmPage_[k];
    p.Clear();
    if (k == 0) p.Button("Remove the weapon in my hands", [this] { RmHand(); }).Hint("Only that one goes, the rest stays").Id("row:remove.hand");
    p.Choice("Enter removes", &rmAll_, {"As many as the row says", "All of it"}, [] {}).Hint(k == 0 ? "For throwables. A gun is always one gun" : "Left and Right on a row set how many").Id(k == 0 ? "row:remove.how" : "row:remove.howitem");
    int shown = 0;
    for (int kind = k == 0 ? 0 : 2; kind <= (k == 0 ? 1 : 2); ++kind) {
        bool head = false;
        for (const Own& o : own_) {
            if (o.kind != kind) continue;
            if (!head) head = true, p.Section(kind == 0 ? "Your weapons" : kind == 1 ? "Throwables" : "Your items");
            ++shown;
            if (kind == 0) { p.Button(o.name, [this, o] { OwnGo(o, 0); }).Hint("Enter removes this one"); continue; }
            int& n = rmMany_.try_emplace({kind, o.id}, 1).first->second;
            p.Int(o.name, &n, 1, 9999, 1, [this, o, &n] { OwnGo(o, rmAll_ ? 0 : n); }).EnterOnly().Amount().Live(Have(kind == 1 ? 2 : 0, o.id));
        }
    }
    if (!shown) p.Button(k == 0 ? "You have no weapons" : "You have no items", [] {}).Dim(true);
}
void RmLive(shvi::ui::Menu& menu) {
    for (int k = 0; k < 2; ++k) {
        const bool here = rmPage_[k] && menu.IsOpen() && &menu.Current() == rmPage_[k];
        if (here && (!rmIn_[k] || (!ownAt_ && rmQ_.empty() && !gr_.stage))) {
            const int at = menu.Cursor();
            OwnRead(), RmFill(k), ScAgain(rmPage_[k]);
            menu.SetCursor(std::clamp(at, 0, std::max(0, static_cast<int>(rmPage_[k]->Items().size()) - 1)));
        }
        rmIn_[k] = here;
    }
}
void GiFill(Feature& f) {
    gi_.clear(), f.options.clear();
    gi_.push_back({2, 0}), f.options.push_back("Cash");
    for (const auto& r : item_cat::kItems) gi_.push_back({0, r.id}), f.options.push_back(r.name);
    for (const auto& r : item_cat::kItems) if (ItHoldable(r.id) && !ItFood(r.id)) gi_.push_back({1, r.id}), f.options.push_back(std::string(r.name) + ", in your hands");
}
void GiGo(int i) {
    const Feature* f = Find("cmd.give");
    if (!f || i < 0 || i >= static_cast<int>(gi_.size()) || i >= static_cast<int>(f->options.size())) return;
    const GiRow g = gi_[static_cast<std::size_t>(i)];
    if (g.kind == 2) {
        Feature *much = Find("player.cashamount"), *go = Find("player.givecash");
        if (!much || !go || !go->run) return;
        if (giveAskN_ > 0) much->i = std::clamp(giveAskN_, 100, 1000000);
        WswSay("CASH: $" + std::to_string(much->i), 2500);
        go->run(ctx_, *go);
        return;
    }
    const int n = std::clamp(giveAskN_, 1, 9999);
    for (const auto& r : item_cat::kItems) {
        if (r.id != g.id) continue;
        const std::string name = r.name;
        if (g.kind == 1) HoldRowGo(g.id, name);
        else if (r.cat == 12) AnimalGo(g.id, name, n);
        else { ItGive(g.id, name, n); if (ItFood(g.id)) FoodGo(g.id, name, false); }
        return;
    }
}
bool QManyCmd() const {
    if (searchId_ != "@find" || quickCmd_ < 0) return false;
    const char* w = kQuick[quickCmd_].word;
    return !std::strcmp(w, "give") || !std::strcmp(w, "giveitem") || !std::strcmp(w, "remove");
}
void QuickMany(const std::vector<std::string>& list) {
    qMany_ = 0;
    std::string q = quickQuery_;
    while (!q.empty() && q.back() == ' ') q.pop_back();
    const std::size_t sp = q.rfind(' ');
    if (sp == std::string::npos) return;
    std::string t = q.substr(sp + 1);
    const std::string rest = q.substr(0, q.find_last_not_of(' ', sp) + 1);
    if (t == "all") { quickQuery_ = rest; return; }
    const bool sure = t.size() > 1 && (t[0] == 'x' || t.back() == 'x');
    if (sure) { if (t[0] == 'x') t.erase(0, 1); else t.pop_back(); }
    if (t.empty() || t.size() > 7 || t[0] == '0' || !std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; })) return;
    if (!sure) {
        const std::vector<std::string> words = QWords(rest);
        for (const std::string& o : list) {
            const std::string s = Lower(o);
            if (s.find(t) == std::string::npos) continue;
            if (std::all_of(words.begin(), words.end(), [&](const std::string& w) { return s.find(w) != std::string::npos; })) return;
        }
    }
    qMany_ = std::atoi(t.c_str()), quickQuery_ = rest;
}
std::string QuickManyNote(int j, bool shown) const {
    const char* w = kQuick[quickCmd_].word;
    const std::size_t at = static_cast<std::size_t>(j);
    int n = qMany_;
    if (!std::strcmp(w, "give")) {
        if (at >= wpick_.size() || wpick_[at].rareItem || WCatOf(wpick_[at].give) != kWCatThrown) return "";
        if (shown && !n) n = 5;
    } else if (!std::strcmp(w, "remove")) {
        if (at >= own_.size() || own_[at].kind == 0) return "";
        if (shown) return n ? " x" + std::to_string(std::min(n, own_[at].n)) + " of " + std::to_string(own_[at].n) : ", all " + std::to_string(own_[at].n);
    } else if (shown && at < gi_.size() && gi_[at].kind == 2) return n ? " $" + std::to_string(std::clamp(n, 100, 1000000)) : "";
    else if (shown && at < gi_.size() && gi_[at].kind == 1) return "";
    return n ? " x" + std::to_string(n) : "";
}
