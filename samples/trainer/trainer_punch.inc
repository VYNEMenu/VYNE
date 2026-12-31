struct Punch {
    std::uint64_t until = 0, last = 0, pressed = 0;
    bool was = false, moved = false, told = true;
    struct Limb { Vec3 at{}, best{}; float v = 0.0f; std::uint64_t t = 0; } limb[4];
    std::vector<std::pair<Ref, int>> near;
    std::vector<Ref> done;
    int said = 0;
} pu_;
bool PunchDone(const Ref& r) const { return std::any_of(pu_.done.begin(), pu_.done.end(), [&](const Ref& d) { return Same(d, r); }); }
void PunchLaunch(const Ref& r, const Vec3& swing, const char* how) {
    if (PunchDone(r)) return;
    pu_.done.push_back(r);
    PunchExtra(r);
    if (!FeatOnId("mny.superpunch")) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true), it = A::GET_ENTITY_COORDS(r, false), fw = A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped);
    float x = it.x - me.x, y = it.y - me.y, l = std::sqrt(x * x + y * y);
    if (l > 0.05f && l < 60.0f) x /= l, y /= l; else x = fw.x, y = fw.y;
    if (A::IS_ENTITY_A_VEHICLE(r)) x = fw.x, y = fw.y;
    const float s = std::sqrt(swing.x * swing.x + swing.y * swing.y);
    if (s > 0.5f && swing.x * x + swing.y * y > 0.0f) x = x * 0.45f + swing.x / s * 0.55f, y = y * 0.45f + swing.y / s * 0.55f;
    l = std::sqrt(x * x + y * y);
    if (l < 1e-3f) return;
    if (A::IS_ENTITY_A_PED(r)) mny::Ragdoll(mny::Ptr(r), 2500, 4500);
    const float up = std::clamp(12.0f + swing.z * 1.5f, 8.0f, 24.0f);
    A::SET_ENTITY_VELOCITY(r, V(x / l * 42.0f, y / l * 42.0f, up));
    if (pu_.said < 40) { ++pu_.said; char b[170]; std::snprintf(b, sizeof(b), "trainer: super attack: launched, %s (swing %.1f %.1f %.1f, sent %.2f %.2f up %.0f)", how, swing.x, swing.y, swing.z, x / l, y / l, up); Log(b); }
}
bool PunchInWay(const Vec3& a, const Vec3& b, Ref* what) {
    alignas(16) std::int32_t hit[8] = {};
    alignas(16) float at[12] = {}, normal[12] = {};
    alignas(16) std::uint64_t ent[4] = {};
    A::GET_SHAPE_TEST_RESULT(A::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, -1, ctx_.ped, 7), reinterpret_cast<std::uint64_t>(&hit[0]), reinterpret_cast<std::uint64_t>(&at[0]),
                             reinterpret_cast<std::uint64_t>(&normal[0]), reinterpret_cast<std::uint64_t>(&ent[0]), false);
    if (!hit[0]) return false;
    std::memcpy(what, ent, sizeof(Ref) < sizeof(ent) ? sizeof(Ref) : sizeof(ent));
    return Valid(*what) && A::DOES_ENTITY_EXIST(*what) && !Same(*what, ctx_.ped);
}
void PunchTick(Ctx& c, Feature& f) {
    static const bool can = exists_("IS_PED_PERFORMING_MELEE_ACTION") && exists_("GET_PED_BONE_COORDS") && exists_("GET_ENTITY_HEALTH") && exists_("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY") &&
                            exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("GET_SHAPE_TEST_RESULT") && exists_("IS_ENTITY_A_PED") && exists_("IS_ENTITY_A_VEHICLE") && exists_("GET_ENTITY_FORWARD_VECTOR");
    Punch& p = pu_;
    const std::uint64_t now = GetTickCount64();
    if (!can || !f.on || c.inVehicle || !Valid(c.ped)) { p.was = false, p.until = 0, p.last = 0; return; }
    const mny::Pad pad = mny::ReadPad();
    const bool menu = hkMenu_ && hkMenu_->IsOpen();
    const bool down = !menu && mny::GameFocused() && (mny::Key(VK_LBUTTON) || mny::Key('E') || (pad.ok && (pad.rt > 200 || (pad.buttons & 0xF000u))));
    if (down && !p.was && !A::IS_PED_ARMED(c.ped, 6)) {
        p.until = now + 2200, p.pressed = now, p.moved = false, p.told = false, p.near.clear(), p.done.clear();
        for (const Ref& r : Nearby(c, SHVI_ENTITY_PED, 5.0f, true)) p.near.push_back({r, static_cast<int>(A::GET_ENTITY_HEALTH(r))});
    }
    p.was = down;
    if (!p.until || now > p.until) {
        if (p.until && !p.moved && !p.told && p.said < 40) ++p.said, p.told = true, Log("trainer: super attack: button pressed, the game played no melee move");
        p.until = 0, p.last = 0;
        return;
    }
    const float dt = p.last ? static_cast<float>(now - p.last) / 1000.0f : 0.0f;
    if (p.last && dt < 0.008f) return;
    const bool move = A::IS_PED_PERFORMING_MELEE_ACTION(c.ped, 1, 0);
    p.moved = p.moved || move;
    const Vec3 me = A::GET_ENTITY_COORDS(c.ped, true);
    static constexpr int kBone[4] = {22798, 34606, 45454, 14283};
    static constexpr const char* kWhat[4] = {"right hand", "left hand", "left foot", "right foot"};
    for (int i = 0; i < 4; ++i) {
        const Vec3 h = A::GET_PED_BONE_COORDS(c.ped, kBone[i], V(0.0f, 0.0f, 0.0f)), at = V(h.x - me.x, h.y - me.y, h.z - me.z);
        Punch::Limb& b = p.limb[i];
        const Vec3 was = b.at;
        b.at = at;
        const float out = std::sqrt(at.x * at.x + at.y * at.y);
        if (!std::isfinite(out) || out > 1.8f || std::fabs(at.z) > 1.6f || dt <= 0.0f) { b.v = 0.0f; continue; }
        const Vec3 v = V((at.x - was.x) / dt, (at.y - was.y) / dt, (at.z - was.z) / dt);
        const float fast = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        if (fast > 2.5f && fast < 45.0f && (fast >= b.v || now > b.t + 200)) b.best = v, b.v = fast, b.t = now;
        if (!move || b.v <= 0.0f || now > b.t + 130 || out < 0.35f || (i > 1 && at.z < -0.72f)) continue;
        Ref what{};
        const float more = 0.18f / out, n = 0.18f / b.v;
        const bool hit = PunchInWay(V(me.x, me.y, h.z), V(h.x + at.x * more, h.y + at.y * more, h.z), &what) || PunchInWay(V(me.x + was.x, me.y + was.y, me.z + was.z), V(h.x + b.best.x * n, h.y + b.best.y * n, h.z + b.best.z * n), &what);
        if (!hit || (exists_("IS_ENTITY_ATTACHED_TO_ENTITY") && A::IS_ENTITY_ATTACHED_TO_ENTITY(what, c.ped))) continue;
        PunchLaunch(what, b.best, kWhat[i]);
    }
    if (p.moved) {
        const Punch::Limb* b = nullptr;
        for (const Punch::Limb& l : p.limb) if (l.v > 0.0f && now < l.t + 350 && (!b || l.v > b->v)) b = &l;
        for (const auto& [r, hp] : p.near)
            if (!PunchDone(r) && A::DOES_ENTITY_EXIST(r) && static_cast<int>(A::GET_ENTITY_HEALTH(r)) < hp && A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(r, c.ped, true, true)) PunchLaunch(r, b ? b->best : V(0.0f, 0.0f, 0.0f), "the hit hurt them");
    }
    p.last = now;
}
struct StThing { Ref r{}; std::uint64_t seen = 0, at = 0; Vec3 pos{}; const char* what = ""; float need = 4.5f; };
Vec3 stMe_{};
std::uint64_t stMeAt_ = 0;
std::vector<StThing> stHeld_;
std::vector<std::pair<Ref, std::uint64_t>> stDone_;
int stSaid_ = 0;
void StHold(const Ref& r, std::uint64_t now, const char* what, float need) {
    if (!Valid(r) || Same(r, ctx_.ped) || !A::DOES_ENTITY_EXIST(r)) return;
    for (StThing& t : stHeld_) if (Same(t.r, r)) { t.seen = now; return; }
    if (stHeld_.size() < 12) { StThing t; t.r = r, t.seen = t.at = now, t.pos = A::GET_ENTITY_COORDS(r, false), t.what = what, t.need = need; stHeld_.push_back(t); }
}
void ThrowTick(Ctx& c, Feature& f) {
    static const bool can = exists_("SET_ENTITY_VELOCITY") && exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING") && exists_("GET_CURRENT_PED_WEAPON_ENTITY_INDEX") && exists_("IS_ENTITY_ATTACHED");
    if (!can || !f.on || c.inVehicle || !Valid(c.ped) || A::IS_ENTITY_DEAD(c.ped)) { stHeld_.clear(), stMeAt_ = 0; return; }
    static const bool shot = exists_("_0x45C31B9F8782A497"), grab = exists_("GET_MELEE_TARGET_FOR_PED");
    const std::uint64_t now = GetTickCount64();
    StHold(A::_GET_FIRST_ENTITY_PED_IS_CARRYING(c.ped), now, "carried", 3.5f);
    StHold(A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(c.ped, 0), now, "from the hand", 5.0f);
    const Vec3 me = A::GET_ENTITY_COORDS(c.ped, true);
    const float mdt = stMeAt_ ? static_cast<float>(now - stMeAt_) / 1000.0f : 0.0f;
    if (stMeAt_ && mdt < 0.008f) return;
    const Vec3 mine = mdt > 0.0f ? V((me.x - stMe_.x) / mdt, (me.y - stMe_.y) / mdt, (me.z - stMe_.z) / mdt) : V(0.0f, 0.0f, 0.0f);
    stMe_ = me, stMeAt_ = now;
    if (shot) {
        const std::uint64_t* r = RawNative("_0x45C31B9F8782A497", {c.ped.lo, c.ped.hi});
        StHold(Ref{r[0], r[1]}, now, "thrown", 5.0f);
    }
    if (grab && !A::IS_PED_ARMED(c.ped, 6)) {
        const Ref t = A::GET_MELEE_TARGET_FOR_PED(c.ped);
        if (Valid(t) && A::DOES_ENTITY_EXIST(t) && Dist2(A::GET_ENTITY_COORDS(t, false), me) < 1.4f * 1.4f && !PunchDone(t)) StHold(t, now, "grabbed", 6.0f);
    }
    stDone_.erase(std::remove_if(stDone_.begin(), stDone_.end(), [&](const auto& d) { return now > d.second + 4000; }), stDone_.end());
    for (std::size_t i = 0; i < stHeld_.size();) {
        const StThing t = stHeld_[i];
        const bool gone = now > t.seen + 1500 || !A::DOES_ENTITY_EXIST(t.r);
        bool done = gone;
        if (!gone && !A::IS_ENTITY_ATTACHED(t.r) && !Same(t.r, wear_) && std::none_of(stDone_.begin(), stDone_.end(), [&](const auto& d) { return Same(d.first, t.r); })) {
            const Vec3 at = A::GET_ENTITY_COORDS(t.r, false);
            const float dt = std::max(0.001f, static_cast<float>(now - t.at) / 1000.0f);
            const Vec3 v = V((at.x - t.pos.x) / dt, (at.y - t.pos.y) / dt, (at.z - t.pos.z) / dt);
            const float x = v.x - mine.x, y = v.y - mine.y, z = v.z - mine.z, fast = std::sqrt(x * x + y * y + z * z), flat = std::sqrt(x * x + y * y);
            if (std::isfinite(fast) && fast > t.need && flat > t.need * 0.5f && fast < 80.0f && x * (at.x - me.x) + y * (at.y - me.y) > 0.0f) {
                const float to = std::clamp(fast * 3.2f, 38.0f, 95.0f) / fast;
                if (A::IS_ENTITY_A_PED(t.r)) mny::Ragdoll(mny::Ptr(t.r), 2500, 4500);
                A::SET_ENTITY_VELOCITY(t.r, V(v.x * to, v.y * to, std::max(v.z * to, 0.0f) + 4.0f));
                stDone_.push_back({t.r, now}), done = true;
                if (stSaid_ < 40) { ++stSaid_; char b[130]; std::snprintf(b, sizeof(b), "trainer: super throw: %s, %.1f m/s made %.0f", t.what, fast, fast * to); Log(b); }
            }
        }
        if (!done) stHeld_[i].pos = A::GET_ENTITY_COORDS(t.r, false), stHeld_[i].at = now;
        if (done) stHeld_.erase(stHeld_.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
}
