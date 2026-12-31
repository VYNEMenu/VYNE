int thStage_ = 0; std::uint32_t thGun_ = 0; Ref thEnt_{}; Vec3 thTo_{}, thDir_{}; std::uint64_t thAt_ = 0, thHand_ = 0; unsigned thHits_ = 0; bool thKey_ = false, thOwn_ = false; std::vector<Ref> thHit_;
Vec3 W8Hand() {
    const int b = A::GET_PED_BONE_INDEX(ctx_.ped, 22798);
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true), h = b >= 0 ? A::GET_WORLD_POSITION_OF_ENTITY_BONE(ctx_.ped, b) : me;
    return W8Len(W8Sub(h, me)) < 3.0f ? h : me;
}
std::uint32_t ThrowHeld() { std::uint32_t h = 0; A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&h), 0, true); return h; }
void ThrowEnd() {
    placehook::gun.store(0);
    if (thOwn_ && Valid(ctx_.ped)) A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0), thHand_ = GetTickCount64() + 180;
    else thGun_ = 0;
    thStage_ = 0, thOwn_ = false, thEnt_ = Ref{}, thHit_.clear();
}
void ThrowFly(const Vec3& from, const Vec3& to, float speed) {
    std::lock_guard<std::mutex> l(placehook::mu);
    placehook::Flight& f = placehook::flight;
    const float a = f.angle;
    f = placehook::Flight{};
    f.angle = a;
    f.from[0] = from.x, f.from[1] = from.y, f.from[2] = from.z, f.to[0] = to.x, f.to[1] = to.y, f.to[2] = to.z;
    f.seconds = std::max(0.08f, W8Len(W8Sub(to, from)) / speed), f.t0 = placehook::Clock(), f.until = GetTickCount64() + 500;
}
Vec3 ThrowNow() { std::lock_guard<std::mutex> l(placehook::mu); float p[3], a; placehook::Where(placehook::flight, p, &a); return V(p[0], p[1], p[2]); }
void ThrowGun() {
    if (!W8Here() || ctx_.inVehicle) return;
    if (thStage_) { if (thStage_ == 4) thStage_ = 3, thAt_ = GetTickCount64(), ThrowFly(ThrowNow(), W8Hand(), 34.0f); return; }
    const std::uint32_t h = ThrowHeld();
    const Ref e = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ctx_.ped, 0);
    if (!h || h == 0x5595784Fu || !HoldingGun() || !Valid(e) || !A::DOES_ENTITY_EXIST(e)) { WswSay("TAKE A GUN IN YOUR HANDS FIRST", 2500); return; }
    void* at = shvi::entity_ptr(e);
    if (!at || !placehook::ready.load()) { WswSay("THROWING IS NOT POSSIBLE ON THIS BUILD", 3000); return; }
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir(), me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    if (!AimHit(cam, d, &thTo_) || W8Len(W8Sub(thTo_, me)) > 38.0f) thTo_ = Add(me, Mul(d, 32.0f));
    else thTo_ = W8Sub(thTo_, Mul(d, 0.4f));
    thGun_ = h, thEnt_ = e, thHit_.clear(), thOwn_ = false, thAt_ = GetTickCount64(), thHits_ = placehook::gunHits.load(), thStage_ = 2;
    thDir_ = W8Norm(W8Sub(thTo_, W8Hand()), d);
    ThrowFly(W8Hand(), thTo_, 30.0f);
    placehook::gun.store(reinterpret_cast<std::uint64_t>(at));
}
void ThrowTick(std::uint64_t now) {
    if (W8Tap(thKey_, W8On("w8.throwkey") && !W8Menu() && !ctx_.inVehicle && mny::Key('G'))) ThrowGun();
    if (thHand_ && now > thHand_) { thHand_ = 0; if (thGun_ && !thStage_ && Valid(ctx_.ped) && !ctx_.inVehicle) A::SET_CURRENT_PED_WEAPON(ctx_.ped, thGun_, true, 0, false, false, 0); if (!thStage_) thGun_ = 0; }
    if (!thStage_) return;
    void* e = Valid(thEnt_) && A::DOES_ENTITY_EXIST(thEnt_) ? shvi::entity_ptr(thEnt_) : nullptr;
    if (!e || !W8Here() || ctx_.inVehicle || (!thOwn_ && ThrowHeld() != thGun_)) { ThrowEnd(); return; }
    placehook::gun.store(reinterpret_cast<std::uint64_t>(e));
    static const std::uint32_t kNo[] = {HashName32("INPUT_ATTACK"), HashName32("INPUT_ATTACK2"), HashName32("INPUT_RELOAD")};
    for (const std::uint32_t k : kNo) A::DISABLE_CONTROL_ACTION(0, k, true);
    if (!thOwn_ && thStage_ == 2 && now > thAt_ + 200 && placehook::gunHits.load() == thHits_) {
        thOwn_ = true;
        A::DETACH_ENTITY(thEnt_, true, false), A::SET_ENTITY_COLLISION(thEnt_, false, false, false), A::FREEZE_ENTITY_POSITION(thEnt_, true);
        Log("trainer: thrown gun: the hand does not place it on this build, moved by the ticks");
    }
    bool there = false;
    {
        std::lock_guard<std::mutex> l(placehook::mu);
        placehook::Flight& f = placehook::flight;
        f.until = now + 500;
        if (thStage_ == 3) { const Vec3 h = W8Hand(); f.to[0] = h.x, f.to[1] = h.y, f.to[2] = h.z; }
        there = placehook::Part(f) >= 1.0f;
    }
    const Vec3 at = ThrowNow();
    if (thOwn_) { A::SET_ENTITY_COORDS_NO_OFFSET(thEnt_, at, false, false, false, -1.0f); std::lock_guard<std::mutex> l(placehook::mu); float p[3], a; placehook::Where(placehook::flight, p, &a); A::SET_ENTITY_ROTATION(thEnt_, V(1.5708f, 0.0f, std::remainder(a, 6.2831853f)), 2, true); }
    if (thStage_ == 4) { if (W8Len(W8Sub(A::GET_ENTITY_COORDS(ctx_.ped, true), at)) < 1.9f) ThrowEnd(); return; }
    const Vec3 dir = thStage_ == 2 ? thDir_ : W8Norm(W8Sub(W8Hand(), at), thDir_);
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, 45.0f, true, 60)) {
        if (W8Mine(p) || std::any_of(thHit_.begin(), thHit_.end(), [&](const Ref& h) { return Same(h, p); })) continue;
        const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(p, true), at);
        if (q.x * q.x + q.y * q.y > 1.4f || std::fabs(q.z) > 1.3f) continue;
        thHit_.push_back(p);
        if (!A::IS_ENTITY_DEAD(p)) A::APPLY_DAMAGE_TO_PED(p, 45, 0, ctx_.ped, false, thGun_);
        W8Knock(p, V(dir.x * 9.0f, dir.y * 9.0f, 3.0f));
    }
    if (!there && now < thAt_ + 9000) return;
    if (thStage_ == 3) { Log("trainer: thrown gun: back, placed " + std::to_string(placehook::gunHits.load() - thHits_) + " times"); ThrowEnd(); return; }
    const Feature* back = W8F("w8.throwback");
    if (!back || back->i == 0) { thStage_ = 3, thAt_ = now, thHit_.clear(), ThrowFly(at, W8Hand(), 34.0f); return; }
    float z = 0; Vec3 lie = at;
    if (VgGround(at.x, at.y, at.z + 0.5f, &z)) lie.z = z + 0.06f;
    ThrowFly(lie, lie, 1.0f);
    { std::lock_guard<std::mutex> l(placehook::mu); placehook::flight.lying = true; }
    thStage_ = 4;
}
struct Portal { bool on = false; Vec3 at{}, n{}, r{}, u{}; int number = 0; std::uint64_t from = 0; int fx = 0, fxOf = 0; } po_[2];
struct PoEye { int stage = 0, eye = 0, tick = 0, cam = 0; bool keep = false; Vec3 at{}; int seen[2] = {}; std::uint64_t wait = 0; } poEye_; int poCount_ = 0;
int poNext_ = 0; std::uint64_t poShot_ = 0, poMe_ = 0, poOther_ = 0;
struct PoGone { Ref r; std::uint64_t until; }; std::vector<PoGone> poGone_;
void PortalPut(int which) {
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir();
    Vec3 a{}, n{};
    if (!W8Surface(cam, d, &a, &n)) { WswSay("PORTAL: NOTHING THERE TO PUT IT ON", 2000); return; }
    ObSettle(cam, 0.5f, &a, &n);
    WorldNeeds();
    Portal& p = po_[which & 1];
    p.on = true, p.n = n, p.number = ++poCount_ % 60000 + 1, p.from = GetTickCount64();
    p.r = std::fabs(n.z) > 0.8f ? W8Norm(W8Cross(d, n), V(1, 0, 0)) : W8Norm(W8Cross(V(0, 0, 1), n), V(1, 0, 0));
    p.u = W8Norm(W8Cross(n, p.r), V(0, 0, 1));
    p.at = Add(a, Mul(n, 0.06f));
    // Beside another wall it moves over, so that the wall does not cut it off.
    if (std::fabs(n.z) < 0.8f && exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("GET_SHAPE_TEST_RESULT")) {
        constexpr float kRoom = 1.1f;
        const auto room = [&](float side) {
            const Vec3 from = Add(a, Mul(n, 0.15f)); Vec3 h{}, hn{}; Ref what{};
            return FtLook(from, Add(from, Mul(p.r, side * kRoom)), ctx_.ped, &h, &hn, &what) && !Valid(what) ? std::min(W8Len(W8Sub(h, from)), kRoom) : kRoom;
        };
        const float right = room(1.0f), left = room(-1.0f);
        if (right < kRoom || left < kRoom) p.at = Add(p.at, Mul(p.r, right < kRoom && left < kRoom ? (right - left) * 0.5f : right - left));
    }
    if (std::fabs(n.z) < 0.8f) { float z = 0; if (VgGround(p.at.x + n.x * 0.5f, p.at.y + n.y * 0.5f, p.at.z + 0.3f, &z) && p.at.z - z < 1.36f) p.at.z = z + 1.36f; }
    poNext_ = (which & 1) ^ 1;
}
void PoEyeEnd(std::uint64_t now) {
    if (poEye_.cam > 0) {
        A::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
        if (A::DOES_CAM_EXIST(poEye_.cam)) A::SET_CAM_ACTIVE(poEye_.cam, false), A::DESTROY_CAM(poEye_.cam, false);
    }
    poEye_.cam = 0, poEye_.stage = 0, poEye_.eye = 0, poEye_.keep = false, poEye_.wait = now + 1500;
}
void PoEyeTick(std::uint64_t now) {
    const bool both = po_[0].on && po_[1].on;
    if (!poEye_.stage) {
        if (!both || !WorldThere() || now < poEye_.wait || (poEye_.seen[0] == po_[0].number && poEye_.seen[1] == po_[1].number) || dvCam_ > 0 || leoCam_ > 0 || fc_.on || StudioOn() || mechCam_ > 0 || W8Menu() || now < po_[0].from + 500 || now < po_[1].from + 500 || !FxOwner()) return;
        poEye_.stage = 1, poEye_.tick = 0, poEye_.keep = true;
        return;
    }
    if (!both || !W8Here() || leoCam_ > 0 || fc_.on || StudioOn()) { PoEyeEnd(now); return; }
    FcSteady();
    ++poEye_.tick;
    if (poEye_.stage == 1 && poEye_.tick < 4) return;
    if (poEye_.stage == 1 || poEye_.tick >= 11) {
        const int k = poEye_.stage == 1 ? 0 : poEye_.stage - 1;
        if (poEye_.stage > 1) poEye_.seen[poEye_.stage - 2] = po_[poEye_.stage - 2].number;
        if (k > 1) { Log("trainer: portals: looked out of both"); PoEyeEnd(now); return; }
        if (poEye_.cam <= 0) {
            if (!FxOwner()) { if (poEye_.tick > 60) PoEyeEnd(now); return; }
            poEye_.cam = A::CREATE_CAMERA(0x019286A9u, false);
            if (poEye_.cam <= 0) { PoEyeEnd(now); return; }
            A::SET_CAM_FOV(poEye_.cam, 100.0f);
        }
        const Portal& p = po_[k];
        poEye_.at = Add(p.at, Mul(p.n, 0.35f)), poEye_.eye = k + 1, poEye_.stage = k + 2, poEye_.tick = 0;
        A::SET_CAM_COORD(poEye_.cam, poEye_.at, false);
        A::SET_CAM_ROT(poEye_.cam, V(std::asin(std::clamp(p.n.z, -0.999f, 0.999f)), 0.0f, std::fabs(p.n.z) > 0.95f ? 0.0f : std::atan2(-p.n.x, p.n.y)), 2, false);
        if (k == 0) A::SET_CAM_ACTIVE(poEye_.cam, true), A::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
    }
}
void PortalOut(const Ref& r, int to, float clear, bool person) {
    const Portal& b = po_[to];
    const float fast = std::clamp(W8Len(W8Vel(r)), person ? 2.5f : 6.0f, 45.0f);
    Vec3 at = Add(b.at, Mul(b.n, clear));
    const bool wall = std::fabs(b.n.z) < 0.8f;
    A::SET_ENTITY_COORDS_NO_OFFSET(r, at, false, false, false, -1.0f);
    if (wall) A::SET_ENTITY_HEADING(r, std::atan2(-b.n.x, b.n.y));
    A::SET_ENTITY_VELOCITY(r, V(b.n.x * fast, b.n.y * fast, b.n.z * fast + (wall ? 0.5f : 0.0f)));
}
void PortalTick(std::uint64_t now) {
    PoEyeTick(now);
    if (!W8On("w8.portal")) { po_[0].on = po_[1].on = false; return; }
    if (!W8Here()) return;
    if (!ctx_.inVehicle && now > poShot_ + 350 && exists_("IS_PED_SHOOTING") && A::IS_PED_SHOOTING(ctx_.ped) && HoldingGun()) poShot_ = now, PortalPut(poNext_);
    if (!po_[0].on || !po_[1].on) return;
    const Ref me = ctx_.inVehicle ? ctx_.veh : ctx_.ped;
    const Vec3 at = A::GET_ENTITY_COORDS(me, true);
    if (now > poMe_) for (int i = 0; i < 2; ++i) {
        const Vec3 d = W8Sub(at, po_[i].at);
        const float off = W8Dot(d, po_[i].n), x = W8Dot(d, po_[i].r), y = W8Dot(d, po_[i].u), in = -W8Dot(W8Vel(me), po_[i].n);
        const bool car = ctx_.inVehicle, floor = std::fabs(po_[i].n.z) > 0.8f;
        const float reach = car ? 3.6f : floor ? 1.25f : 0.75f;
        if (off < -1.0f || off > reach + std::max(0.0f, in) * 0.05f || std::fabs(x) > (car ? 2.0f : 0.95f) || std::fabs(y) > (car ? 2.2f : floor ? 1.0f : 1.4f) || (in < 0.3f && !floor)) continue;
        poMe_ = now + 900;
        PortalOut(me, i ^ 1, car ? 4.2f : 1.3f, !car);
        break;
    }
    if (now < poOther_) return;
    poOther_ = now + 90;
    std::erase_if(poGone_, [&](const PoGone& g) { return now > g.until; });
    for (int kind = 0; kind < 2; ++kind) for (const Ref& r : Nearby(ctx_, kind ? SHVI_ENTITY_VEHICLE : SHVI_ENTITY_PED, 60.0f, true, 60)) {
        if (Same(r, me) || Same(r, ctx_.ped) || (!kind && A::IS_PED_IN_ANY_VEHICLE(r, false, false, false)) || std::any_of(poGone_.begin(), poGone_.end(), [&](const PoGone& g) { return Same(g.r, r); })) continue;
        const Vec3 p = A::GET_ENTITY_COORDS(r, true);
        for (int i = 0; i < 2; ++i) {
            const Vec3 d = W8Sub(p, po_[i].at);
            const float off = W8Dot(d, po_[i].n);
            if (off < -0.8f || off > (kind ? 3.2f : 1.0f) || std::fabs(W8Dot(d, po_[i].r)) > (kind ? 1.8f : 0.95f) || std::fabs(W8Dot(d, po_[i].u)) > 1.6f) continue;
            poGone_.push_back({r, now + 1500});
            PortalOut(r, i ^ 1, kind ? 4.0f : 1.3f, !kind);
            break;
        }
    }
}
struct PetKind { const char* name; const char* model; const char* sit; };
static constexpr PetKind kPets[] = {
    {"Chop", "crm_dog_rottweiler_m_00", "dog@x-large@sitting@base"}, {"German Shepherd", "crm_dog_shepherdgerman_m_00", "dog@x-large@sitting@base"}, {"Rottweiler", "crm_dog_rottweiler_f_00", "dog@x-large@sitting@base"},
    {"Doberman", "crm_dog_pinscherdoberman_m_00", "dog@x-large@sitting@base"}, {"Belgian Malinois", "crm_dog_malinoisbelgian_m_00", "dog@x-large@sitting@base"}, {"Boxer", "crm_dog_boxer_m_00", "dog@medium@sitting@base"},
    {"Pit Bull", "crm_dog_terrierbullpitamerican_m_00", "dog@medium@sitting@base"}, {"Labrador", "crm_dog_retrieverlabrador_m_00", "dog@x-large@sitting@base"}, {"Border Collie", "crm_dog_collieborder_m_00", "dog@medium@sitting@base"},
    {"Australian Shepherd", "crm_dog_shepherdaustralian_m_00", "dog@medium@sitting@base"}, {"Poodle", "crm_dog_poodlestandard_m_00", "dog@medium@sitting@base"}, {"French Bulldog", "crm_dog_bulldogfrench_m_00", "dog@small@sitting@base"},
    {"Chihuahua", "crm_dog_chihuahua_m_00", "dog@small@sitting@base"}, {"Yorkshire Terrier", "crm_dog_terrieryorkshire_m_00", "dog@small@sitting@base"}, {"Maltese", "crm_dog_maltese_m_00", "dog@small@sitting@base"},
    {"Cat", "crm_cat_shorthairamerican_m_00", "cat@sit@base"}, {"Black Panther", "crm_panther_black_m_00", "panther@sit@base"}, {"Florida Panther", "crm_panther_florida_m_00", "panther@sit@base"},
    {"Tiger", "crm_tiger_bengal_m_00", "panther@sit@base"}, {"Bobcat", "crm_bobcat_florida_m_00", "bobcat@sit@base"}, {"Bear", "crm_bear_blackamerican_m_00", ""}, {"Boar", "crm_boar_wild_m_00", ""},
    {"Raccoon", "crm_raccoon_northern_m_00", ""}, {"Alligator", "crr_alligator_american_m_00", ""}, {"Legendary Crocodile", "crr_crocodile_legendary_m_00", ""}};
struct Pet { Ref r{}, foe{}; int kind = 0, order = 0; std::uint64_t tell = 0, bite = 0, since = 0; int hp = 0; bool sat = false; };
std::vector<Pet> w8Pets_; ModelKey ptWant_ = 0; int ptKind_ = 0, ptHurt_ = 0; Ref ptBefore_{}; std::uint64_t ptUntil_ = 0, ptNext_ = 0;
void PetOrder(int o) {
    if (w8Pets_.empty()) { WswSay("YOU HAVE NO PET WITH YOU", 2000); return; }
    for (Pet& p : w8Pets_) p.order = o, p.tell = 0, p.sat = false, p.foe = Ref{}, A::CLEAR_PED_TASKS(p.r, false, false);
}
void PetFoe(const Ref& t) { for (Pet& p : w8Pets_) p.order = 3, p.foe = t, p.tell = 0, p.since = GetTickCount64(), p.hp = A::GET_ENTITY_HEALTH(t), p.sat = false; }
void PetAttack() {
    if (w8Pets_.empty()) { WswSay("YOU HAVE NO PET WITH YOU", 2000); return; }
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir();
    Ref best{}; float least = 1e9f;
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, 60.0f, true, 120)) {
        if (W8Mine(p) || A::IS_ENTITY_DEAD(p) || A::IS_PED_A_PLAYER(p)) continue;
        const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(p, true), cam);
        const float far = W8Len(q), along = W8Dot(q, d);
        if (along < far * 0.8f) continue;
        const float off = std::sqrt(std::max(0.0f, far * far - along * along)) + far * 0.05f;
        if (off < least) least = off, best = p;
    }
    if (!Valid(best)) { WswSay("LOOK AT SOMEONE FIRST", 2000); return; }
    PetFoe(best);
}
void PetTick(std::uint64_t now) {
    if (ptWant_) {
        if (Valid(lastSpawned_) && !Same(lastSpawned_, ptBefore_) && ModelOf(lastSpawned_) == ptWant_) {
            Pet p; p.r = lastSpawned_, p.kind = ptKind_, aiGiven_ = lastSpawned_, ptWant_ = 0;
            A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p.r, true);
            A::SET_PED_FLEE_ATTRIBUTES(p.r, 0, false), A::SET_PED_COMBAT_ATTRIBUTES(p.r, 46, true), A::SET_PED_COMBAT_ATTRIBUTES(p.r, 5, true);
            A::SET_PED_RELATIONSHIP_GROUP_HASH(p.r, A::GET_PED_RELATIONSHIP_GROUP_HASH(ctx_.ped));
            A::SET_PED_KEEP_TASK(p.r, true);
            w8Pets_.push_back(p);
        } else if (now > ptUntil_) ptWant_ = 0, WswSay("PET: THE GAME DID NOT MAKE IT, TRY AGAIN", 3000);
    }
    if (w8Pets_.empty() || now < ptNext_ || !Valid(ctx_.ped)) return;
    ptNext_ = now + 250;
    std::erase_if(w8Pets_, [](const Pet& p) { return !A::DOES_ENTITY_EXIST(p.r) || A::IS_ENTITY_DEAD(p.r); });
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const int hp = A::GET_ENTITY_HEALTH(ctx_.ped);
    if (W8On("w8.petguard") && ptHurt_ && hp < ptHurt_) for (const Ref& t : Nearby(ctx_, SHVI_ENTITY_PED, 40.0f, true, 60)) if (!W8Mine(t) && !A::IS_ENTITY_DEAD(t) && A::IS_PED_IN_COMBAT(t, ctx_.ped)) { PetFoe(t); break; }
    ptHurt_ = hp;
    for (std::size_t i = 0; i < w8Pets_.size(); ++i) {
        Pet& p = w8Pets_[i];
        InvSet(p.r, W8On("w8.petgod"));
        const Vec3 at = A::GET_ENTITY_COORDS(p.r, true);
        if (p.order == 3) {
            if (!Valid(p.foe) || !A::DOES_ENTITY_EXIST(p.foe) || A::IS_ENTITY_DEAD(p.foe) || now > p.since + 45000) { p.order = 0, p.tell = 0; A::CLEAR_PED_TASKS(p.r, false, false); continue; }
            const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(p.foe, true), at);
            const float far = W8Len(q);
            if (now > p.tell) p.tell = now + 2500, A::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(p.r, p.foe, V(0, 0, 0), 3.0f, -1, 0.6f, true, false, false, false, false);
            if (far < 2.2f && now > p.bite) {
                p.bite = now + 1100;
                A::SET_ENTITY_HEADING(p.r, std::atan2(-q.x, q.y));
                A::TASK_COMBAT_PED(p.r, p.foe, 0, 16, -1, 0);
                A::APPLY_DAMAGE_TO_PED(p.foe, 30, 0, ctx_.ped, false, 0x5595784Fu);
                W8Knock(p.foe, V(q.x * 1.5f, q.y * 1.5f, 1.2f));
                p.tell = now + 1000;
            }
            continue;
        }
        if (p.order == 1) {
            const char* sit = kPets[p.kind].sit;
            if (p.sat) continue;
            if (!*sit) { A::TASK_STAND_STILL(p.r, -1), p.sat = true; continue; }
            const unsigned d = vicat::Joaat((std::string("ambient@scenarios@creatures@land@mammal@") + sit).c_str());
            if (W8Clips(d)) p.sat = true, mny::PlayAnim(mny::Ptr(p.r), d, vicat::Joaat("base"), true, false, false);
            continue;
        }
        if (p.order == 2) { if (now > p.tell) p.tell = now + 4000, A::TASK_STAND_STILL(p.r, -1); continue; }
        const float far = W8Len(W8Sub(at, me));
        if (far > 75.0f && !ctx_.inVehicle && !A::IS_ENTITY_IN_AIR(ctx_.ped)) {
            Vec3 to; float head = 0;
            if (W8Behind(ctx_.ped, 4.0f + static_cast<float>(i), &to, &head)) A::SET_ENTITY_COORDS_NO_OFFSET(p.r, to, false, false, false, -1.0f), p.tell = 0;
        }
        if (now > p.tell) {
            p.tell = now + 2500;
            const float side = i % 2 ? -1.3f : 1.3f;
            A::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(p.r, ctx_.ped, V(side, -0.8f - 0.9f * static_cast<float>(i / 2), 0), far > 6.0f || A::GET_ENTITY_SPEED(ctx_.ped) > 2.5f ? 3.0f : 1.2f, -1, 1.2f, true, false, false, false, false);
        }
    }
}
void RouteTick(std::uint64_t now) {
    static std::uint64_t say = 0;
    routearrows::Look k;
    const Feature *c = W8F("w8.routecol"), *z = W8F("w8.routesize"), *t = W8F("w8.routeopacity");
    k.on = W8On("w8.route"), k.colour = c ? c->i : 0, k.size = z ? z->f : routearrows::kSizeOwn, k.transparency = t ? t->i : 0;
    if (k.on) FcSteady();
    routearrows::Tick(mny::Base(), k);
    if (!k.on || now < say) return;
    say = now + 60000;
    char b[200], s[160]; routearrows::State(s, sizeof(s)); std::snprintf(b, sizeof(b), "trainer: road arrows: %s", s); Log(b);
}
static constexpr struct { const char* name; std::uint32_t rgb; } kGlowCol[] = {{"Cyan", 0x3CDCFFu}, {"White", 0xFFFFFFu}, {"Green", 0x50FF82u}, {"Red", 0xFF4646u}, {"Purple", 0xB478FFu}, {"Gold", 0xFFC83Cu},
                                                                             {"Blue", 0x3C78FFu}, {"Pink", 0xFF5AC8u}, {"Orange", 0xFF8C28u}, {"Yellow", 0xFFF03Cu}, {"Lime", 0xB4FF28u}, {"Teal", 0x28E6BEu}};
static std::vector<std::string> GlowNames(const char* first = nullptr) { std::vector<std::string> v; if (first) v.push_back(first); for (const auto& c : kGlowCol) v.push_back(c.name); return v; }
#include "trainer_world.inc"
static constexpr struct { const char* name; float c[3]; } kTint[] = {{"The game's own", {1, 1, 1}}, {"Clear blue", {0.10f, 0.45f, 1.0f}}, {"Turquoise", {0.08f, 0.85f, 0.85f}}, {"Deep blue", {0.03f, 0.12f, 0.75f}}, {"Emerald", {0.05f, 0.90f, 0.35f}},
    {"Green", {0.25f, 0.80f, 0.10f}}, {"Swamp green", {0.38f, 0.42f, 0.10f}}, {"Brown", {0.50f, 0.28f, 0.10f}}, {"Black", {0.03f, 0.03f, 0.04f}}, {"White", {0.95f, 0.95f, 0.95f}}, {"Blood red", {0.85f, 0.03f, 0.03f}},
    {"Orange", {1.0f, 0.42f, 0.06f}}, {"Gold", {1.0f, 0.75f, 0.20f}}, {"Pink", {1.0f, 0.25f, 0.65f}}, {"Purple", {0.50f, 0.12f, 1.0f}}};
static std::vector<std::string> TintNames() { std::vector<std::string> v; for (const auto& t : kTint) v.push_back(t.name); return v; }
int TintOf(const char* id) { const Feature* f = W8F(id); return f ? std::clamp(f->i, 0, static_cast<int>(std::size(kTint)) - 1) : 0; }
float wcNow_[6] = {}; float wcOn_ = 0;
template <class Put> void W8Sky(const Put& put) {
    const int sea = TintOf("sky.wsea"), swamp = TintOf("sky.wswamp"), lake = TintOf("sky.wlake");
    const bool inSwamp = seaSwamp_, inLake = seaOwn_ && !seaSwamp_;
    const int c = inSwamp ? swamp : inLake ? lake : sea;
    const Feature* m = W8F(inSwamp ? "sky.wswampmurk" : inLake ? "sky.wlakemurk" : "sky.wseamurk");
    const float go = 1.0f - std::exp(-2.0f * std::clamp(ctx_.dt, 0.0f, 0.2f));
    if (c > 0) {
        const float murk = 0.01f * std::pow(10.0f, static_cast<float>(m ? m->i : 50) / 50.0f);
        float to[6];
        for (int i = 0; i < 3; ++i) { const float x = kTint[c].c[i]; to[i] = 55.0f * x * x * murk, to[3 + i] = (0.4f + 100.0f * (1.0f - x) * (1.0f - x)) * murk; }
        for (int i = 0; i < 6; ++i) wcNow_[i] = wcOn_ < 0.02f ? to[i] : wcNow_[i] + (to[i] - wcNow_[i]) * go;
        wcOn_ += (1.0f - wcOn_) * go;
        if (wcOn_ > 0.995f) wcOn_ = 1.0f;
    } else { wcOn_ -= wcOn_ * go; if (wcOn_ < 0.01f) wcOn_ = 0; }
    if (wcOn_ > 0) { put(1284, skyhook::kSet, wcOn_); for (int i = 0; i < 6; ++i) put(1285 + i, skyhook::kSet, wcNow_[i]); }
    const auto tint = [&](const char* id, std::initializer_list<int> firsts, float power, std::uint64_t op) {
        const int t = TintOf(id);
        if (t <= 0) return;
        for (const int f : firsts) for (int i = 0; i < 3; ++i) put(f + i, op, std::max(0.02f, kTint[t].c[i]) * power);
    };
    tint("sky.csky", {436}, 1.5f, skyhook::kTimes);
    tint("sky.csun", {433}, 1.5f, skyhook::kTimes);
    tint("sky.clight", {0}, 1.0f, skyhook::kSet);
    tint("sky.ccloud", {579, 584}, 1.4f, skyhook::kTimes);
    tint("sky.cmoon", {467}, 1.4f, skyhook::kTimes);
    tint("sky.cnight", {454}, 1.0f, skyhook::kSet);
    if (const Feature* f = W8F("sky.sunsize"); f && std::fabs(f->f - 1.0f) > 0.001f) put(459, skyhook::kTimes, f->f);
    if (W8On("sky.hidesun")) put(461, skyhook::kSet, 0.0f);
}
void W8SkyNormal() {
    for (Feature& f : features_) if (f.id.rfind("sky.", 0) == 0 && f.kind != Kind::Toggle && f.kind != Kind::Int && f.kind != Kind::Float && f.kind != Kind::Action) f.i = 0;
    for (const char* id : {"sky.wseamurk", "sky.wswampmurk", "sky.wlakemurk"}) if (Feature* f = W8F(id)) f->i = 50;
    if (Feature* f = W8F("sky.hidesun")) f->on = false;
}
void W8SkyRows() {
    using C = Category;
    const auto none = [this](Ctx&, Feature&) { SkyAsk(); };
    const auto murk = [&](const char* id, const char* label) { Int(C::Weather, id, label, {}, 50, 0, 100, 5, none); };
    ChoiceList(C::Weather, "sky.wsea", "Sea and city water: colour", {}, TintNames(), none);
    murk("sky.wseamurk", "Sea and city water: how murky");
    ChoiceList(C::Weather, "sky.wswamp", "Swamp water: colour", {}, TintNames(), none);
    murk("sky.wswampmurk", "Swamp water: how murky");
    ChoiceList(C::Weather, "sky.wlake", "Lakes, rivers and marshes: colour", {}, TintNames(), none);
    murk("sky.wlakemurk", "Lakes, rivers and marshes: how murky");
    ChoiceList(C::Weather, "sky.csky", "Sky colour", {}, TintNames(), none);
    ChoiceList(C::Weather, "sky.csun", "Colour round the sun", {}, TintNames(), none);
    ChoiceList(C::Weather, "sky.clight", "Sunlight and moonlight on the world", {}, TintNames(), none);
    ChoiceList(C::Weather, "sky.ccloud", "Cloud colour", {}, TintNames(), none);
    ChoiceList(C::Weather, "sky.cmoon", "Moon colour", {}, TintNames(), none);
    ChoiceList(C::Weather, "sky.cnight", "Night sky glow", {}, TintNames(), none);
    Float(C::Weather, "sky.sunsize", "Sun size", {}, 1.0f, 0.2f, 10.0f, 0.2f, none);
    Toggle(C::Weather, "sky.hidesun", "Hide the sun", {}, Hold::None, none);
}
void W8Rows() {
    using C = Category;
    const auto none = [](Ctx&, Feature&) {};
    Int(C::Vehicle, "auto.speed", "Autopilot speed (km/h)", {}, 80, 20, 300, 10, none);
    Toggle(C::Vehicle, "auto.skip", "Autopilot skips red lights and overtakes", {}, Hold::None, none).on = true;
    Toggle(C::Vehicle, "w8.route", "Arrows on the road to your waypoint", {"IS_WAYPOINT_ACTIVE"}, Hold::None, none);
    std::vector<std::string> road = {"Same as the minimap"};
    for (int i = 0; i < routearrows::kColourCount; ++i) road.push_back(routearrows::kColours[i]);
    ChoiceList(C::Vehicle, "w8.routecol", "Arrows: colour", {}, road, none);
    Float(C::Vehicle, "w8.routesize", "Arrows: size", {}, routearrows::kSizeOwn, routearrows::kSizeLeast, routearrows::kSizeMost, 0.5f, none);
    Int(C::Vehicle, "w8.routeopacity", "Arrows: see-through (%)", {}, 0, 0, 80, 10, none);
    Int(C::Vehicle, "w8.vsize", "Vehicle size (%, 100 = normal)", {}, 100, 10, 200, 5, none);
    ChoiceList(C::Vehicle, "w8.drivecam", "Driving camera", {}, {"The game's own", "Low chase", "Far chase", "Chopper", "Drone", "From above", "Bonnet", "Wheel", "Looking back", "Side", "Scooter"}, none);
    Toggle(C::Vehicle, "w8.noidle", "No idle camera", {"IS_CINEMATIC_IDLE_CAM_RENDERING"}, Hold::None, none);
    Action(C::Weapons, "w8.throwgun", "Throw the gun in your hands", {"SET_CURRENT_PED_WEAPON"}, [this](Ctx&, Feature&) { ThrowGun(); });
    Toggle(C::Weapons, "w8.throwkey", "Throw it with G (G again calls it back)", {}, Hold::None, none);
    ChoiceList(C::Weapons, "w8.throwback", "After the throw", {}, {"It comes back to your hand", "It stays there until you get it"}, none);
    Toggle(C::Weapons, "w8.portal", "Portal gun (shoot twice: blue, then orange)", {"IS_PED_SHOOTING", "SET_ENTITY_COORDS_NO_OFFSET"}, Hold::None, none);
    Action(C::Weapons, "w8.portala", "Put the blue portal where you look", {}, [this](Ctx&, Feature&) { if (Feature* f = W8F("w8.portal")) f->on = true; PortalPut(0); });
    Action(C::Weapons, "w8.portalb", "Put the orange portal where you look", {}, [this](Ctx&, Feature&) { if (Feature* f = W8F("w8.portal")) f->on = true; PortalPut(1); });
    Action(C::Weapons, "w8.portaloff", "Remove both portals", {}, [this](Ctx&, Feature&) { po_[0].on = po_[1].on = false, poNext_ = 0; });
    Toggle(C::World, "w8.tornado", "Tornado", {"SET_ENTITY_VELOCITY"}, Hold::None, none);
    Int(C::World, "w8.tornadopower", "Tornado: strength", {}, 5, 1, 10, 1, none);
    Action(C::World, "w8.quake", "Earthquake", {"SHAKE_GAMEPLAY_CAM", "SET_ENTITY_VELOCITY"}, [this](Ctx&, Feature&) { QuakeStart(); });
    Int(C::World, "w8.quakepower", "Earthquake: strength", {}, 5, 1, 10, 1, none);
    Int(C::World, "w8.quaketime", "Earthquake: seconds", {}, 15, 5, 60, 5, none);
    Action(C::World, "w8.orbital", "Orbital strike where you look", {}, [this](Ctx&, Feature&) { OrbitalStrike(); });
    Toggle(C::World, "w8.vault", "Bank vaults open when you come near", {}, Hold::None, none);
    Toggle(C::World, "w8.vaultquiet", "No bank alarm", {}, Hold::None, none);
    std::vector<std::string> names;
    for (const PetKind& p : kPets) names.push_back(p.name);
    ChoiceList(C::World, "w8.pet", "Which pet", {}, names, none);
    Action(C::World, "w8.petcall", "Call this pet", {"TASK_FOLLOW_TO_OFFSET_OF_ENTITY"}, [this](Ctx& c, Feature&) {
        if (w8Pets_.size() >= 6) { WswSay("6 PETS IS THE MOST", 2000); return; }
        EnsurePedNames();
        const Feature* f = W8F("w8.pet");
        ptKind_ = std::clamp(f ? f->i : 0, 0, static_cast<int>(std::size(kPets)) - 1);
        const ModelKey m = PedKey(kPets[ptKind_].model);
        if (!m || !ModelQuery("IS_MODEL_A_PED", m)) { WswSay("PET: NOT IN THIS GAME, PICK ANOTHER", 2500); return; }
        ptWant_ = m, ptBefore_ = lastSpawned_, ptUntil_ = GetTickCount64() + 15000;
        SpawnPed(c, m);
    });
    Action(C::World, "w8.petfollow", "Pets: follow me", {}, [this](Ctx&, Feature&) { PetOrder(0); });
    Action(C::World, "w8.petsit", "Pets: sit", {}, [this](Ctx&, Feature&) { PetOrder(1); });
    Action(C::World, "w8.petstay", "Pets: stay here", {}, [this](Ctx&, Feature&) { PetOrder(2); });
    Action(C::World, "w8.petattack", "Pets: attack the one I look at", {}, [this](Ctx&, Feature&) { PetAttack(); });
    Action(C::World, "w8.pethome", "Pets: go home", {}, [this](Ctx&, Feature&) {
        for (Pet& p : w8Pets_) if (A::DOES_ENTITY_EXIST(p.r)) InvSet(p.r, false), W8Away(p.r, 0);
        w8Pets_.clear();
    });
    Toggle(C::World, "w8.petguard", "Pets defend you", {}, Hold::None, none).on = true;
    Toggle(C::World, "w8.petgod", "Pets can't be hurt", {}, Hold::None, none).on = true;
}
void W8Tick() {
    const std::uint64_t now = GetTickCount64();
    W8PushTick(now);
    W8GoneTick(now), AutoTick(now), SizeTick(), DriveCamTick(now);
    TornadoTick(now), QuakeTick(now), OrbitalTick(now), W8ShotTick(now), VaultTick(now);
    ThrowTick(now), PortalTick(now), PetTick(now), RouteTick(now);
}
