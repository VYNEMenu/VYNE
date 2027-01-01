bool On263(const char* id) const { const Feature* f = const_cast<Trainer*>(this)->Find(id); return f && f->on; }
bool Paused263() { static const bool can = exists_("_0x720E1FEEB8C2F549"); return can && (RawNative("_0x720E1FEEB8C2F549", {})[0] & 3); }
bool BusyScreen() { return exists_("IS_SCREEN_FADED_OUT") && A::IS_SCREEN_FADED_OUT(); }

std::vector<std::pair<std::uint32_t, std::uint32_t>> codeOurs_;
std::uint64_t codeAt_ = 0;
bool codeRead_ = false, codeSaid_ = false, codeTold_ = false;
std::unordered_map<std::uint32_t, int> codeTried_;
static std::string Home263() { const std::string r = SvRoot(); const std::size_t at = r.rfind("vyne\\saves"); return at == std::string::npos ? std::string() : r.substr(0, at); }
static std::string CodeFile() { return Home263() + "vyne\\codes.txt"; }
void CodeKeep() const { std::ofstream o(CodeFile(), std::ios::trunc); for (const auto& c : codeOurs_) o << std::hex << c.first << ' ' << c.second << '\n'; }
std::vector<std::uint32_t> CodeList() const {
    std::vector<std::uint32_t> out;
    const unsigned long long base = reinterpret_cast<unsigned long long>(mny::Base());
    std::uint32_t n = 0; unsigned long long t = 0;
    if (!base || !vicat::QuietRead(&n, base + 0xAB76A78u, 4) || !vicat::QuietRead(&t, base + 0xAB76A80u, 8) || !n || n > 256 || (n & (n - 1)) || !mny::Ok(t)) return out;
    std::vector<unsigned char> b(0x890);
    for (std::uint32_t i = 0; i < n; ++i) {
        if (!vicat::QuietRead(b.data(), t + i * 0x890ull, 0x890)) return {};
        for (int j = 0; j < 16; ++j) {
            if (b[static_cast<std::size_t>(j)] & 0x80) continue;
            const unsigned char* e = &b[0x10u + static_cast<std::size_t>(j) * 0x88u];
            std::uint32_t code = 0; std::int32_t count = 0, d[8] = {};
            std::memcpy(&code, e, 4), std::memcpy(&count, e + 0x78, 4), std::memcpy(d, e + 0x58, 32);
            if (!code || count < 3 || count > 8) return {};
            for (int k = 0; k < count; ++k) if (d[k] < 0 || d[k] > 9) return {};
            out.push_back(code);
        }
    }
    return out;
}
static Ref CodeWho(std::uint32_t who) { const std::uint64_t* r = RawNative("VI_GET_PERSISTENT_CHARACTER", {who}); return Ref{r[0], r[1]}; }
static void CodeSet(std::uint32_t code, const Ref& who, bool known, bool say = false) { RawNative("_0xE57D5A7C8314EA1C", {code, who.lo, who.hi, known ? 1ull : 0ull, say ? 1ull : 0ull, say ? 1ull : 0ull}); }
void CodeTick(std::uint64_t now) {
    if (now < codeAt_ || !Valid(ctx_.ped) || BusyScreen()) return;
    codeAt_ = now + 700;
    static const bool can = exists_("VI_GET_PERSISTENT_CHARACTER") && exists_("VI_GET_PLAYER_CHARACTER_HASH") && exists_("_0xE57D5A7C8314EA1C") && exists_("HAS_COLLISION_FOR_MODEL_LOADED");
    if (!can) return;
    if (!codeRead_) { codeRead_ = true; std::ifstream in(CodeFile()); for (std::uint32_t a, b; in >> std::hex >> a >> b;) codeOurs_.push_back({a, b}); }
    const std::uint32_t me = static_cast<std::uint32_t>(A::VI_GET_PLAYER_CHARACTER_HASH(A::GET_PLAYER_INDEX()));
    if (me != 0x072B3FF4u && me != 0xD058819Fu) return;
    const Ref who = CodeWho(me);
    if (!Valid(who)) return;
    int n = 0;
    if (On263("player.safecodes")) {
        const std::vector<std::uint32_t> all = CodeList();
        for (const std::uint32_t code : all) {
            if (RawNative("HAS_COLLISION_FOR_MODEL_LOADED", {code, ctx_.ped.lo, ctx_.ped.hi})[0] & 0xFF) continue;
            if (codeTried_[code] >= 3) continue;
            ++codeTried_[code];
            CodeSet(code, who, true, !codeTold_), codeTold_ = true, ++n;
            if (std::find(codeOurs_.begin(), codeOurs_.end(), std::make_pair(me, code)) == codeOurs_.end()) codeOurs_.push_back({me, code});
            if (n >= 8) break;
        }
        if (all.empty() && !codeSaid_) codeSaid_ = true, Log("trainer: safe codes: the game's list of codes was not found");
        if (!n) codeAt_ = now + 5000;
    } else {
        for (std::size_t i = codeOurs_.size(); i-- > 0 && n < 8;) if (codeOurs_[i].first == me) CodeSet(codeOurs_[i].second, who, false), codeOurs_.erase(codeOurs_.begin() + static_cast<std::ptrdiff_t>(i)), ++n;
        if (!n) codeAt_ = now + 3000;
    }
    if (n) CodeKeep(), Log("trainer: safe codes: " + std::to_string(n) + (On263("player.safecodes") ? " made known" : " forgotten again"));
}

struct MarkSpot { std::uint32_t blip = 0; int kind = 9; float d2 = 0; Vec3 at{}; bool race = false, hasTo = false; Vec3 to{}; };
static int MarkRank(int kind) { return kind == 0 ? 0 : kind == 3 ? 1 : kind == 1 ? 2 : kind == 2 || kind == 4 ? 3 : 9; }
static constexpr std::uint32_t kRaceNext = 0x7343EB17u, kRaceAfter = 0x25C1C0DDu, kRaceMod = 0x826769ACu, kMarkHidden = 0xB946AEF0u;
static constexpr std::uint32_t kRaceNow = 0x2061C098u, kRaceThen = 0x23D3CF94u, kRaceEnd = 0xEF260B80u;
std::vector<std::uint32_t> mkBeen_;
std::uint64_t mkBeenAt_ = 0;
bool MarkFind(MarkSpot* out, bool starts) {
    static const bool can = exists_("GET_BLIP_COORDS");
    const unsigned long long base = reinterpret_cast<unsigned long long>(mny::Base());
    unsigned long long pool = 0, gens = 0;
    struct { unsigned long long data; std::uint32_t stride, count; } h{};
    std::uint32_t mask = 0;
    if (!can || !base || !vicat::QuietRead(&pool, base + 0x7BC6828u, 8) || !mny::Ok(pool) || !vicat::QuietRead(&h, pool, 16) || !vicat::QuietRead(&gens, pool + 0x28, 8) || !vicat::QuietRead(&mask, pool + 0x30, 4) ||
        !mny::Ok(h.data) || !mny::Ok(gens) || h.stride != 336 || !h.count || h.count > 8192) return false;
    std::vector<std::uint32_t> gen(h.count);
    if (!vicat::QuietRead(gen.data(), gens, gen.size() * 4)) return false;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    MarkSpot best, next;
    MarkSpot now, then;
    MarkSpot later;
    int raceMarks = 0;
    for (std::uint32_t i = 0; i < h.count; ++i) {
        if (mask & ~gen[i]) continue;
        std::uint32_t style = 0;
        if (!vicat::QuietRead(&style, h.data + static_cast<unsigned long long>(i) * h.stride + 0x88, 4)) continue;
        const auto* m = std::lower_bound(std::begin(streetdata::kMarks), std::end(streetdata::kMarks), style, [](const streetdata::Mark& a, std::uint32_t s) { return a.style < s; });
        if (m == std::end(streetdata::kMarks) || m->style != style || (MarkRank(m->kind) == 3 && !starts)) continue;
        struct { std::uint32_t cap, n; unsigned long long at; } mods{};
        std::uint32_t mod[16]{};
        bool hidden = false, race = false;
        if (vicat::QuietRead(&mods, h.data + static_cast<unsigned long long>(i) * h.stride + 0x40, 16) && mods.n && mods.n <= 64 && mny::Ok(mods.at) && vicat::QuietRead(mod, mods.at, (std::min)(mods.n, 16u) * 4))
            for (const std::uint32_t x : mod) hidden |= x == kMarkHidden, race |= x == kRaceMod;
        const bool after = race && (style == kRaceThen || style == kRaceEnd);
        race = race && (style == kRaceNext || style == kRaceAfter);
        const std::uint32_t blip = (i << 8) | ((gen[i] >> 24) & 0x7Fu);
        raceMarks += race;
        if (hidden || m->kind == 5) continue;
        Vec3 p = A::GET_BLIP_COORDS(static_cast<int>(blip));
        float own[3]{};
        if (p.x == 0.0f && p.y == 0.0f && vicat::QuietRead(own, h.data + static_cast<unsigned long long>(i) * h.stride + 0xD0, 12)) p = V(own[0], own[1], own[2]);
        if (!std::isfinite(p.x + p.y + p.z) || (p.x == 0.0f && p.y == 0.0f) || std::fabs(p.x) > 30000.0f || std::fabs(p.y) > 30000.0f) continue;
        const float d2 = Dist2(p, me);
        if (race && style == kRaceAfter && d2 < later.d2 + (later.kind == 9 ? 1e30f : 0.0f)) later = {blip, m->kind, d2, p};
        if (race && style == kRaceNext && d2 < next.d2 + (next.kind == 9 ? 1e30f : 0.0f)) next = {blip, m->kind, d2, p};
        if (after && d2 < then.d2 + (then.kind == 9 ? 1e30f : 0.0f)) then = {blip, m->kind, d2, p};
        if (style == kRaceNow && d2 < now.d2 + (now.kind == 9 ? 1e30f : 0.0f)) now = {blip, m->kind, d2, p};
        const int rank = MarkRank(m->kind), top = MarkRank(best.kind);
        if (rank == 3 && std::find(mkBeen_.begin(), mkBeen_.end(), blip) != mkBeen_.end()) continue;
        if (rank < top || (rank == top && d2 < best.d2)) best = {blip, m->kind, d2, p};
    }
    if (next.kind == 9) next = later, later = MarkSpot{};
    if (raceMarks > 1 && next.kind < 9) best = next, best.race = true, best.hasTo = later.kind < 9, best.to = later.at;
    if (then.kind < 9 && now.kind < 9) best = now, best.race = best.hasTo = true, best.to = then.at;
    else if (then.kind < 9) best = then;
    else if (now.kind < 9 && best.blip == now.blip) best.race = true;
    *out = best;
    return best.kind < 9;
}
struct { int stage = 0, tries = 0; std::uint64_t at = 0, end = 0, look = 0; Vec3 gate{}, dir{}; } gate_;
Vec3 rcCur_{}, rcPrev_{};
std::uint64_t rcAt_ = 0, rcUntil_ = 0;
void RaceSeen(const MarkSpot& m) {
    if (!m.race || Dist2(m.at, rcCur_) < 9.0f) return;
    rcPrev_ = rcCur_, rcCur_ = m.at;
}
static bool FlatDir(const Vec3& a, const Vec3& b, Vec3* out) {
    const float x = b.x - a.x, y = b.y - a.y, n = std::sqrt(x * x + y * y);
    if (!(n > 3.0f) || n > 5000.0f) return false;
    *out = V(x / n, y / n, 0);
    return true;
}
bool GateCounted() {
    MarkSpot m;
    return !MarkFind(&m, false) || !m.race || Dist2(m.at, gate_.gate) > 9.0f;
}
void GateStart(const MarkSpot& m) {
    gate_ = {};
    RaceSeen(m);
    rcUntil_ = GetTickCount64() + 600000;
    const bool known = rcPrev_.x != 0.0f || rcPrev_.y != 0.0f;
    Vec3 in{}, go{};
    const bool hasIn = FlatDir(known ? rcPrev_ : A::GET_ENTITY_COORDS(ctx_.ped, true), m.at, &in), hasGo = m.hasTo && FlatDir(m.at, m.to, &go);
    if (!hasIn && !hasGo) return;
    Vec3 d = hasGo ? go : in;
    if (hasIn && hasGo && known && in.x * go.x + in.y * go.y > -0.3f) {
        const float x = in.x + go.x, y = in.y + go.y, n = std::sqrt(x * x + y * y);
        if (n > 0.1f) d = V(x / n, y / n, 0);
    }
    gate_.stage = 1, gate_.gate = m.at, gate_.dir = d, gate_.end = GetTickCount64() + 30000;
}
float GateHeading() const { const float h = std::atan2(-gate_.dir.x, gate_.dir.y); return h < 0 ? h + 6.2831853f : h; }
void GateFace(const Ref& who) { A::SET_ENTITY_HEADING(who, GateHeading()); }
void GateTick(std::uint64_t now) {
    if (now < rcUntil_ && now > rcAt_ && !gate_.stage) { rcAt_ = now + 500; MarkSpot m; if (MarkFind(&m, false)) RaceSeen(m); }
    if (!gate_.stage || now < gate_.at) return;
    const auto done = [&](const char* how) {
        char b[160];
        std::snprintf(b, sizeof(b), "trainer: race checkpoint (%.0f, %.0f): %s, tries %d", gate_.gate.x, gate_.gate.y, how, gate_.tries);
        Log(b);
        gate_.stage = 0;
    };
    if (now > gate_.end || !Valid(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped)) { done("given up"); return; }
    if (stp_.phase == 1 || stp_.phase == 2) return;
    const bool car = ctx_.inVehicle && Valid(ctx_.veh);
    const Ref who = car ? ctx_.veh : ctx_.ped;
    const Vec3 d = gate_.dir;
    if (gate_.stage == 1) {
        GateFace(who);
        gate_.stage = 2, gate_.at = now + 500;
        return;
    }
    if (gate_.stage == 2) {
        if (GateCounted()) { done("counted"); return; }
        if (gate_.tries >= 3) { done("NOT counted"); return; }
        ++gate_.tries;
        const float back = car ? 14.0f : 7.0f;
        Vec3 p = V(gate_.gate.x - d.x * back, gate_.gate.y - d.y * back, gate_.gate.z + 0.5f);
        float g[4] = {}, n[4] = {};
        const bool ground = A::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(V(p.x, p.y, gate_.gate.z + 4.0f), reinterpret_cast<std::uint64_t>(g), reinterpret_cast<std::uint64_t>(n)) && std::fabs(g[0] - gate_.gate.z) < 6.0f;
        if (ground) p.z = g[0] + 1.0f;
        A::SET_ENTITY_COORDS(who, p, false, false, false, false, -1.0f);
        GateFace(who);
        if (car && ground) A::SET_VEHICLE_ON_GROUND_PROPERLY(who, true, 0, false);
        gate_.stage = 3, gate_.at = now + 200, gate_.look = now + 3200;
        return;
    }
    const Vec3 me = A::GET_ENTITY_COORDS(who, true);
    const float along = (me.x - gate_.gate.x) * d.x + (me.y - gate_.gate.y) * d.y;
    if (GateCounted()) { done("counted on the way through"); return; }
    if (!car) { MoveTo(ctx_, V(gate_.gate.x, gate_.gate.y, gate_.gate.z + 1.0f)); GateFace(who); gate_.stage = 2, gate_.at = now + 900; return; }
    if (along > 10.0f || now > gate_.look) { gate_.stage = 2, gate_.at = now + 300; return; }
    A::SET_VEHICLE_FORWARD_SPEED(who, 12.0f, false);
    gate_.at = now + 100;
}
void MarkGo(const MarkSpot& m) {
    if (m.race) GateStart(m); else gate_.stage = 0;
    StartSafeTeleport(ctx_, m.kind == 2 ? "mission start" : m.kind == 4 ? "race start" : m.kind == 3 ? "race finish" : "mission marker", m.at, gate_.stage ? GateHeading() : -1.0f);
    if (m.at.z != 0.0f) stp_.exact = true, stp_.snap = true;
}
MarkSpot mkSeen_, mkDone_;
std::uint64_t mkAt_ = 0, mkSince_ = 0, wpSince_ = 0;
Vec3 wpSeen_{}, wpDone_{};
bool wpWas_ = false, wpFirst_ = true, mkFirst_ = true;
void MarkTick(std::uint64_t now) {
    if (now < mkAt_ || !Valid(ctx_.ped)) return;
    mkAt_ = now + 250;
    const bool busy = stp_.phase != 0 || gate_.stage || A::IS_ENTITY_DEAD(ctx_.ped) || BusyScreen();
    if (!On263("tp.automarker")) mkFirst_ = true, mkSeen_ = MarkSpot{};
    else {
        MarkSpot m;
        if (!MarkFind(&m, false)) mkSeen_ = MarkSpot{}, mkFirst_ = false;
        else if (mkFirst_) mkFirst_ = false, mkDone_ = m;
        else if (m.blip != mkSeen_.blip || Dist2(m.at, mkSeen_.at) > 9.0f) mkSeen_ = m, mkSince_ = now;
        else if (!busy && now > mkSince_ + 1000 && (m.blip != mkDone_.blip || Dist2(m.at, mkDone_.at) > 225.0f)) {
            const bool near = Dist2(m.at, mkDone_.at) < 225.0f;
            mkDone_ = m;
            if (!near && m.d2 > 25.0f * 25.0f) MarkGo(m);
        }
    }
    static const bool wp = exists_("IS_WAYPOINT_ACTIVE") && exists_("_GET_WAYPOINT_COORDS");
    if (!wp || !On263("tp.autowaypoint")) { wpFirst_ = true, wpWas_ = false; return; }
    if (!A::IS_WAYPOINT_ACTIVE()) { wpWas_ = false, wpFirst_ = false, wpDone_ = V(0, 0, 0); return; }
    const Vec3 w = A::_GET_WAYPOINT_COORDS();
    if (wpFirst_) { wpFirst_ = false, wpWas_ = true, wpSeen_ = wpDone_ = w; return; }
    const auto flat = [](const Vec3& a, const Vec3& b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); };
    if (!wpWas_ || flat(w, wpSeen_) > 25.0f) wpWas_ = true, wpSeen_ = w, wpSince_ = now;
    else if (!busy && now > wpSince_ + 900 && flat(w, wpDone_) > 25.0f && !Paused263()) {
        wpDone_ = w;
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.Target(), true);
        if (flat(w, me) > 25.0f * 25.0f) StartSafeTeleport(ctx_, "waypoint", V(w.x, w.y, w.z != 0.0f ? w.z : me.z));
    }
}

int teCat_ = 0;
std::size_t teCount_ = 0;
void TeleRow(shvi::ui::Page& p, const char* list, const char* go, int i, const std::string& name, const std::string& cat) {
    p.Button(name, [this, list, go, i] {
        Feature* l = Find(list); Feature* g = Find(go);
        if (!l || !g) return;
        l->i = i;
        Activate(*g);
    }).Id(PkPick(list, i >= 0 && Find(list) && i < static_cast<int>(Find(list)->options.size()) ? Find(list)->options[static_cast<std::size_t>(i)] : name)).Hint("Enter: go there. The area is loaded first");
    if (!cat.empty()) p.Tag(cat, kTagCount);
}
void TeleFill() {
    shvi::ui::Page& p = *lp_[LP_TELE].page;
    LpRow(LP_TELE, "Search every place...", "The list below follows what you type. Enter takes you to the marked one, Esc stops typing");
    static std::vector<std::string> cats;
    if (cats.empty()) {
        cats = {"All", "World landmarks"};
        for (const auto& e : menyoo_names::kPlaces) if (std::find(cats.begin(), cats.end(), e.cat) == cats.end()) cats.push_back(e.cat);
        cats.push_back("Fun"), cats.push_back("Saved locations");
    }
    if (leo10Locs_.empty()) Leo10Load();
    const std::string s = lp_[LP_TELE].filter;
    const std::vector<std::string> words = QWords(s);
    struct Row { const char* list; const char* go; int i; std::string name, cat; int score; };
    std::vector<Row> rows;
    const std::string want = words.empty() ? cats[static_cast<std::size_t>(std::clamp(teCat_, 0, static_cast<int>(cats.size()) - 1))] : "All";
    const auto add = [&](const char* list, const char* go, int i, const std::string& name, const std::string& cat) {
        if (want != "All" && want != cat) return;
        const int n = words.empty() ? 1 : QScore(Lower(name + " " + cat), Lower(s), words);
        if (n > 0) rows.push_back({list, go, i, name, cat, n});
    };
    for (std::size_t i = 0; i < landmarks_.size(); ++i) add("tp.landmark", "tp.landmarkgo", static_cast<int>(i), landmarks_[i].name, "World landmarks");
    int k = 0;
    for (const auto& e : menyoo_names::kPlaces) add("my.place", "my.place", k++, e.name, e.cat);
    for (std::size_t i = 0; i < leo10Locs_.size(); ++i) add("leo10.loc", "leo10.locgo", static_cast<int>(i), leo10Locs_[i].name, "Saved locations");
    if (words.empty()) {
        p.category = &teCat_;
        p.Choice("Category", &teCat_, cats, [this] { lp_[LP_TELE].refill = true, lp_[LP_TELE].to = hkMenu_ && hkMenu_->Cursor() > 1 ? 3 : 1; }).Hint("Left and Right: which places the list below shows. They work from every row of the list");
        p.Section(want == "All" ? "Every place" : want);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.score > b.score; });
    const int least = rows.empty() || words.empty() ? 0 : QCut(rows[0].score);
    for (const Row& r : rows) if (r.score >= least) TeleRow(p, r.list, r.go, r.i, r.name, want == "All" ? r.cat : std::string());
    const auto extra = [&](std::initializer_list<const char*> ids) { for (const char* id : ids) if (Feature* f = Find(id)) FeatureRow(p, *f); };
    if (words.empty() && (want == "Fun" || want == "All")) { if (want == "All") p.Section("Fun"); extra({"leo.tpveh", "leo.tpup", "leo.space"}); }
    if (words.empty() && want == "World landmarks") p.Section("Your own"), extra({"tp.landmarkadd", "tp.landmarkwaypoint", "tp.landmarkreload"});
    if (words.empty() && want == "Saved locations") { if (rows.empty()) p.Button("Nothing saved yet", [] {}).Dim(true); extra({"leo10.locsave"}); }
    if (!words.empty() && rows.empty()) p.Button("No place is called that", [] {}).Dim(true);
}

public:
struct StreetCard { std::string street, under; float show = 0; int place = 0; };
const StreetCard& Street() const { return st_; }
private:
StreetCard st_;
std::string stNext_[2];
std::uint64_t stAt263_ = 0, stFade_ = 0;
static std::string StreetText(std::uint32_t h) {
    const auto* s = std::lower_bound(std::begin(streetdata::kStreets), std::end(streetdata::kStreets), h, [](const streetdata::Street& a, std::uint32_t v) { return a.hash < v; });
    return s != std::end(streetdata::kStreets) && s->hash == h ? s->name : "";
}
void StreetTick(std::uint64_t now) {
    static const bool can = exists_("GET_STREET_NAME_AT_COORD");
    const float dt = std::min(0.1f, static_cast<float>(now - stFade_) / 1000.0f);
    stFade_ = now;
    bool on = can && On263("world.streets") && Valid(ctx_.ped) && !BusyScreen() && !On263("leo.hidehud") && !fc_.on && !Paused263();
    if (const Feature* p = Find("world.streetpos")) st_.place = p->i;
    if (on && now >= stAt263_) {
        stAt263_ = now + 250;
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
        alignas(16) std::uint32_t a[4] = {}, b[4] = {};
        A::GET_STREET_NAME_AT_COORD(me, reinterpret_cast<std::uint64_t>(&a[0]), reinterpret_cast<std::uint64_t>(&b[0]));
        if (StreetText(a[0]).empty() && !StreetText(b[0]).empty()) a[0] = b[0], b[0] = 0;
        const std::string s = StreetText(a[0]), x = StreetText(b[0]);
        static std::vector<std::uint32_t> told;
        if (a[0] && s.empty() && told.size() < 12 && std::find(told.begin(), told.end(), a[0]) == told.end()) { told.push_back(a[0]); char t[90]; std::snprintf(t, sizeof(t), "trainer: street names: %08X has no name in the list", a[0]); Log(t); }
        std::string where;
        for (const auto& ar : streetdata::kAreas) if (me.x >= ar.x0 && me.x <= ar.x1 && me.y >= ar.y0 && me.y <= ar.y1) { where = ar.name; break; }
        stNext_[0] = !s.empty() ? s : where, stNext_[1] = s.empty() ? std::string() : x.empty() || x == s ? where : where.empty() ? x : x + "   |   " + where;
    }
    const bool same = stNext_[0] == st_.street && stNext_[1] == st_.under;
    if (!on || !same || st_.street.empty()) {
        st_.show = std::max(0.0f, st_.show - dt * 6.0f);
        if (st_.show <= 0.0f && on) st_.street = stNext_[0], st_.under = stNext_[1];
    } else st_.show = std::min(1.0f, st_.show + dt * 5.0f);
}

struct OhSeen { Ref r{}; int hp = 0; };
std::vector<OhSeen> ohNear_;
std::uint64_t ohNext_ = 0, ohUntil_ = 0, pbSafe_ = 0;
int ohSaid_ = 0;
bool OhMay(const Ref& r) { return Valid(r) && !Same(r, ctx_.ped) && A::DOES_ENTITY_EXIST(r) && A::IS_ENTITY_A_PED(r) && !A::IS_ENTITY_DEAD(r) && !IsGuard(r); }
void OhKill(const Ref& r, const char* how) {
    if (!OhMay(r)) return;
    A::SET_ENTITY_HEALTH(r, 0, ctx_.ped, false, false);
    if (ohSaid_ < 20) ++ohSaid_, Log(std::string("trainer: one-hit kill: ") + how);
}
void PunchExtra(const Ref& r) {
    if (FeatOnId("mny.onehit") && A::IS_ENTITY_A_PED(r)) OhKill(r, "a blow");
    if (!FeatOnId("mny.explmelee")) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true), fw = A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped);
    Vec3 at = A::GET_ENTITY_COORDS(r, false);
    if (!A::IS_ENTITY_A_PED(r) || Dist2(at, me) > 9.0f) at = V(me.x + fw.x * 1.4f, me.y + fw.y * 1.4f, me.z + 0.2f);
    if (!pbSafe_) InvSet(ctx_.ped, true), mny::RagdollAllowed(mny::Ptr(ctx_.ped), false);
    pbSafe_ = GetTickCount64() + 1200;
    A::ADD_OWNED_EXPLOSION(ctx_.ped, at, 0, 1.0f, true, false, 0.25f);
}
void HitTick(Ctx& c, std::uint64_t now) {
    const bool one = FeatOnId("mny.onehit"), boom = FeatOnId("mny.explmelee");
    Feature* super = Find("mny.superpunch");
    if (super) { const bool was = super->on; super->on = was || one || boom; PunchTick(c, *super); super->on = was; }
    if (pbSafe_ && now > pbSafe_) {
        pbSafe_ = 0;
        if (Valid(c.ped)) { if (!On263("player.god")) InvSet(c.ped, false); if (!On263("player.noragdoll") && !On263("mny.nohitreact")) mny::RagdollAllowed(mny::Ptr(c.ped), true); }
    }
    if (!one || !Valid(c.ped)) { ohNear_.clear(); return; }
    static const bool can = exists_("IS_PED_SHOOTING") && exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("SET_ENTITY_HEALTH");
    if (!can) return;
    if (A::IS_PED_SHOOTING(c.ped)) {
        ohUntil_ = now + 2500;
        const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir();
        const Vec3 me = A::GET_ENTITY_COORDS(c.ped, true);
        const float past = std::max(0.0f, (me.x - cam.x) * d.x + (me.y - cam.y) * d.y + (me.z - cam.z) * d.z);
        Ref what{};
        if (PunchInWay(Add(cam, Mul(d, past)), Add(cam, Mul(d, 1000.0f)), &what) && A::IS_ENTITY_A_PED(what)) OhKill(what, "a shot");
    }
    if (pu_.until) ohUntil_ = std::max(ohUntil_, now + 800);
    if (now > ohUntil_) { ohNear_.clear(); return; }
    if (now < ohNext_) return;
    ohNext_ = now + 120;
    std::vector<OhSeen> next;
    for (const Ref& r : Nearby(c, SHVI_ENTITY_PED, 120.0f, true, 64)) {
        if (A::IS_ENTITY_DEAD(r)) continue;
        const int hp = static_cast<int>(A::GET_ENTITY_HEALTH(r));
        const auto o = std::find_if(ohNear_.begin(), ohNear_.end(), [&](const OhSeen& s) { return Same(s.r, r); });
        if (o != ohNear_.end() && hp < o->hp && A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(r, c.ped, true, true)) { OhKill(r, "hurt by you"); continue; }
        next.push_back({r, hp});
    }
    ohNear_.swap(next);
}
void Undo263Tick() {
    const std::uint64_t now = GetTickCount64();
    if (const std::size_t n = landmarks_.size() + leo10Locs_.size() * 1000; n != teCount_) teCount_ = n, lp_[LP_TELE].refill = true;
    CodeTick(now), MarkTick(now), GateTick(now), StreetTick(now), HitTick(ctx_, now);
}
void Undo263Reg() {
    using C = Category;
    Toggle(C::Player, "player.safecodes", "Always know safe codes", {"VI_GET_PERSISTENT_CHARACTER"}, Hold::None, [this](Ctx&, Feature& f) { codeAt_ = 0, codeTried_.clear(); if (f.on) codeTold_ = false; });
    Action(C::Teleport, "tp.marker", "Teleport to mission or race marker", {"GET_BLIP_COORDS", "START_PLAYER_TELEPORT"}, [this](Ctx&, Feature&) {
        MarkSpot m;
        const std::uint64_t now = GetTickCount64();
        if (now > mkBeenAt_ + 120000) mkBeen_.clear();
        if (!MarkFind(&m, true) && !mkBeen_.empty()) mkBeen_.clear(), m = MarkSpot{}, MarkFind(&m, true);
        if (MarkRank(m.kind) == 3) mkBeen_.push_back(m.blip), mkBeenAt_ = now;
        if (m.kind == 9) { flash_ = "THERE IS NO MISSION OR RACE MARKER ON THE MAP", flashUntil_ = GetTickCount64() + 3000, Log("trainer: marker teleport: no marker found"); return; }
        mkDone_ = m;
        MarkGo(m);
    });
    Toggle(C::Teleport, "tp.automarker", "Auto teleport to mission or race marker", {"GET_BLIP_COORDS", "START_PLAYER_TELEPORT"}, Hold::None, [](Ctx&, Feature&) {});
    Toggle(C::Teleport, "tp.autowaypoint", "Auto teleport to waypoint", {"IS_WAYPOINT_ACTIVE", "START_PLAYER_TELEPORT"}, Hold::None, [](Ctx&, Feature&) {});
    Action(C::Teleport, "tp.search", "Search every place", {}, [this](Ctx&, Feature&) { flash_ = "TELEPORT > TELEPORTS HAS THE LIST", flashUntil_ = GetTickCount64() + 2500; });
    Toggle(C::World, "world.streets", "Show the street you are on", {"GET_STREET_NAME_AT_COORD"}, Hold::None, [this](Ctx&, Feature&) { stAt263_ = 0; });
    ChoiceList(C::World, "world.streetpos", "Where on the screen", {}, {"Bottom middle", "Top middle", "Above the map"}, [](Ctx&, Feature&) {});
}
