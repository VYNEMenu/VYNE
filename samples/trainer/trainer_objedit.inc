struct ObjEdit {
    Ref look{}, held{}, before{};
    bool fresh = false, air = false;
    Vec3 rot{}, wasRot{}, wasAt{}, aim{}, n{};
    float far = 6.0f, lift = 0.0f;
    ModelKey want = 0, last = 0, dims = 0;
    bool keepRot = false, hands = false;
    std::uint64_t end = 0, lookAt = 0;
    unsigned keys = 0, pad = 0xFFFFu;
    Vec3 mn{}, mx{};
    bool aimed = false;
    std::string said;
};
ObjEdit oe_;
std::vector<Ref> oeMine_;
bool OeWanted() { const Feature* f = Find("obj.editor"); return f && f->on; }
bool OeOn() { return fc_.on && OeWanted(); }
bool OeHolding() { return OeOn() && Valid(oe_.held); }
bool OeLeft(const Ref& r) { return Valid(r) && A::DOES_ENTITY_EXIST(r); }
std::map<ModelKey, const char*> oeNames_;
std::string OeName(ModelKey m) {
    auto& all = oeNames_;
    if (all.empty()) EnsurePedNames();
    if (all.empty() && hashNs_ >= 0) for (const auto& q : kPropsAll) all.emplace(PedKey(q.name), q.name);
    const auto it = all.find(m);
    return it == all.end() ? std::string("OBJECT") : SvUp(it->second);
}
Vec3 OeDir() { const float cp = std::cos(fc_.rot.x); return V(-std::sin(fc_.rot.z) * cp, std::cos(fc_.rot.z) * cp, std::sin(fc_.rot.x)); }
void OeAim(const Ref& skip) {
    const Vec3 d = OeDir();
    Ref what{};
    Vec3 at{}, n{};
    oe_.aimed = FtLook(fc_.pos, Add(fc_.pos, Mul(d, 150.0f)), skip, &at, &n, &what);
    if (oe_.aimed) oe_.aim = at, oe_.n = n; else oe_.aim = Add(fc_.pos, Mul(d, oe_.far)), oe_.n = V(0, 0, 1);
    if (!Valid(oe_.held)) oe_.look = oe_.aimed && Valid(what) && A::IS_ENTITY_AN_OBJECT(what) ? what : Ref{};
}
bool OeAxes(const Ref& r, Vec3* at, Vec3 ax[3]) {
    *at = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(0, 0, 0));
    for (int a = 0; a < 3; ++a) ax[a] = Mul(W8Sub(A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(a == 0 ? 8.0f : 0.0f, a == 1 ? 8.0f : 0.0f, a == 2 ? 8.0f : 0.0f)), *at), 0.125f);
    return std::isfinite(at->x + ax[0].x + ax[1].y + ax[2].z);
}
void OeDims(ModelKey m) {
    if (oe_.dims == m) return;
    oe_.dims = m, oe_.mn = V(-0.25f, -0.25f, -0.25f), oe_.mx = V(0.25f, 0.25f, 0.25f);
    Vec3 a{}, b{};
    ModelDims(m, &a, &b);
    if (std::isfinite(a.x + a.y + a.z + b.x + b.y + b.z) && b.x > a.x && b.y > a.y && b.z > a.z && b.x - a.x < 400.0f && b.y - a.y < 400.0f && b.z - a.z < 400.0f) oe_.mn = a, oe_.mx = b;
}
Vec3 OeCorner(const Vec3 ax[3], int i) const { return Add(Add(Mul(ax[0], i & 1 ? oe_.mx.x : oe_.mn.x), Mul(ax[1], i & 2 ? oe_.mx.y : oe_.mn.y)), Mul(ax[2], i & 4 ? oe_.mx.z : oe_.mn.z)); }
void OePlace() {
    OeDims(ModelOf(oe_.held));
    A::SET_ENTITY_ROTATION(oe_.held, oe_.rot, 2, true);
    Vec3 at{}, ax[3];
    if (!OeAxes(oe_.held, &at, ax)) return;
    const Vec3 mid = Add(Add(Mul(ax[0], (oe_.mn.x + oe_.mx.x) * 0.5f), Mul(ax[1], (oe_.mn.y + oe_.mx.y) * 0.5f)), Mul(ax[2], (oe_.mn.z + oe_.mx.z) * 0.5f));
    Vec3 to;
    if (oe_.air || !oe_.aimed) to = W8Sub(Add(fc_.pos, Mul(OeDir(), oe_.far)), mid);
    else {
        float out = -1e9f;
        for (int i = 0; i < 8; ++i) out = std::max(out, -W8Dot(OeCorner(ax, i), oe_.n));
        to = Add(W8Sub(oe_.aim, W8Sub(mid, Mul(oe_.n, W8Dot(mid, oe_.n)))), Mul(oe_.n, out));
    }
    to.z += oe_.lift;
    if (std::isfinite(to.x + to.y + to.z)) A::SET_ENTITY_COORDS_NO_OFFSET(oe_.held, to, false, false, false, -1.0f);
}
void OeTake(const Ref& r, bool fresh) {
    if (!OeLeft(r)) return;
    A::SET_ENTITY_AS_MISSION_ENTITY(r, true, true);
    oe_.held = grab_ = r, oe_.fresh = fresh, oe_.lift = 0.0f, oe_.last = ModelOf(r);
    oe_.wasAt = A::GET_ENTITY_COORDS(r, false), oe_.wasRot = A::GET_ENTITY_ROTATION(r, 2);
    if (!oe_.keepRot) oe_.rot = fresh ? V(0, 0, FcWrap(fc_.rot.z + 3.14159265f)) : oe_.wasRot;
    oe_.keepRot = false;
    OeDims(oe_.last);
    const float size = std::max({oe_.mx.x - oe_.mn.x, oe_.mx.y - oe_.mn.y, oe_.mx.z - oe_.mn.z});
    oe_.far = std::clamp(fresh ? size + 3.0f : std::sqrt(Dist2(oe_.wasAt, fc_.pos)), 1.0f, 150.0f);
    FrzSet(r, true);
    A::SET_ENTITY_COLLISION(r, false, true, false);
}
void OePut() {
    if (OeLeft(oe_.held)) {
        const Feature* loose = Find("obj.loose"); const Feature* ghost = Find("obj.solid");
        A::SET_ENTITY_COLLISION(oe_.held, !(ghost && ghost->on), true, false);
        if (loose && loose->on) {
            FrzSet(oe_.held, false);
            if (exists_("SET_ENTITY_DYNAMIC")) A::SET_ENTITY_DYNAMIC(oe_.held, true);
            if (exists_("ACTIVATE_PHYSICS")) A::ACTIVATE_PHYSICS(oe_.held);
        }
    }
    oe_.held = Ref{}, oe_.fresh = false, oe_.lift = 0.0f;
}
void OeRemove(Ref r) {
    if (!OeLeft(r)) return;
    if (Same(r, oe_.held)) oe_.held = Ref{}, oe_.fresh = false;
    if (Same(r, grab_)) grab_ = Ref{};
    if (Same(r, oe_.look)) oe_.look = Ref{};
    std::erase_if(oeMine_, [&](const Ref& m) { return Same(m, r); });
    A::SET_ENTITY_AS_MISSION_ENTITY(r, true, true);
    A::DELETE_OBJECT(shvi_p2u(&r));
}
void OeBack() {
    const Ref r = oe_.held;
    if (oe_.fresh) { OeRemove(r); return; }
    if (OeLeft(r)) A::SET_ENTITY_ROTATION(r, oe_.wasRot, 2, true), A::SET_ENTITY_COORDS_NO_OFFSET(r, oe_.wasAt, false, false, false, -1.0f);
    OePut();
}
void OeExpect(ModelKey m, bool hands) { oe_.want = m, oe_.before = lastSpawned_, oe_.hands = hands, oe_.end = GetTickCount64() + 60000; }
bool OeBusy() { return oe_.want || propWait_ || retry_.active; }
void OeAnother(ModelKey m, bool sameTurn) {
    if (!m || OeBusy()) return;
    if (Valid(oe_.held)) OePut();
    oe_.keepRot = sameTurn, spawnAt_ = 0;
    PropSpawnKey(m, OeName(m).c_str());
}
void OeTurn(int axis, float to) {
    if (!ObjPick(ctx_)) return;
    Vec3 r = Same(grab_, oe_.held) && Valid(oe_.held) ? oe_.rot : A::GET_ENTITY_ROTATION(grab_, 2);
    (axis == 0 ? r.x : axis == 1 ? r.y : r.z) = to;
    if (Same(grab_, oe_.held) && Valid(oe_.held)) oe_.rot = r; else A::SET_ENTITY_ROTATION(grab_, r, 2, true);
}
void OeSay(const std::string& s) {
    const std::uint64_t now = GetTickCount64();
    if (flash_ != oe_.said && now < flashUntil_) return;
    flash_ = oe_.said = s, flashUntil_ = now + 400;
}
bool OeStep(std::uint64_t now, bool menu, FcButtons* pad, float dt) {
    if (!OeOn()) { if (Valid(oe_.held)) OePut(); oe_.look = Ref{}; return false; }
    FcSteady();
    if (Valid(oe_.held) && !A::DOES_ENTITY_EXIST(oe_.held)) oe_.held = Ref{}, oe_.fresh = false;
    if (Valid(oe_.held) || now >= oe_.lookAt) oe_.lookAt = now + 50, OeAim(oe_.held);
    if (Valid(oe_.look) && !A::DOES_ENTITY_EXIST(oe_.look)) oe_.look = Ref{};
    static constexpr int kKey[] = {VK_LBUTTON, 'F', 'C', VK_DELETE, 'B', 'Z'};
    enum { TAKE = 1, MODE = 2, COPY = 4, GONE = 8, MORE = 16, BACK = 32 };
    unsigned down = 0;
    for (int i = 0; i < 6; ++i) down |= mny::Key(kKey[i]) ? 1u << i : 0u;
    const mny::Pad p = mny::ReadPad();
    const unsigned b = p.ok ? p.buttons : 0u, was = oe_.pad;
    const bool combo = (b & 0x0300u) || (p.ok && p.lt > 100) || dpHeld_ || now < hkPadAt_ + 100, had = Valid(oe_.held);
    unsigned hit = down & ~oe_.keys;
    const unsigned padHit = combo ? 0u : b & ~was;
    oe_.keys = down, oe_.pad = b;
    if (padHit & 0x1000u) hit |= TAKE;
    if (had) {
        if (padHit & 0x4000u) hit |= GONE;
        if (padHit & 0x8000u) hit |= COPY;
        if (padHit & 0x2000u) hit |= BACK;
        if (padHit & 0x0080u) hit |= MODE;
        pad->tilt = 0.0f, pad->flat = pad->ice = pad->hud = pad->leave = false, fcOut_ = false;
    }
    if (!menu) {
        if (!had) grab_ = OeLeft(oe_.look) ? oe_.look : grab_;
        if (hit & GONE) OeRemove(had ? oe_.held : oe_.look);
        else if (hit & BACK) { if (had) OeBack(); }
        else if (hit & COPY) { const Ref r = had ? oe_.held : oe_.look; if (OeLeft(r)) { if (!had) oe_.rot = A::GET_ENTITY_ROTATION(r, 2); OeAnother(ModelOf(r), true); } }
        else if (hit & MORE) OeAnother(oe_.last, had);
        else if (hit & TAKE) { if (had) OePut(); else if (OeLeft(oe_.look)) OeTake(oe_.look, false); }
        else if ((hit & MODE) && had) { oe_.air = !oe_.air, oe_.lift = 0.0f; if (oe_.air) oe_.far = std::clamp(std::sqrt(Dist2(oe_.aim, fc_.pos)), 1.0f, 40.0f); }
    }
    if (Valid(oe_.held)) {
        if (!menu) {
            static long rest = 0;
            const float fine = mny::Key(VK_MENU) ? 0.1f : 1.0f;
            rest += fcWheel_.exchange(0);
            const long notch = rest / 120;
            rest -= notch * 120;
            if (mny::Key(VK_RBUTTON)) { if (notch) { if (!oe_.air) oe_.air = true, oe_.far = std::clamp(std::sqrt(Dist2(oe_.aim, fc_.pos)), 1.0f, 150.0f); oe_.far = std::clamp(oe_.far + static_cast<float>(notch) * std::max(0.25f, oe_.far * 0.08f) * fine, 1.0f, 150.0f); } }
            else oe_.rot.z = FcWrap(oe_.rot.z + static_cast<float>(notch) * 0.17453293f * fine);
            const auto pair = [](bool more, bool less) { return (more ? 1.0f : 0.0f) - (less ? 1.0f : 0.0f); };
            const bool pd = !combo;
            oe_.rot.x = FcWrap(oe_.rot.x + pair(mny::Key(VK_UP), mny::Key(VK_DOWN)) * 1.2f * fine * dt);
            oe_.rot.y = FcWrap(oe_.rot.y + pair(mny::Key(VK_RIGHT), mny::Key(VK_LEFT)) * 1.2f * fine * dt);
            oe_.rot.z = FcWrap(oe_.rot.z + pair(pd && (b & 4u), pd && (b & 8u)) * 1.6f * dt);
            oe_.lift += pair(mny::Key(VK_PRIOR) || (pd && (b & 1u)), mny::Key(VK_NEXT) || (pd && (b & 2u))) * 1.5f * fine * dt;
        }
        OePlace();
    }
    if (menu) { if (oe_.want) OeSay("LOADING " + OeName(oe_.want)); }
    else if (oe_.want) OeSay("LOADING " + OeName(oe_.want));
    else if (Valid(oe_.held)) OeSay(OeName(oe_.last) + (p.ok ? ": A PUT DOWN, D-PAD TURN + HEIGHT, Y COPY, X REMOVE, B BACK" : ": CLICK PUT DOWN, WHEEL TURN, ARROWS TILT, F IN THE AIR, C COPY, DEL REMOVE"));
    else if (OeLeft(oe_.look)) OeSay(OeName(ModelOf(oe_.look)) + (p.ok ? ": A MOVE" : ": CLICK MOVE, C COPY, DEL REMOVE"));
    return Valid(oe_.held) && !menu;
}
void OeTick(std::uint64_t now) {
    if (!oe_.want) return;
    if (hold_.stage == 1 && hold_.model == oe_.want) { oe_.want = 0; return; }
    if (OeLeft(lastSpawned_) && !Same(lastSpawned_, oe_.before) && ModelOf(lastSpawned_) == oe_.want) {
        const Ref r = lastSpawned_;
        CarHold(oe_.want, true);
        oe_.want = 0;
        A::SET_ENTITY_AS_MISSION_ENTITY(r, true, true);
        oeMine_.push_back(r);
        if (oeMine_.size() > 2000) oeMine_.erase(oeMine_.begin());
        if (oe_.hands && OeOn()) { if (Valid(oe_.held)) OePut(); OeTake(r, true); } else grab_ = r, oe_.keepRot = false;
        return;
    }
    if (now > oe_.end || (!propWait_ && !retry_.active && !watch_.active)) {
        if (now > oe_.end || now > oe_.end - 57000) Log("trainer: object: nothing came"), CarHold(oe_.want, true), oe_.want = 0, oe_.keepRot = false;
    }
}
void OeFrame() {
    if (!OeOn() || BusyScreen()) return;
    const bool had = Valid(oe_.held);
    const Ref r = had ? oe_.held : oe_.look;
    if (!OeLeft(r)) return;
    if (!had) OeDims(ModelOf(r));
    Vec3 at{}, ax[3];
    if (!OeAxes(r, &at, ax)) return;
    float c[8][3];
    for (int i = 0; i < 8; ++i) { const Vec3 q = Add(at, OeCorner(ax, i)); c[i][0] = q.x, c[i][1] = q.y, c[i][2] = q.z; }
    const float thick = std::clamp(std::sqrt(Dist2(at, fc_.pos)) * 0.0012f, 0.003f, 0.06f);
    const unsigned colour = had ? 0x5AD67Au : 0xFFFFFFu;
    for (int i = 0; i < 8; ++i) for (int bit = 1; bit < 8; bit <<= 1) if (!(i & bit)) pedmesh::Tube(c[i], c[i | bit], thick, colour, olWorld_);
}
void OeFeatures() {
    using C = Category;
    Toggle(C::Spawn, "obj.editor", "Place and edit objects in Freecam2", {"SET_ENTITY_COORDS_NO_OFFSET", "SET_ENTITY_ROTATION", "GET_ENTITY_ROTATION", "SET_ENTITY_COLLISION", "DELETE_OBJECT", "SET_ENTITY_AS_MISSION_ENTITY"}, Hold::None, [this](Ctx&, Feature& f) {
        if (f.on) { if (Feature* cam = Find("leo.freecam"); cam && !cam->on) cam->on = true; }
        else if (Valid(oe_.held)) OePut();
    }).guess = true;
    Action(C::Misc, "leo.objects", "Place and edit objects", {}, [this](Ctx& c, Feature&) { if (Feature* f = Find("obj.editor")) f->on = !OeOn(), f->run(c, *f); });
    Toggle(C::Spawn, "obj.loose", "Placed objects can fall and be pushed", {"SET_ENTITY_COLLISION"}, Hold::None, [](Ctx&, Feature&) {}).guess = true;
    Float(C::Spawn, "obj.tilt", "Tilt forward (degrees)", {"SET_ENTITY_ROTATION", "GET_ENTITY_ROTATION"}, 0.0f, -180.0f, 180.0f, 5.0f, [this](Ctx&, Feature& f) { OeTurn(0, f.f / kRadToDeg); }).guess = true;
    Float(C::Spawn, "obj.lean", "Tilt sideways (degrees)", {"SET_ENTITY_ROTATION", "GET_ENTITY_ROTATION"}, 0.0f, -180.0f, 180.0f, 5.0f, [this](Ctx&, Feature& f) { OeTurn(1, f.f / kRadToDeg); }).guess = true;
    Action(C::Spawn, "obj.clearmine", "Remove every object I placed", {"DELETE_OBJECT"}, [this](Ctx&, Feature&) {
        int n = 0;
        for (const std::vector<Ref> all = oeMine_; const Ref& r : all) if (OeLeft(r)) OeRemove(r), ++n;
        oeMine_.clear();
        WswSay(n ? std::to_string(n) + " OBJECTS REMOVED" : "YOU HAVE NOT PLACED ANY OBJECT", 2500);
    }).guess = true;
}
