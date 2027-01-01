public:
struct LpBar { shvi::ui::Page* page = nullptr; std::string filter; bool refill = false; int to = -1; };
enum { LP_NONE = -1, LP_STAND = 0, LP_FAV = 1, LP_KEY = 2, LP_GUN = 3, LP_ITEM = 4, LP_TELE = 5, LP_COUNT = 6 };
LpBar lp_[LP_COUNT];
bool menuNow_ = false;
void MenuNow() { ++listVersion, menuNow_ = true; }
bool TakeMenuNow() { const bool b = menuNow_; menuNow_ = false; return b; }
int lpNow_ = LP_NONE;
void LpType(int k) {
    if (lpNow_ != LP_NONE) { lp_[lpNow_].refill = true; if (lpNow_ != LP_STAND && lpNow_ != LP_GUN && lpNow_ != LP_ITEM && lpNow_ != LP_TELE) lp_[lpNow_].filter.clear(), lp_[lpNow_].to = 0; }
    lpNow_ = k;
    if (k != LP_NONE) lp_[k].filter.clear(), lp_[k].refill = true, lp_[k].to = 0;
}
void LpEdit(char c) {
    if (lpNow_ == LP_NONE) return;
    LpBar& b = lp_[lpNow_];
    if (!c) { if (!b.filter.empty()) b.filter.pop_back(); } else if (b.filter.size() < 40) b.filter += c;
    b.refill = true, b.to = b.filter.empty() ? 0 : 1;
}
void LpRow(int k, const char* what, const char* hint) {
    LpBar& b = lp_[k];
    b.page->Button(lpNow_ == k ? "Search: " + b.filter + "_" : b.filter.empty() ? std::string(what) + "  (press Enter, then type)" : "Search: " + b.filter, [this, k] { LpType(lpNow_ == k ? LP_NONE : k); }).Hint(hint);
}
void LpFill(int k) {
    if (!lp_[k].page) return;
    lp_[k].page->Clear();
    if (k == LP_STAND) StandFill(); else if (k == LP_FAV) FavFill(); else if (k == LP_GUN) GunFill(); else if (k == LP_ITEM) ItemFill(); else if (k == LP_TELE) TeleFill(); else HkAddFill();
    if (QWords(lp_[k].filter).empty()) ScAgain(lp_[k].page);
}
void LpLive(shvi::ui::Menu& menu) {
    hkMenu_ = &menu;
    HaveTick(menu), RmLive(menu), OwLive(menu);
    for (int k = 0; k < LP_COUNT; ++k) {
        LpBar& b = lp_[k];
        const bool here = b.page && menu.IsOpen() && &menu.Current() == b.page;
        if (!here && lpNow_ == k) LpType(LP_NONE);
        if (!here && (k == LP_GUN || k == LP_ITEM || k == LP_TELE) && !b.filter.empty()) b.filter.clear(), b.refill = true;
        if (!b.refill) continue;
        b.refill = false;
        LpFill(k);
        if (here && (b.to >= 0 || menu.Cursor() >= static_cast<int>(b.page->Items().size()))) menu.SetCursor(std::max(b.to, 0));
        b.to = -1;
    }
}
void StandFill() {
    shvi::ui::Page& p = *lp_[LP_STAND].page;
    LpRow(LP_STAND, "Search standouts...", "The list below follows what you type. Enter spawns the marked one, Esc stops typing");
    const std::string& s = lp_[LP_STAND].filter;
    const std::vector<std::string> words = QWords(s);
    if (words.empty()) { for (const auto& [key, full] : standouts_) VsRow(p, key, full); return; }
    std::vector<std::pair<int, const std::pair<ModelKey, std::string>*>> hits;
    for (const auto& x : standouts_) if (const int n = QScore(Lower(x.second), Lower(s), words); n > 0) hits.push_back({n, &x});
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    const int least = hits.empty() ? 0 : QCut(hits[0].first);
    for (const auto& h : hits) if (h.first >= least) VsRow(p, h.second->first, h.second->second);
    if (hits.empty()) p.Button("No standout is called that", [] {}).Dim(true);
}
void LpFeatures(int k, std::vector<std::pair<std::string, std::string>>& out) {
    const std::string& s = lp_[k].filter;
    const std::vector<std::string> words = QWords(s);
    struct Hit { int score; std::string id, label; };
    std::vector<Hit> hits;
    const auto look = [&](const std::string& label) { return QScore(Lower(label), Lower(s), words); };
    for (std::size_t i = 0; i < findLabels_.size() && i < findIds_.size(); ++i) if (const int n = look(findLabels_[i]); n > 0) hits.push_back({n, findIds_[i], findLabels_[i]});
    for (const PkPair& p : kPick) {
        const Feature* f = Find(p.list);
        if (!f || f->kind != Kind::Choice || !Usable(*f)) continue;
        for (const std::string& o : f->options) if (const int n = look(o); n > 0) hits.push_back({n - 20, PkPick(p.list, o), NiceName(o, true) + "   [" + f->label.substr(0, f->label.find(" (")) + "]"});
    }
    if (const Feature* f = Find("spawn.model")) for (std::size_t i = 0; i < models_.size() && i < f->options.size(); ++i) if (const int n = look(f->options[i]); n > 0) hits.push_back({n - 10, PkVeh(models_[i]), VsName(f->options[i]) + "   [Vehicle]"});
    EachGun([&](const std::string& name, unsigned give, unsigned rare) { if (const int n = look(name); n > 0) hits.push_back({n - 10, PkGun(give, rare), NiceName(name, false) + "   [Weapon]"}); });
    for (const auto& r : item_cat::kItems) if (ItHoldable(r.id)) if (const int n = look(r.name); n > 0) hits.push_back({n - 24, PkHex("use:%llx", r.id), std::string("Hold ") + r.name});
    for (const auto& r : item_cat::kItems) if (const int n = look(r.name); n > 0) hits.push_back({n - 25, PkHex("item:%llx", r.id), std::string(r.name) + "   [Item]"});
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.score > b.score; });
    for (std::size_t i = 0; i < hits.size() && i < 80; ++i) out.push_back({hits[i].id, hits[i].label});
}
shvi::ui::Menu* hkMenu_ = nullptr;
struct PkPair { const char* list; const char* go; };
static constexpr PkPair kPick[] = {{"my.place", "my.place"}, {"tp.landmark", "tp.landmarkgo"}, {"leo8.int", "leo8.intgo"}, {"leo13.hid", "leo13.hidgo"},
                                   {"leo10.loc", "leo10.locgo"}, {"leo30.place", "leo30.go"}, {"spawn.pedmodel", "spawn.ped"}};
static std::uint32_t PkHash(const std::string& s) { std::uint32_t h = 2166136261u; for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 16777619u; return h; }
static std::string PkHex(const char* f, unsigned long long a) { char b[64]; std::snprintf(b, sizeof(b), f, a); return b; }
static std::string PkVeh(ModelKey m) { return PkHex("veh:%llx", static_cast<unsigned long long>(m)); }
static std::string PkGun(unsigned give, unsigned rare) { char b[40]; std::snprintf(b, sizeof(b), "wep:%x:%x", give, rare); return b; }
static std::string PkPick(const char* list, const std::string& option) { return std::string("pick:") + list + PkHex(":%llx", PkHash(option)); }
static std::string PkSave(int k, const std::string& name) { static const char* const w[] = {"svcar:%llx", "svgun:%llx", "svset:%llx"}; return PkHex(w[std::clamp(k, 0, 2)], PkHash(name)); }
template <class F> void EachGun(F fn) {
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    int known = 0;
    if (base) for (const auto& w : kWeapons) if (w.hash && vicat::WeaponKnown(base, w.hash)) ++known;
    for (const auto& w : kWeapons) if (w.hash && (!known || vicat::WeaponKnown(base, w.hash))) fn(std::string(w.name), static_cast<unsigned>(w.hash), 0u);
    for (const auto& r : kRareWeapons) fn(std::string("[UNIQUE] ") + (r.name[0] == '*' ? r.name + 2 : r.name), static_cast<unsigned>(r.base ? r.base : r.item), static_cast<unsigned>(r.item));
}
std::string PkFor(const std::string& row) {
    if (row == "spawn.model" || row == "spawn.vehicle") { const ModelKey m = SelectedPick(); return m ? PkVeh(m) : row; }
    if (row == "weapon.equip" || row == "weapon.givedirect") {
        const Feature* f = Find("weapon.equip");
        return f && f->i >= 0 && f->i < static_cast<int>(wpick_.size()) ? PkGun(wpick_[static_cast<std::size_t>(f->i)].give, wpick_[static_cast<std::size_t>(f->i)].rareItem) : row;
    }
    for (const PkPair& p : kPick) if (row == p.list || row == p.go) {
        const Feature* f = Find(p.list);
        return f && f->kind == Kind::Choice && f->i >= 0 && f->i < static_cast<int>(f->options.size()) ? PkPick(p.list, f->options[static_cast<std::size_t>(f->i)]) : row;
    }
    return row;
}
struct PkWhat { std::string label; int star = 0; std::function<void()> go; };
bool PkFind(const std::string& id, PkWhat& w) {
    unsigned long long a = 0;
    unsigned b = 0, c = 0;
    char list[48] = {};
    if (std::sscanf(id.c_str(), "veh:%llx", &a) == 1) {
        const ModelKey key = static_cast<ModelKey>(a);
        const Feature* f = Find("spawn.model");
        w.label = "Vehicle";
        for (std::size_t i = 0; f && i < models_.size() && i < f->options.size(); ++i) if (models_[i] == key) { w.label = VsName(f->options[i]); break; }
        w.star = StandoutOf(key) ? 1 : 0;
        w.go = [this, key] { if (!SpawnTooSoon()) SpawnPicked(ctx_, key); };
        return true;
    }
    if (std::sscanf(id.c_str(), "wep:%x:%x", &b, &c) == 2) {
        std::string raw;
        EachGun([&](const std::string& name, unsigned give, unsigned rare) { if (raw.empty() && give == b && rare == c) raw = name; });
        w.label = raw.empty() ? std::string("Weapon") : NiceName(raw, false, &w.star);
        const std::string name = w.label;
        w.go = [this, name, b, c] { GivePicked(name, b, c); };
        return true;
    }
    if (std::sscanf(id.c_str(), "item:%x", &b) == 1) {
        b = ItemMain(b);
        for (const auto& r : item_cat::kItems) if (r.id == b) {
            const std::string name = r.name;
            w.label = name;
            w.go = [this, name, b] { if (ItCat(b) == 12) AnimalGo(b, name, ItMany(b)); else ItGive(b, name, ItMany(b)); };
            return true;
        }
        return false;
    }
    if (std::sscanf(id.c_str(), "use:%x", &b) == 1) {
        for (const auto& r : item_cat::kItems) if (r.id == b) {
            const std::string name = r.name;
            w.label = "Hold " + name;
            w.go = [this, name, b] { HoldRowGo(b, name); };
            return true;
        }
        return false;
    }
    if (std::sscanf(id.c_str(), "pick:%47[^:]:%x", list, &b) == 2) {
        for (const PkPair& p : kPick) if (!std::strcmp(p.list, list)) {
            Feature* f = Find(p.list);
            if (!f) return false;
            w.label = f->label;
            w.go = [this, b, p] {
                Feature* l = Find(p.list);
                Feature* go = Find(p.go);
                for (std::size_t i = 0; l && go && i < l->options.size(); ++i) if (PkHash(l->options[i]) == b) {
                    l->i = static_cast<int>(i);
                    if (!Activate(*go)) flash_ = "NOT POSSIBLE NOW", flashUntil_ = GetTickCount64() + 2000;
                    return;
                }
                flash_ = "THAT ONE IS NOT IN THE LIST ANY MORE", flashUntil_ = GetTickCount64() + 2500;
            };
            for (const std::string& o : f->options) if (PkHash(o) == b) { w.label = NiceName(o, true); break; }
            return true;
        }
        return false;
    }
    static const char* const kSaved[] = {"svcar:%x", "svgun:%x", "svset:%x"};
    for (int k = 0; k < 3; ++k) if (std::sscanf(id.c_str(), kSaved[k], &b) == 1) {
        w.label = k == SV_CAR ? "Saved car" : k == SV_GUN ? "Saved loadout" : "Saved settings";
        for (const std::string& n : svNames_[k]) if (PkHash(n) == b) w.label = n;
        w.go = [this, k, b] {
            for (const std::string& n : svNames_[k]) if (PkHash(n) == b) { const std::string name = n; if (k == SV_CAR) SvCarPut(name, true); else if (k == SV_GUN) SvGunLoad(name); else SvSetLoad(name); return; }
            flash_ = "THAT SAVE IS GONE", flashUntil_ = GetTickCount64() + 2500;
        };
        return true;
    }
    if (std::sscanf(id.c_str(), "row:%x", &b) == 1) {
        const shvi::ui::Item* it = hkMenu_ ? hkMenu_->FindRow(b) : nullptr;
        w.label = it ? it->label : "A button that is not in the menu now";
        w.go = [this, b] {
            const shvi::ui::Item* now = hkMenu_ ? hkMenu_->FindRow(b) : nullptr;
            if (!now) { flash_ = "THAT BUTTON IS NOT IN THE MENU NOW", flashUntil_ = GetTickCount64() + 2500; return; }
            const auto press = now->onSelect;
            press();
        };
        return true;
    }
    return false;
}
std::string HkLabel(const std::string& id) {
    if (const Feature* f = Find(id.c_str())) return f->label;
    PkWhat w;
    return PkFind(id, w) ? w.label : std::string();
}
void HkRun(const std::string& id) {
    if (Feature* f = Find(id.c_str())) { HkFire(*f); return; }
    PkWhat w;
    if (!PkFind(id, w)) return;
    Log("trainer: hotkey: " + w.label);
    const std::string before = flash_;
    w.go();
    if (flash_ == before || flash_.empty()) flash_ = SvUp(w.label), flashUntil_ = GetTickCount64() + 2000;
}
std::vector<Feature*> gunRows_;
void GunFill() {
    shvi::ui::Page& p = *lp_[LP_GUN].page;
    LpRow(LP_GUN, "Search all weapons...", "The list below follows what you type. Enter gives you the marked one at once, Esc shows the normal page again");
    const std::string& s = lp_[LP_GUN].filter;
    const std::vector<std::string> words = QWords(s);
    if (words.empty()) {
        p.Section("Weapons");
        for (int c = 0; c < kWCatN; ++c)
            if (gunCat_[c]) p.Submenu(kWCats[c], *gunCat_[c]).Tag(std::to_string(gunCount_[c]), kTagCount).Hint(c == kWCatThrown ? "Left / Right on one: how many. Enter gives them" : "Enter on one gives it to you now");
        p.Section("Your guns");
        for (Feature* f : gunRows_) FeatureRow(p, *f);
        if (rmPage_[0]) p.Submenu("Remove weapons and throwables", *rmPage_[0]).Hint("Everything you have, one row each. Enter takes it away, Left and Right set how many of a throwable");
        return;
    }
    struct Hit { int score, star; std::string name; unsigned give, rare; };
    std::vector<Hit> hits;
    EachGun([&](const std::string& name, unsigned give, unsigned rare) {
        int star = 0;
        const std::string nice = NiceName(name, false, &star);
        if (const int n = QScore(Lower(nice), Lower(s), words); n > 0) hits.push_back({n, star, nice, give, rare});
    });
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.score != b.score ? a.score > b.score : a.name < b.name; });
    const int least = hits.empty() ? 0 : QCut(hits[0].score);
    for (const Hit& h : hits) if (h.score >= least) {
        GunRow(p, h.name, h.give, h.rare, h.star);
    }
    if (hits.empty()) p.Button("No weapon is called that", [] {}).Dim(true);
}
struct VgJob { ModelKey model{}; std::uint64_t end = 0, next = 0; Ref car{}; Vec3 me{}; bool air = false; int fixes = 0, good = 0; };
VgJob vg_;
void VgArm(ModelKey m) {
    vg_ = VgJob{};
    if (!Valid(ctx_.ped)) return;
    vg_.model = m, vg_.end = GetTickCount64() + 8000;
    vg_.me = A::GET_ENTITY_COORDS(ctx_.ped, false), vg_.air = ctx_.inVehicle || A::IS_ENTITY_IN_AIR(ctx_.ped);
    vg_.air = vg_.air || ncOn_;
}
static bool VgGround(float x, float y, float from, float* z) {
    float g[4] = {}, n[4] = {};
    if (!A::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(V(x, y, from), reinterpret_cast<std::uint64_t>(g), reinterpret_cast<std::uint64_t>(n))) return false;
    *z = g[0];
    return true;
}
std::vector<std::pair<Ref, std::uint64_t>> trk_;
std::uint64_t trkNext_ = 0;
void TrkWatch(const Ref& car) { if (Valid(car) && FeatOn("veh.spawnclean")) trk_.push_back({car, GetTickCount64() + 10000}); }
void TrkTick(std::uint64_t now) {
    if (trk_.empty() || now < trkNext_) return;
    trkNext_ = now + 250;
    trk_.erase(std::remove_if(trk_.begin(), trk_.end(), [&](const std::pair<Ref, std::uint64_t>& t) { const int r = TrackerOff(t.first); return now > t.second || r < 0 || r == 2; }), trk_.end());
}
void VgTick(std::uint64_t now) {
    TrkTick(now);
    if (!vg_.model || now < vg_.next) return;
    vg_.next = now + 60;
    if (now > vg_.end || !Valid(ctx_.ped)) { if (!Valid(vg_.car)) Log("trainer: new car: not found, its height was not checked"); vg_ = VgJob{}; return; }
    if (!Valid(vg_.car))
        for (const Ref& v : Nearby(ctx_, SHVI_ENTITY_VEHICLE, 300.0f, true)) {
            if (!Valid(v) || ModelOf(v) != vg_.model || !A::DOES_ENTITY_EXIST(v)) continue;
            if (std::none_of(preSpawnVeh_.begin(), preSpawnVeh_.end(), [&](const Ref& p) { return Same(p, v); })) {
                vg_.car = v; TrkWatch(v);
                if (FeatOn("veh.delprev") && Valid(spawnedLast_) && !Same(spawnedLast_, v) && A::DOES_ENTITY_EXIST(spawnedLast_)) OldCarGoes(spawnedLast_);
                spawnedLast_ = v;
                break;
            }
        }
    if (!Valid(vg_.car)) return;
    if (!A::DOES_ENTITY_EXIST(vg_.car)) { vg_ = VgJob{}; return; }
    const Vec3 at = A::GET_ENTITY_COORDS(vg_.car, false);
    Vec3 mn{}, mx{};
    ModelDims(vg_.model, &mn, &mx);
    const float down = std::clamp(-mn.z, 0.0f, 8.0f), low = at.z - down;
    float under = 0, near_ = 0, to = 0, w[4] = {};
    const bool a = VgGround(at.x, at.y, at.z + 1.0f, &under), b = !vg_.air && VgGround(at.x, at.y, vg_.me.z + 3.0f, &near_);
    if (!a && !b) {
        if (now + 1500 < vg_.end || vg_.air || low < vg_.me.z + 2.0f) return;
        to = vg_.me.z - 1.0f;
    } else to = b && (!a || under > vg_.me.z + 6.0f || low - under > 1.5f) ? near_ : under;
    bool water = false;
    if (exists_("GET_WATER_HEIGHT_NO_WAVES") && A::GET_WATER_HEIGHT_NO_WAVES(V(at.x, at.y, std::max(at.z, to) + 2.0f), reinterpret_cast<std::uint64_t>(w)) && w[0] > to + 0.3f) to = w[0], water = true;
    const float gap = low - to;
    if (gap <= 1.5f) {
        if (++vg_.good >= 3 || ctx_.inVehicle) vg_ = VgJob{}; else vg_.next = now + 300;
        return;
    }
    char t[200];
    std::snprintf(t, sizeof(t), "trainer: new car: %.1f m above the %s (car %.1f, you %.1f)%s", gap, water ? "water" : "ground", at.z, vg_.me.z, vg_.fixes < 3 ? ", put down" : ", left there");
    Log(t);
    if (++vg_.fixes > 3) { vg_ = VgJob{}; return; }
    vg_.good = 0, vg_.next = now + 500;
    A::SET_ENTITY_VELOCITY(vg_.car, V(0, 0, 0));
    A::SET_ENTITY_COORDS(vg_.car, V(at.x, at.y, to + down + 0.2f), false, false, false, false, -1.0f);
    if (!water) A::SET_VEHICLE_ON_GROUND_PROPERLY(vg_.car, true, 0, false);
}
void SetTyping(bool on) { mny::typing.store(on), wardhook::menuType.store(on); }
std::string MenuClock() {
    const Feature* f = Find("time.sync");
    if (!f || !f->on || !Usable(*f)) return {};
    const int h = A::GET_CLOCK_HOURS(), m = A::GET_CLOCK_MINUTES();
    char b[24];
    std::snprintf(b, sizeof(b), "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
    return b;
}
void FeatureRow(shvi::ui::Page& p, Feature& f) {
    Feature* fp = &f;
    switch (f.kind) {
        case Kind::Action: p.Button(f.label, [this, fp] { Activate(*fp); }); break;
        case Kind::Toggle: p.Toggle(f.label, &f.on, [this, fp] { Activate(*fp); }); break;
        case Kind::Int: p.Int(f.label, &f.i, f.imin, f.imax, f.istep, [this, fp] { Activate(*fp); }); break;
        case Kind::Float: p.Float(f.label, &f.f, f.fmin, f.fmax, f.fstep, 2, [this, fp] { Activate(*fp); }); break;
        case Kind::Choice: p.Choice(f.label, &f.i, f.options, [this, fp] { Activate(*fp); }).Shown(NiceFor(f)); break;
    }
    if (SkyRowOf(f.id) || f.id == "mny.seastate") p.Lowest("Game");
    if (const char* h = SkyHint(f.id)) p.Hint(h);
    const std::string tag = Tag(f);
    if (!tag.empty()) p.Tag(tag, TagColor(f));
    if (f.id == "rare.tool") p.Live(Have(3, 0));
    if (f.id == "rare.doc") p.Live(Have(3, 1));
    if (f.id == "rare.set") p.Live(Have(3, 2));
    if (f.id == "stat.rawval") p.EnterOnly();
    p.Hint(Hint(f)).Dim(!Usable(f)).Id(f.id);
}
std::vector<std::string> fav_;
bool hkLoaded_ = false;
bool IsFav(const std::string& id) const { return std::find(fav_.begin(), fav_.end(), id) != fav_.end(); }
void FavFlip(const std::string& id) {
    const std::string label = HkLabel(id);
    if (label.empty()) return;
    const auto it = std::find(fav_.begin(), fav_.end(), id);
    const bool add = it == fav_.end();
    if (add) fav_.push_back(id); else fav_.erase(it);
    std::string o;
    for (const std::string& s : fav_) o += s + "\n";
    const std::string r = SvRoot();
    const bool ok = !r.empty() && SvPut(r + "favourites.txt", o);
    flash_ = !ok ? "COULD NOT WRITE THE FAVOURITES FILE" : SvUp(label) + (add ? ": ADDED TO FAVOURITES" : ": REMOVED FROM FAVOURITES"), flashUntil_ = GetTickCount64() + 2500;
    lp_[LP_FAV].refill = true;
}
void FavFill() {
    shvi::ui::Page& p = *lp_[LP_FAV].page;
    LpRow(LP_FAV, "Search something to add...", "Type a word: every feature, place, vehicle and weapon that fits is listed below. Enter adds it here, Enter again takes it out, Esc stops typing");
    if (!QWords(lp_[LP_FAV].filter).empty()) {
        std::vector<std::pair<std::string, std::string>> hits;
        LpFeatures(LP_FAV, hits);
        for (const auto& h : hits) {
            const std::string id = h.first;
            p.Button((IsFav(id) ? "Remove:  " : "Add:  ") + h.second, [this, id] { FavFlip(id); }).Id(id);
        }
        if (hits.empty()) p.Button("Nothing is called that", [] {}).Dim(true);
        return;
    }
    int n = 0;
    for (const std::string& id : fav_) {
        if (Feature* f = Find(id.c_str())) { FeatureRow(p, *f), ++n; continue; }
        PkWhat w;
        if (!PkFind(id, w)) continue;
        ++n;
        p.Button(w.label, [this, id] { HkRun(id); }).Id(id);
        if (w.star) p.Star(w.star);
    }
    if (!n) p.Button("Nothing here yet: search above, or press " + HkBoth(hkOwn_[4]) + " on any row", [] {}).Dim(true);
}
struct HkChord { int key = 0, mods = 0, also[2] = {0, 0}, pad = 0; bool down = true, padDown = true; };
struct HkBind : HkChord { std::string id; bool on = true; };
struct HkOwn : HkChord {
    const char* id; const char* name; const char* hint; int first, firstPad; bool on = true;
    HkOwn(const char* i, const char* n, const char* h, int k, int p) : id(i), name(n), hint(h), first(k), firstPad(p) { key = k, pad = p; }
    void Reset() { key = first, pad = firstPad, mods = also[0] = also[1] = 0, on = down = padDown = true; }
};
enum { HP_NAV = 0x330F };
std::vector<HkBind> hk_;
bool hkAll_ = true;
HkOwn hkOwn_[6] = {{"menu", "Open and close the menu", "Always on, so you can never lock yourself out", 0x73, 0x0201},
                   {"quick", "Quick bar", "Type a command or a feature", 0x74, 0},
                   {"browse", "Preview browser", "Look at clothes, vehicles and peds", 0x75, 0},
                   {"report", "Lighting report", "Writes a report file", 0x78, 0},
                   {"fav", "Add the marked row to Favourites", "Works while the menu is open", 0x2D, 0x4400},
                   {"bind", "Give the marked row a hotkey", "Works while the menu is open", 0x24, 0x8400}};
std::string hkFor_;
std::uint64_t hkSince_ = 0;
bool hkClear_ = false, hkPadLast_ = false;
int hkMod_ = 0, hkHeld_ = 0, hkPadSeen_ = 0;
std::vector<int> hkSeen_;
std::string hkNote_;
bool HkCapturing() const { return !hkFor_.empty(); }
static bool HkPlain(const HkChord& c) { return !c.mods && !c.also[0]; }
int HkMenuKey() const { return HkPlain(hkOwn_[0]) ? hkOwn_[0].key : 0xFFFF; }
int HkMenuPad() const { return hkOwn_[0].pad; }
void HkPadLast(bool pad) { hkPadLast_ = pad; }
std::string HkShort(const HkChord& c) const { return hkPadLast_ && c.pad ? HkPadName(c.pad) : HkName(c); }
std::string HkFooter() const { return (hkOwn_[4].on ? HkShort(hkOwn_[4]) + ": Favourite" : std::string()) + (hkOwn_[5].on ? "    " + HkShort(hkOwn_[5]) + ": Hotkey" : std::string()); }
static int HkBits(int m) { int n = 0; for (; m; m &= m - 1) ++n; return n; }
static std::string HkPadName(int m) {
    static const std::pair<int, const char*> k[] = {{0x0100, "LB"}, {0x0200, "RB"}, {0x0400, "LT"}, {0x0800, "RT"}, {0x0040, "L3"}, {0x0080, "R3"}, {0x0020, "View"}, {0x0010, "Menu"},
                                                    {0x1000, "A"}, {0x2000, "B"}, {0x4000, "X"}, {0x8000, "Y"}, {0x0001, "D-pad Up"}, {0x0002, "D-pad Down"}, {0x0004, "D-pad Left"}, {0x0008, "D-pad Right"}};
    std::string s;
    for (const auto& e : k) if (m & e.first) s += (s.empty() ? "" : " + ") + std::string(e.second);
    return s.empty() ? "nothing" : s;
}
static int HkPadNow() {
    const mny::Pad p = mny::ReadPad();
    return p.ok ? (p.buttons & 0xF3FF) | (p.lt > 0x60 ? 0x0400 : 0) | (p.rt > 0x60 ? 0x0800 : 0) : 0;
}
static std::string HkName(int vk) {
    if (!vk) return "no key";
    if (vk == 1) return "Left mouse";
    if (vk == 2) return "Right mouse";
    if (vk >= 0xA0 && vk <= 0xA5) { static const char* const n[] = {"Left Shift", "Right Shift", "Left Ctrl", "Right Ctrl", "Left Alt", "Right Alt"}; return n[vk - 0xA0]; }
    if (vk == 4) return "Middle mouse";
    if (vk == 5) return "Mouse 4";
    if (vk == 6) return "Mouse 5";
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x6F);
    if (vk >= 0x60 && vk <= 0x69) return "Num " + std::to_string(vk - 0x60);
    const bool far_ = (vk >= 0x21 && vk <= 0x2E) || vk == 0x6F || vk == 0x90;
    const LONG scan = static_cast<LONG>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC)) << 16 | (far_ ? 1l << 24 : 0);
    char b[48] = {};
    if (GetKeyNameTextA(scan, b, sizeof(b)) > 0) { std::string s; for (const char* c = b; *c; ++c) if (*c >= 0x20 && *c < 0x7F) s += *c; if (!s.empty()) return s; }
    std::snprintf(b, sizeof(b), "Key %d", vk);
    return b;
}
static int HkMods() { return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1 : 0) | ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 2 : 0) | ((GetAsyncKeyState(VK_MENU) & 0x8000) ? 4 : 0); }
static bool HkNav(int vk) { static const shvi::ui::KeyMap map; const auto a = map.Map(static_cast<std::uint32_t>(vk)); return a != shvi::ui::Action::None && a != shvi::ui::Action::Open; }
static bool HkHit(int vk, bool& down) {
    if (!vk) return false;
    const int s = GetAsyncKeyState(vk);
    const bool is = (s & 0x8000) != 0, hit = !down && (is || (s & 1));
    down = is;
    return hit;
}
static std::string HkName(const HkChord& b) {
    std::string s = std::string(b.mods & 1 ? "Ctrl + " : "") + (b.mods & 2 ? "Shift + " : "") + (b.mods & 4 ? "Alt + " : "");
    for (int a : b.also) if (a) s += HkName(a) + " + ";
    return s + HkName(b.key);
}
static std::string HkBoth(const HkChord& b) { return !b.pad ? HkName(b) : !b.key ? HkPadName(b.pad) : HkName(b) + "  /  " + HkPadName(b.pad); }
static bool HkHeld(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static bool HkUses(const HkChord& c, int vk) { return vk && (c.key == vk || c.also[0] == vk || c.also[1] == vk); }
static bool HkCovers(const HkChord& all, const HkChord& part) {
    return part.key && (part.mods & all.mods) == part.mods && HkUses(all, part.key) && (!part.also[0] || HkUses(all, part.also[0])) && (!part.also[1] || HkUses(all, part.also[1]));
}
static bool HkSame(const HkChord& a, const HkChord& b) { return HkCovers(a, b) && HkCovers(b, a); }
static bool HkAnyNav(const HkChord& c) { return c.key <= 6 || HkNav(c.key) || (c.also[0] && (c.also[0] <= 6 || HkNav(c.also[0]))) || (c.also[1] && (c.also[1] <= 6 || HkNav(c.also[1]))); }
static bool HkKeys(HkChord& c) {
    if (!c.also[0]) return HkHit(c.key, c.down) && (HkMods() & c.mods) == c.mods;
    const bool is = HkHeld(c.key) && HkHeld(c.also[0]) && (!c.also[1] || HkHeld(c.also[1])) && (HkMods() & c.mods) == c.mods, hit = is && !c.down;
    c.down = is;
    return hit;
}
static bool HkPads(HkChord& c, int now) {
    const bool is = c.pad && (now & c.pad) == c.pad, hit = is && !c.padDown;
    c.padDown = is;
    return hit;
}
void HkSave() {
    std::string o = std::string("all ") + (hkAll_ ? "1" : "0") + "\n";
    const auto rest = [](const HkChord& k) { return " " + std::to_string(k.also[0]) + " " + std::to_string(k.also[1]) + " " + std::to_string(k.pad) + "\n"; };
    for (const HkOwn& w : hkOwn_) o += std::string("own ") + w.id + " " + std::to_string(w.key) + " " + (w.on ? "1" : "0") + " " + std::to_string(w.mods) + rest(w);
    for (const HkBind& b : hk_) o += "key " + b.id + " " + std::to_string(b.key) + " " + std::to_string(b.mods) + " " + (b.on ? "1" : "0") + rest(b);
    const std::string r = SvRoot();
    if (r.empty() || !SvPut(r + "hotkeys.txt", o)) flash_ = "COULD NOT WRITE THE HOTKEYS FILE", flashUntil_ = GetTickCount64() + 3000;
}
void HkLoad() {
    if (hkLoaded_) return;
    hkLoaded_ = true;
    const std::string r = SvRoot();
    if (r.empty()) return;
    char l[200], id[100];
    if (FILE* f = std::fopen((r + "favourites.txt").c_str(), "rb")) {
        while (std::fgets(l, sizeof(l), f)) if (std::sscanf(l, "%99s", id) == 1 && !IsFav(id)) fav_.push_back(id);
        std::fclose(f);
    }
    if (FILE* f = std::fopen((r + "hotkeys.txt").c_str(), "rb")) {
        while (std::fgets(l, sizeof(l), f)) {
            int k = 0, m = 0, on = 1, a1 = 0, a2 = 0, p = 0, n = 0;
            const auto vk = [](int x) { return x >= 0 && x < 255; };
            if (std::sscanf(l, "all %d", &on) == 1) hkAll_ = on != 0;
            else if ((n = std::sscanf(l, "own %99s %d %d %d %d %d %d", id, &k, &on, &m, &a1, &a2, &p)) >= 3) {
                for (HkOwn& w : hkOwn_) if (!std::strcmp(w.id, id) && vk(k) && vk(a1) && vk(a2) && (k > 0 || &w != hkOwn_)) {
                    w.key = k, w.on = on != 0 || &w == hkOwn_;
                    if (n == 7) w.mods = m & 7, w.also[0] = a1, w.also[1] = a2, w.pad = p & 0xFFFF;
                }
            } else if (std::sscanf(l, "key %99s %d %d %d %d %d %d", id, &k, &m, &on, &a1, &a2, &p) >= 4 && vk(k) && vk(a1) && vk(a2)) {
                HkBind b; b.id = id, b.key = k, b.mods = m & 7, b.on = on != 0, b.also[0] = a1, b.also[1] = a2, b.pad = p & 0xFFFF;
                hk_.push_back(b);
            }
        }
        std::fclose(f);
    }
    Log("trainer: hotkeys: " + std::to_string(hk_.size()) + " hotkeys, " + std::to_string(fav_.size()) + " favourites");
}
HkBind* HkOf(const std::string& id) { for (HkBind& b : hk_) if (b.id == id) return &b; return nullptr; }
void HkAsk(const std::string& id) {
    hkFor_ = id, hkSince_ = GetTickCount64(), hkClear_ = false, hkMod_ = hkHeld_ = hkPadSeen_ = 0, hkSeen_.clear(), hkNote_.clear();
    if (lpNow_ != LP_NONE) LpType(LP_NONE);
    RootSearchSetActive(false);
}
std::string HkPrompt() const {
    if (hkFor_.empty()) return {};
    return "PRESS A KEY, HOLD KEYS TOGETHER, OR HOLD 2+ CONTROLLER BUTTONS FOR: " + SvUp(hkFor_[0] == '@' ? std::string(hkOwn_[std::clamp(hkFor_[1] - '0', 0, 5)].name) : const_cast<Trainer*>(this)->HkLabel(hkFor_)) + "   (ESC / B = CANCEL)" + hkNote_;
}
void HkCaptureTick(std::uint64_t now) {
    flash_ = HkPrompt(), flashUntil_ = now + 400;
    const auto say = [&](const std::string& s) { flash_ = s, flashUntil_ = now + 3500; };
    if (now > hkSince_ + 15000) { hkFor_.clear(); say("NO KEY PRESSED, NOTHING CHANGED"); return; }
    std::vector<int> keys;
    int mod = 0;
    for (int vk = 1; vk < 0xF0; ++vk) {
        if (vk == 7 || vk == 0x0A || vk == 0x0B || vk == 0x0E || vk == 0x0F || (vk >= 0x10 && vk <= 0x12)) continue;
        if (!HkHeld(vk)) continue;
        if (vk >= 0xA0 && vk <= 0xA5) mod = vk; else keys.push_back(vk);
    }
    const int pad = HkPadNow();
    if (!hkClear_) { hkClear_ = keys.empty() && !mod && !pad; return; }
    if (std::find(keys.begin(), keys.end(), 0x1B) != keys.end()) { hkFor_.clear(); for (HkOwn& w : hkOwn_) w.down = true; for (HkBind& b : hk_) b.down = true; say("CANCELLED, NOTHING CHANGED"); return; }
    HkChord got;
    if (pad & ~hkPadSeen_ && (pad & hkPadSeen_) == hkPadSeen_) { hkPadSeen_ = pad; return; }
    if (hkPadSeen_) {
        if ((pad & hkPadSeen_) == hkPadSeen_) return;
        if (HkBits(hkPadSeen_) < 2) {
            const bool back = hkPadSeen_ == 0x2000;
            hkPadSeen_ = 0, hkClear_ = !pad && keys.empty() && !mod, hkSince_ = now;
            hkNote_ = "   ONE BUTTON IS NOT ENOUGH, HOLD 2 TOGETHER";
            if (back) hkFor_.clear(), say("CANCELLED, NOTHING CHANGED");
            return;
        }
        got.pad = hkPadSeen_;
    } else {
        bool more = false;
        for (int vk : keys) if (std::find(hkSeen_.begin(), hkSeen_.end(), vk) == hkSeen_.end() && hkSeen_.size() < 3) hkSeen_.push_back(vk), more = true;
        const bool all = std::all_of(hkSeen_.begin(), hkSeen_.end(), [&](int vk) { return std::find(keys.begin(), keys.end(), vk) != keys.end(); });
        if (mod) hkMod_ = mod;
        if (more || (!hkSeen_.empty() && all)) { hkHeld_ |= HkMods(); return; }
        if (hkSeen_.empty()) {
            if (mod || !hkMod_) return;
            got.key = hkMod_;
        } else {
            got.key = hkSeen_.back(), got.mods = hkHeld_;
            for (std::size_t i = 0; i + 1 < hkSeen_.size() && i < 2; ++i) got.also[i] = hkSeen_[i];
        }
    }
    const std::string id = hkFor_;
    hkFor_.clear();
    for (HkOwn& w : hkOwn_) w.down = w.padDown = true;
    for (HkBind& b : hk_) b.down = b.padDown = true;
    const std::string name = SvUp(got.pad ? HkPadName(got.pad) : HkName(got));
    if (id == "@0" && !got.pad && (HkAnyNav(got) || (got.key >= 0xA0 && got.key <= 0xA5))) { say(name + " CANNOT OPEN THE MENU, YOU NEED IT INSIDE THE MENU. PICK ANOTHER"); return; }
    if (id != "@0" && (got.pad ? got.pad == hkOwn_[0].pad : HkSame(got, hkOwn_[0]))) { say(name + " ALREADY OPENS THIS MENU, CHANGE THAT FIRST"); return; }
    std::string moved;
    const auto take = [&](HkChord& c, const std::string& was) {
        if (got.pad ? c.pad != got.pad : !HkSame(got, c)) return;
        if (got.pad) c.pad = 0; else c.key = c.mods = c.also[0] = c.also[1] = 0;
        moved = "  (WAS " + SvUp(was) + ")";
    };
    const auto put = [&](HkChord& c) {
        if (got.pad) c.pad = got.pad; else c.key = got.key, c.mods = got.mods, c.also[0] = got.also[0], c.also[1] = got.also[1];
        c.down = c.padDown = true;
    };
    for (int i = 1; i < 6; ++i) if (id != "@" + std::to_string(i)) take(hkOwn_[i], hkOwn_[i].name);
    for (HkBind& b : hk_) if (b.id != id) take(b, HkLabel(b.id));
    if (id[0] == '@') {
        HkOwn& w = hkOwn_[std::clamp(id[1] - '0', 0, 5)];
        put(w), w.on = true;
        say(SvUp(w.name) + ": " + name + moved);
    } else {
        HkBind* b = HkOf(id);
        if (!b) hk_.push_back(HkBind{}), b = &hk_.back(), b->id = id;
        put(*b), b->on = true;
        say(name + " = " + SvUp(HkLabel(id)) + moved);
    }
    HkSave();
    MenuNow();
}
void HkFire(Feature& f) {
    if (f.kind == Kind::Toggle) f.on = !f.on;
    else if (f.kind == Kind::Choice) f.i = f.options.empty() ? 0 : (f.i + 1) % static_cast<int>(f.options.size());
    else if (f.kind == Kind::Int) f.i = f.i + f.istep > f.imax ? f.imin : f.i + f.istep;
    else if (f.kind == Kind::Float) f.f = f.f + f.fstep > f.fmax + f.fstep * 0.01f ? f.fmin : f.f + f.fstep;
    const std::string before = flash_;
    if (!Activate(f)) { flash_ = SvUp(f.label) + ": NOT POSSIBLE NOW", flashUntil_ = GetTickCount64() + 2000; return; }
    if (flash_ != before && f.kind == Kind::Action) return;
    char v[48] = {};
    if (f.kind == Kind::Int) std::snprintf(v, sizeof(v), ": %d", f.i); else if (f.kind == Kind::Float) std::snprintf(v, sizeof(v), ": %.2f", f.f);
    std::string s = SvUp(f.label) + v;
    if (f.kind == Kind::Toggle) s += f.on ? ": ON" : ": OFF";
    if (f.kind == Kind::Choice && !f.options.empty()) s += ": " + SvUp(f.options[static_cast<std::size_t>(f.i)]);
    flash_ = s, flashUntil_ = GetTickCount64() + 2000;
}
unsigned HkTick(bool busy, bool menuOpen, const std::string& row) {
    if (menuOpen) vyaddons::openAt.store(GetTickCount64());
    AdTick();
    HkLoad();
    const std::uint64_t now = GetTickCount64();
    AllOffTick();
    KnownTick(now);
    VgTick(now);
    if (HkCapturing()) { HkCaptureTick(now); return 0; }
    const bool quiet = busy || !mny::GameFocused();
    const int pad = HkPadNow();
    std::vector<const HkChord*> hit;
    std::vector<std::pair<const HkChord*, std::string>> binds;
    unsigned own = 0, ownHit = 0;
    for (HkBind& b : hk_) {
        const bool k = HkKeys(b), p = HkPads(b, pad);
        const bool go = !quiet && hkAll_ && b.on && ((k && !(menuOpen && HkPlain(b) && (b.key <= 2 || HkNav(b.key)))) || (p && !(menuOpen && (b.pad & HP_NAV))));
        if (go) hit.push_back(&b), binds.push_back({&b, b.id});
    }
    for (int i = 0; i < 6; ++i) {
        HkOwn& w = hkOwn_[i];
        const bool k = HkKeys(w), p = HkPads(w, pad);
        bool go = false;
        if (i == 0) { go = k && !HkPlain(w) && !quiet; if (p && !quiet) hit.push_back(&w); }
        else if (!w.on) go = false;
        else if (i >= 4) {
            go = menuOpen && mny::GameFocused() && ((k && !(HkPlain(w) && (HkNav(w.key) || w.key <= 2)) && !busy) || (p && !busy));
        } else go = !quiet && hkAll_ && ((k && !(menuOpen && HkPlain(w) && (HkNav(w.key) || w.key <= 2))) || (p && !(menuOpen && (w.pad & HP_NAV))));
        if (go) ownHit |= 1u << i, hit.push_back(&w);
    }
    const auto lone = [&](const HkChord* c) {
        return std::none_of(hit.begin(), hit.end(), [&](const HkChord* o) { return o != c && ((HkCovers(*o, *c) && !HkCovers(*c, *o)) || (c->pad && o->pad != c->pad && (o->pad & c->pad) == c->pad && o->padDown)); });
    };
    for (int i = 0; i < 6; ++i) if ((ownHit & 1u << i) && lone(&hkOwn_[i])) own |= 1u << i;
    if (!quiet && !menuOpen && pad) {
        const auto near_ = [&](const HkChord& c) { const int rest = c.pad & ~0xF; return (c.pad & 0xF) && rest && (pad & rest) == rest; };
        if (near_(hkOwn_[0]) || (hkAll_ && (std::any_of(hk_.begin(), hk_.end(), [&](const HkBind& b) { return b.on && near_(b); }) || std::any_of(hkOwn_ + 1, hkOwn_ + 4, [&](const HkOwn& w) { return w.on && near_(w); })))) hkPadAt_ = now, DpadOff();
    }
    if ((own & 0x30u) && row.empty()) flash_ = "THIS ROW ONLY OPENS A PAGE, PICK ONE INSIDE IT", flashUntil_ = now + 2500;
    else if (own & 0x10u) FavFlip(IsFav(row) ? row : PkFor(row));
    else if (own & 0x20u) HkAsk(HkOf(row) ? row : PkFor(row));
    std::vector<std::string> go;
    for (const auto& b : binds) if (lone(b.first)) go.push_back(b.second);
    for (const std::string& id : go) HkRun(id);
    return own;
}
void HkAddFill() {
    shvi::ui::Page& p = *lp_[LP_KEY].page;
    LpRow(LP_KEY, "Search something...", "Type a word (a feature, a place, a vehicle, a weapon), mark it with the arrows and press Enter: then press the key (or hold the keys or controller buttons) you want for it");
    if (QWords(lp_[LP_KEY].filter).empty()) {
        p.Button("Or press " + HkBoth(hkOwn_[5]) + " on any row in the menu", [] {}).Dim(true);
        return;
    }
    std::vector<std::pair<std::string, std::string>> hits;
    LpFeatures(LP_KEY, hits);
    for (const auto& h : hits) {
        const std::string id = PkFor(h.first);
        const HkBind* b = HkOf(id);
        p.Button(h.second + (b && (b->key || b->pad) ? "   = " + HkBoth(*b) : ""), [this, id] { HkAsk(id); }).Id(id);
    }
    if (hits.empty()) p.Button("Nothing is called that", [] {}).Dim(true);
}
    int adSeen_ = -1;
    std::map<std::wstring, std::unique_ptr<bool>> adOn_;
    void AdPage(shvi::ui::Menu& menu, shvi::ui::Page& to) {
        vyaddons::Watch();
        adSeen_ = vyaddons::changed.load();
        shvi::ui::Page& p = menu.AddPage("Addons");
        to.Submenu("Addons", p).Hint("Other mods next to VYNE: what is there, what runs, and a switch for each");
        std::vector<vyaddons::Entry> all;
        std::map<std::wstring, std::string> said;
        { std::lock_guard<std::mutex> l(vyaddons::mu); all = vyaddons::list, said = vyaddons::said; }
        static constexpr const char* kHead[] = {"VYNE addons", "Started with VYNE", "VISE", "VISE scripts", "Next to the game"};
        static constexpr const char* kBy[] = {"VYNE", "VYNE", "VISE", "VISE", "the program"};
        p.Button("Open the addons folder", [] {
            std::thread([] {
                const std::wstring d = vyaddons::Home() + L"\\addons";
                CreateDirectoryW(d.c_str(), nullptr);
                ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }).detach();
        }).Hint("Put .asi files in here and VYNE starts them with the game. Files made for VISE go in VISE's own folder");
        int head = -1;
        for (const vyaddons::Entry& e : all) {
            if (e.group != head) p.Section(kHead[head = e.group]);
            const auto it = said.find(e.path);
            std::string how = it != said.end() ? it->second : e.kind == 3 ? (e.on ? "Script, run by VISE" : "Off") : e.runs ? std::string("Running, started by ") + kBy[e.group] : e.on ? "Not running" : "Off";
            if (it == said.end() && !e.runs && e.on && e.kind == 2 && e.group != 2) how += ": made for VISE, it belongs in VISE's plugins folder";
            if (e.kind != 3 && e.runs != e.on) how += e.on ? ". Starts with the next start of the game" : ". Still running until the game is closed";
            how += ". " + e.file + " in " + e.where;
            if (e.self) { p.Button(e.name + "   (VYNE itself)", [] {}).Hint(how).Dim(true); continue; }
            auto& on = adOn_[e.path];
            if (!on) on = std::make_unique<bool>(false);
            *on = e.on;
            bool* sw = on.get();
            p.Toggle(e.name + (e.kind != 3 && e.runs != e.on ? "   (next start)" : ""), sw, [this, e, sw] {
                if (!vyaddons::Switch(e, *sw)) { *sw = !*sw, flash_ = "WINDOWS DID NOT LET THIS FILE BE RENAMED", flashUntil_ = GetTickCount64() + 4000; return; }
                Log("trainer: addon " + e.file + (*sw ? " switched on" : " switched off"));
                vyaddons::openAt.store(GetTickCount64());
                std::lock_guard<std::mutex> l(vyaddons::mu);
                for (vyaddons::Entry& x : vyaddons::list) if (x.path == e.path) x.on = *sw;
                vyaddons::changed.fetch_add(1);
            }).Hint(how).Id("addon." + e.file);
        }
        if (all.empty()) p.Button("None found", [] {}).Dim(true);
        ScPage(menu, p);
    }
    void AdTick() { if (adSeen_ >= 0 && adSeen_ != vyaddons::changed.load()) adSeen_ = vyaddons::changed.load(), MenuNow(); }
void HkPages(shvi::ui::Menu& menu, shvi::ui::Page& set) {
    HkLoad();
    shvi::ui::Page& hk = menu.AddPage("Hotkeys");
    set.Submenu("Hotkeys", hk).Hint("Put any feature, place, vehicle or button on a key, keys held together or controller buttons, change the menu's own keys, switch them on and off");
    hk.Toggle("Hotkeys", &hkAll_, [this] { HkSave(); }).Hint("Off = no hotkey does anything, only the key that opens the menu");
    shvi::ui::Page& add = menu.AddPage("Add a hotkey");
    lp_[LP_KEY].page = &add;
    LpFill(LP_KEY);
    hk.Submenu("Add a hotkey", add).Hint("Search it, press Enter on it, then press any key or hold 2 or more controller buttons");
    shvi::ui::Page& own = menu.AddPage("Keys of this menu");
    hk.Submenu("Keys of this menu", own).Hint("Open menu, quick bar, browser, favourite key, hotkey key");
    for (int i = 0; i < 6; ++i) {
        own.Section(hkOwn_[i].name);
        own.Button("Keyboard: " + HkName(hkOwn_[i]), [this, i] { HkAsk("@" + std::to_string(i)); }).Hint(std::string(hkOwn_[i].hint) + ". Enter, then press the new key or hold keys together");
        own.Button("Controller: " + (hkOwn_[i].pad ? HkPadName(hkOwn_[i].pad) : std::string("not set")), [this, i] { HkAsk("@" + std::to_string(i)); }).Hint(std::string(hkOwn_[i].hint) + ". Press it, then hold 2 or more buttons together and let go");
        if (i) own.Toggle("On", &hkOwn_[i].on, [this] { HkSave(); }).Hint(hkOwn_[i].name);
    }
    own.Section("All of them");
    own.Button("Reset Keys", [this] { for (HkOwn& w : hkOwn_) w.Reset(); HkSave(); MenuNow(); }).Hint("F4, F5, F6, F9, Insert and Home. Controller: RB + D-pad Up opens the menu");
    hk.Section("Your hotkeys");
    int n = 0;
    for (std::size_t i = 0; i < hk_.size(); ++i) {
        const std::string id = hk_[i].id;
        const std::string label = HkLabel(id);
        if (label.empty()) continue;
        ++n;
        shvi::ui::Page& p = menu.AddPage("Hotkey");
        hk.Submenu(HkBoth(hk_[i]) + "   -   " + label + (hk_[i].on ? "" : "   (off)"), p).Hint("Change the key, switch it off or remove it").Id(id);
        p.Section(label);
        p.Button("Keyboard: " + HkName(hk_[i]), [this, id] { HkAsk(id); }).Hint("Enter, then press the new key, or hold up to 3 keys together. Ctrl, Shift and Alt can be held with it");
        p.Button("Controller: " + (hk_[i].pad ? HkPadName(hk_[i].pad) : std::string("not set")), [this, id] { HkAsk(id); }).Hint("Press it, then hold 2 or more buttons together and let go");
        if (hk_[i].pad && hk_[i].key) p.Button("Take the controller buttons off", [this, id] { if (HkBind* b = HkOf(id)) b->pad = 0; HkSave(); MenuNow(); });
        p.Button(hk_[i].on ? "Switch this hotkey off" : "Switch this hotkey on", [this, id] { if (HkBind* b = HkOf(id)) b->on = !b->on; HkSave(); MenuNow(); });
        p.Button("Remove this hotkey", [this, id] { hk_.erase(std::remove_if(hk_.begin(), hk_.end(), [&](const HkBind& b) { return b.id == id; }), hk_.end()); HkSave(); MenuNow(); });
    }
    if (!n) hk.Button("None yet", [] {}).Dim(true);
    set.Button("Turn everything off", [this] { AllOff(); }).Hint("Switches off everything this menu has on and puts changed values back, so another menu can run next to it");
    if (!offWas_.empty()) set.Button("Turn it all back on", [this] { AllBack(); }).Hint("Switches on again what Turn everything off switched off");
}
struct OffJob { std::string id; bool on = false, value = false; double num = 0; };
std::vector<OffJob> offJobs_, offWas_;
std::size_t offAt_ = 0;
void AllOff() {
    offJobs_.clear(), offWas_.clear(), offAt_ = 0;
    svQueue_.clear();
    for (const Feature& f : features_) {
        if (f.blocked) continue;
        static constexpr const char* kHow[] = {"veh.spawninside", "veh.spawnclean", "my.keepweapons", "player.beast", "player.beastguns", "mny.zombierise", "mech.lamps", "sea.land", "sea.clear", "leo9.esphp", "leo.freezestudio"};
        if (std::any_of(std::begin(kHow), std::end(kHow), [&](const char* k) { return f.id == k; })) continue;
        if (f.kind == Kind::Toggle) { if (f.on) offJobs_.push_back({f.id}), offWas_.push_back({f.id, true}); continue; }
        if (f.id.rfind("time.", 0) == 0 ? f.id != "time.scale" && f.id != "time.dayspeed" : f.id.rfind("weather.", 0) == 0) continue;
        const auto it = svStart_.find(f.id);
        if (it != svStart_.end() && std::fabs(it->second - SvNum(f)) > 1e-4) offJobs_.push_back({f.id, false, true, it->second}), offWas_.push_back({f.id, false, true, SvNum(f)});
    }
    if (offJobs_.empty()) { flash_ = "NOTHING IS ON", flashUntil_ = GetTickCount64() + 2500; return; }
    Log("trainer: everything off: " + std::to_string(offJobs_.size()) + " things");
}
void AllBack() { offJobs_ = offWas_, offWas_.clear(), offAt_ = 0; }
void AllOffTick() {
    if (offJobs_.empty() || !Valid(ctx_.ped)) return;
    for (int n = 0; n < 2 && offAt_ < offJobs_.size(); ++n, ++offAt_) {
        const OffJob& j = offJobs_[offAt_];
        Feature* f = Find(j.id.c_str());
        if (!f) continue;
        if (f->kind == Kind::Toggle) { if (f->on == j.on) continue; f->on = j.on; }
        else if (f->kind == Kind::Float) f->f = static_cast<float>(j.num);
        else f->i = static_cast<int>(j.num);
        Activate(*f);
    }
    if (offAt_ < offJobs_.size()) return;
    flash_ = (offWas_.empty() ? "BACK ON: " : "OFF: ") + std::to_string(offJobs_.size()) + " THINGS", flashUntil_ = GetTickCount64() + 3500;
    offJobs_.clear();
    MenuNow();
}
std::uint64_t knownAt_ = 0, knownFrom_ = 0;
int knownGuns_ = -1;
bool knownSets_ = false;
void KnownTick(std::uint64_t now) {
    if (!Valid(ctx_.ped) || now < knownAt_) return;
    knownAt_ = now + 2000;
    if (!knownFrom_) knownFrom_ = now;
    int n = 0;
    unsigned long long size = 0;
    if (unsigned char* base = vicat::TitleBase(&size)) for (const auto& w : kWeapons) if (w.hash && vicat::WeaponKnown(base, w.hash)) ++n;
    if (n != knownGuns_) {
        if (knownGuns_ != -1 || n) Log("trainer: weapons: the game knows " + std::to_string(n) + " of the list");
        knownGuns_ = n;
        BuildWpick();
    }
    if (!knownSets_ && now > knownFrom_ + 20000) {
        knownSets_ = true;
        const std::string was = flash_; const auto until = flashUntil_;
        Feature* f = Find("leo13.scan");
        if (f && Usable(*f)) Activate(*f), flash_ = was, flashUntil_ = until;
    }
}
private:
