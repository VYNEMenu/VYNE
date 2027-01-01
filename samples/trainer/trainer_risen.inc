struct Risen { Ref r; int step; std::uint64_t due; int mode = 0; std::uint64_t given = 0; int said = 0; std::uint64_t growl = 0; int fx = 0; };
std::vector<Risen> risen_;
std::vector<Ref> risenDone_;
bool risenSaid_ = false;
std::uint64_t risenAsked_ = 0;
static constexpr unsigned kRisenDict = vicat::Joaat("gameplay@ai_getup@possessed_corpse@enter@to_normal@idle");
bool RisenOk(const Ref& r) {
    if (A::IS_PED_A_PLAYER(r) || IsGuard(r) || A::IS_ENTITY_DEAD(r) || !A::IS_PED_HUMAN(r) || A::IS_PED_IN_ANY_VEHICLE(r, false, false, false) || A::IS_PED_RAGDOLL(r)) return false;
    return !(exists_("VI_GET_SECONDARY_PLAYER_PED") && Same(r, A::VI_GET_SECONDARY_PLAYER_PED()));
}
static constexpr unsigned kPossessed = vicat::Joaat("possessed_corpse");
static constexpr unsigned kRitualFx = vicat::Joaat("scr_ie_hauwh");
unsigned demonBank_ = 0; bool demonBankMade_ = false, demonSaid_ = false, fliesSaid_ = false;
std::vector<std::pair<unsigned, std::uint64_t>> demonSounds_;
static std::uint64_t Fbits(float f) { unsigned u; std::memcpy(&u, &f, 4); return u; }
bool ZombiesRun() { const Feature* f = Find("mny.zombierun"); return f && f->on; }
void Possess(const Ref& p) {
    if (shvi::native_exists("_0x485DD97F8E207DDE")) RawNative("_0x485DD97F8E207DDE", {p.lo, p.hi, 512});
    if (shvi::native_exists("_0xD4284D0DB6C62766")) RawNative("_0xD4284D0DB6C62766", {p.lo, p.hi, 2});
    A::_SET_PED_BLACKBOARD_HASH(p, static_cast<std::int32_t>(0x2AA950C7u), static_cast<std::int32_t>(kPossessed), -1);
    A::_SET_PED_DESIRED_LOCO_MOTION_TYPE(p, static_cast<std::int32_t>(kPossessed));
    A::_SET_PED_BRAWLING_STYLE(p, 0xB50D4995u);
    A::APPLY_PED_DAMAGE_PACK(p, 0x854DA60Eu, 0.0f, 1.0f);
    if (!ZombiesRun()) A::SET_PED_MAX_MOVE_BLEND_RATIO(p, 0.15f);
}
void Unpossess(const Ref& p) {
    A::_REMOVE_PED_BLACKBOARD_HASH(p, static_cast<std::int32_t>(0x2AA950C7u));
    A::_CLEAR_PED_DESIRED_LOCO_MOTION_TYPE(p);
    A::_PED_CLEAR_LOCO_MOTION(p);
    if (shvi::native_exists("_0x213B0A1D34B279B2")) RawNative("_0x213B0A1D34B279B2", {p.lo, p.hi});
    if (shvi::native_exists("_0x1634B203627201D2")) RawNative("_0x1634B203627201D2", {p.lo, p.hi});
    if (shvi::native_exists("_0xD4284D0DB6C62766")) RawNative("_0xD4284D0DB6C62766", {p.lo, p.hi, 0});
}
bool DemonSound(const Ref& p) {
    for (const char* n : {"_0x75974C32670BA685", "_0xA8423A60990371F0", "_0x89AAC13D88289B4E", "_0xEA8BDD2E7DA931BA", "_0x8EC3AB43B3C128B2", "_0x06400395719392FD"})
        if (!shvi::native_exists(n)) return false;
    if (!demonBankMade_) {
        demonBankMade_ = true;
        demonBank_ = static_cast<unsigned>(RawNative("_0x75974C32670BA685", {0x82B426C5u, 0})[0]);
        if (demonBank_ < 40) RawNative("_0xA8423A60990371F0", {demonBank_});
        Log("trainer: zombies: demon sound bank " + std::to_string(static_cast<int>(demonBank_)));
    }
    if (demonBank_ >= 40 || demonSounds_.size() >= 6 || !(RawNative("_0x89AAC13D88289B4E", {demonBank_})[0] & 0xFF)) return false;
    alignas(16) unsigned char onRaw[0x50] = {}, howRaw[0x70] = {};
    unsigned char *on = onRaw + 8, *how = howRaw + 8;
    const int one = 1;
    std::memcpy(on + 0x08, &p.lo, 8), std::memcpy(on + 0x10, &p.hi, 8), std::memcpy(on + 0x18, &one, 4);
    std::memcpy(how + 0x08, &one, 4), std::memcpy(how + 0x0C, &p.lo, 8), std::memcpy(how + 0x14, &p.hi, 8);
    how[0x40] = 1, std::memcpy(how + 0x44, &one, 4);
    const unsigned snd = static_cast<unsigned>(RawNative("_0xEA8BDD2E7DA931BA", {demonBank_, 0x5BEA8766u, reinterpret_cast<std::uint64_t>(on)})[0]);
    if (snd >= 100) return false;
    RawNative("_0x8EC3AB43B3C128B2", {snd, reinterpret_cast<std::uint64_t>(how)});
    demonSounds_.push_back({snd, GetTickCount64() + 6000});
    if (!demonSaid_) demonSaid_ = true, Log("trainer: zombies: first demon sound, handle " + std::to_string(snd));
    return true;
}
void DemonSoundsTidy(bool all) {
    const std::uint64_t now = GetTickCount64();
    for (std::size_t i = demonSounds_.size(); i-- > 0;)
        if (all || now >= demonSounds_[i].second) RawNative("_0x06400395719392FD", {demonSounds_[i].first}), demonSounds_.erase(demonSounds_.begin() + static_cast<std::ptrdiff_t>(i));
}
static void TakeIt(const Ref& r, bool a, bool b) { if (FxOwner()) A::SET_ENTITY_AS_MISSION_ENTITY(r, a, b); }
static bool FxOwner() {
    __try { return mny::Base() && mny::Fn<std::uint64_t(*)()>(0xa54d90)() != 0; } __except (1) { return false; }
}
struct FxGone { int fx; int tries; };
std::vector<FxGone> fxGone_;
void FxGoneTick() {
    if (fxGone_.empty() || !FxOwner()) return;
    FxGone& g = fxGone_.back();
    if (++g.tries > 5 || !(RawNative("DOES_PARTICLE_FX_LOOPED_EXIST", {static_cast<std::uint64_t>(g.fx)})[0] & 0xFF)) {
        Log("trainer: flies " + std::to_string(g.fx) + (g.tries > 5 ? " would not go" : g.tries > 1 ? " removed" : " were gone already"));
        fxGone_.pop_back();
        return;
    }
    A::REMOVE_PARTICLE_FX(g.fx, true);
}
void FliesOff(Risen& z) {
    if (z.fx > 0) fxGone_.push_back({z.fx, 0});
    z.fx = 0;
}
int Flies(const Ref& p) {
    if (!FxOwner()) return 0;
    if (!shvi::native_exists("_0x4F8D9BFB6F7973B3")) return 0;
    A::REQUEST_NAMED_PTFX_ASSET(kRitualFx);
    if (!(RawNative("HAS_NAMED_PTFX_ASSET_LOADED", {kRitualFx})[0] & 0xFF)) return 0;
    const std::uint64_t bone = static_cast<std::uint32_t>(RawNative("GET_PED_BONE_INDEX", {p.lo, p.hi, 0})[0]);
    A::USE_PARTICLE_FX_ASSET(static_cast<std::int32_t>(kRitualFx));
    const int fx = static_cast<int>(RawNative("_0x4F8D9BFB6F7973B3", {vicat::Joaat("scr_ie_hauwh_blackflies_person_looping"), p.lo, p.hi, bone, 0, 0, 0, 0, Fbits(1.0f), 0, 0, 0, 1, 0})[0]);
    if (fx > 0) {
        A::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, static_cast<std::int32_t>(vicat::Joaat("density")), 0.4f, true);
        A::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, static_cast<std::int32_t>(vicat::Joaat("calm")), 0.75f, true);
    }
    if (!fliesSaid_) fliesSaid_ = true, Log("trainer: zombies: black flies " + std::to_string(fx));
    return fx > 0 ? fx : -1;
}
static constexpr unsigned kPossessScreen = 0x4C055CABu;
bool meOn_ = false, meScreen_ = false;
Ref mePed_{};
int meFx_ = 0;
std::uint64_t meNext_ = 0, meVoice_ = 0;
void MePossessScreen(bool on) {
    if (on == meScreen_) return;
    const char* n = on ? "_0x4750A74C6472A2B3" : "_0x03A0BBFA38903B3D";
    if (shvi::native_exists(n)) RawNative(n, {kPossessScreen});
    meScreen_ = on;
}
void MePossessOff() {
    if (!meOn_) return;
    meOn_ = false;
    MePossessScreen(false);
    if (A::DOES_ENTITY_EXIST(mePed_)) {
        A::_REMOVE_PED_BLACKBOARD_HASH(mePed_, static_cast<std::int32_t>(0x2AA950C7u));
        A::_CLEAR_PED_DESIRED_LOCO_MOTION_TYPE(mePed_);
        A::_PED_CLEAR_LOCO_MOTION(mePed_);
        A::STOP_PED_SPEAKING(mePed_, false);
        A::CLEAR_PED_BLOOD_DAMAGE(mePed_);
    }
    if (meFx_ > 0) fxGone_.push_back({meFx_, 0});
    meFx_ = 0;
    Log("trainer: possessed: you are yourself again");
}
void MePossessTick() {
    FxGoneTick();
    const Feature* f = Find("player.possessed");
    if (!f || !f->on || !Valid(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped)) { MePossessOff(); return; }
    if (meOn_ && !Same(mePed_, ctx_.ped)) MePossessOff();
    const std::uint64_t now = GetTickCount64();
    if (!meOn_) {
        meOn_ = true, mePed_ = ctx_.ped, meNext_ = now + 1500, meVoice_ = now + 600, meFx_ = 0;
        const unsigned walk = mny::ZombieWalk(mny::Ptr(mePed_), true);
        A::_SET_PED_BLACKBOARD_HASH(mePed_, static_cast<std::int32_t>(0x2AA950C7u), static_cast<std::int32_t>(walk == 1 ? kPossessed : 0x2764EE9Cu), -1);
        if (walk) A::_SET_PED_DESIRED_LOCO_MOTION_TYPE(mePed_, static_cast<std::int32_t>(walk == 1 ? kPossessed : vicat::Joaat("possessed")));
        A::APPLY_PED_DAMAGE_PACK(mePed_, 0x854DA60Eu, 0.0f, 1.0f);
        A::STOP_PED_SPEAKING(mePed_, true);
        Log("trainer: possessed: on you, walk " + std::to_string(walk) + " (2 = the main characters' own, 1 = the corpse one, 0 = this body has none)");
        return;
    }
    if (!meFx_ && now >= meNext_) meFx_ = Flies(mePed_), meNext_ = now + 1000;
    if (now >= meVoice_) meVoice_ = now + (DemonSound(mePed_) ? 4000 + std::rand() % 5000 : 1000);
    const Feature* s = Find("player.possessedscreen");
    MePossessScreen(s && s->on);
}
void RisenDrop(std::size_t i) {
    FliesOff(risen_[i]);
    risen_.erase(risen_.begin() + static_cast<std::ptrdiff_t>(i));
}
void RisenAdd(const Ctx& c) {
    const std::uint64_t now = GetTickCount64();
    if (!risenAsked_) risenAsked_ = now;
    const bool clips = mny::ClipDictReady(kRisenDict);
    if (risen_.size() >= 14 || (!clips && now - risenAsked_ < 5000)) return;
    if (risenDone_.size() > 400) risenDone_.erase(risenDone_.begin(), risenDone_.begin() + 200);
    const Feature* fall = Find("mny.zombierise");
    for (const Ref& r : Nearby(c, SHVI_ENTITY_PED, 60.0f, true)) {
        if (std::any_of(risenDone_.begin(), risenDone_.end(), [&](const Ref& q) { return Same(q, r); }) || !RisenOk(r)) continue;
        risenDone_.push_back(r);
        if (clips && fall && fall->on) {
            static constexpr struct { unsigned clip, ms; } k[] = {{vicat::Joaat("normal_get_up_demon"), 2900}, {vicat::Joaat("on_belly_get_up_demon"), 2133},
                                                                  {vicat::Joaat("demon_get_up_action_demon"), 3900}};
            const auto& a = k[std::rand() % 3];
            A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(r, true);
            if (mny::PlayAnim(mny::Ptr(r), kRisenDict, a.clip, false, false, false)) {
                if (!risenSaid_) risenSaid_ = true, Log("trainer: zombies: the first one goes down and gets up");
                risen_.push_back({r, 1, now + a.ms - 150});
                return;
            }
        }
        MnyHostile(r, true);
        risen_.push_back({r, 2, now + 100});
        return;
    }
}
void RisenTick() {
    const std::uint64_t now = GetTickCount64();
    if (!demonSounds_.empty()) DemonSoundsTidy(false);
    if (risen_.empty()) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    for (std::size_t i = 0; i < risen_.size(); ++i) {
        Risen& z = risen_[i];
        if (now < z.due) continue;
        if (!A::DOES_ENTITY_EXIST(z.r) || A::IS_ENTITY_DEAD(z.r) || Dist2(A::GET_ENTITY_COORDS(z.r, false), me) > 130.0f * 130.0f) {
            if (risenLines_ < 60) ++risenLines_, Log(std::string("trainer: zombies: one ") + (!A::DOES_ENTITY_EXIST(z.r) ? "is gone" : !A::IS_ENTITY_DEAD(z.r) ? "is too far" : A::IS_ENTITY_ON_FIRE(z.r) ? "burned to death" : "was killed"));
            RisenDrop(i);
            return;
        }
        if (A::IS_PED_RAGDOLL(z.r)) { z.due = now + 500; continue; }
        if (z.step == 1) {
            z.step = 2, z.due = now + 100;
            MnyHostile(z.r, true);
            return;
        }
        z.due = now + 500;
        const float d2 = Dist2(A::GET_ENTITY_COORDS(z.r, false), me);
        const bool fights = A::IS_PED_IN_COMBAT(z.r, ctx_.ped);
        if (z.said < 4 && risenLines_ < 40) {
            ++z.said, ++risenLines_;
            char t[160];
            std::snprintf(t, sizeof t, "trainer: zombies: %llX is %.1f m away, %s, fighting: %s", static_cast<unsigned long long>(z.r.lo), std::sqrt(d2),
                          z.mode == 0 ? "no order yet" : z.mode == 1 ? "coming to you" : "hitting", fights ? "yes" : "no");
            Log(t);
        }
        if (z.fx > 0 && d2 > 25.0f * 25.0f) FliesOff(z);
        if (!z.fx && d2 < 15.0f * 15.0f && std::count_if(risen_.begin(), risen_.end(), [](const Risen& q) { return q.fx > 0; }) < 3) z.fx = Flies(z.r);
        if (now >= z.growl) { if (z.growl && !DemonSound(z.r)) z.growl = now + 1000; else z.growl = now + 2500 + std::rand() % 3500; }
        const int want = d2 < 3.0f * 3.0f || (z.mode == 2 && d2 < 6.0f * 6.0f) ? 2 : 1;
        if (want == z.mode && now - z.given < (want == 1 ? 6000u : 2500u)) continue;
        if (want == 2 && z.mode == 2 && fights) { z.given = now; continue; }
        z.mode = want, z.given = now;
        if (want == 2) MnyFight(z.r);
        else {
            A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(z.r, true);
            if (ZombiesRun()) A::TASK_GO_TO_ENTITY(z.r, ctx_.ped, -1, 1.0f, 2.0f);
            else A::TASK_GO_TO_ENTITY(z.r, ctx_.ped, -1, 0.1f, 0.15f);
            A::SET_PED_KEEP_TASK(z.r, true);
        }
        return;
    }
}
int risenLines_ = 0;
void RisenStop() {
    DemonSoundsTidy(true);
    for (Risen& z : risen_) FliesOff(z);
    for (const Risen& z : risen_) if (A::DOES_ENTITY_EXIST(z.r) && !A::IS_ENTITY_DEAD(z.r)) Unpossess(z.r);
    for (const Risen& z : risen_)
        if (A::DOES_ENTITY_EXIST(z.r) && !A::IS_ENTITY_DEAD(z.r)) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(z.r, false), A::STOP_PED_SPEAKING(z.r, false), A::DISABLE_PED_PAIN_AUDIO(z.r, false), A::CLEAR_PED_TASKS(z.r, false, false);
    risen_.clear(), risenDone_.clear(), risenAsked_ = 0;
}
std::uint64_t deadUntil_ = 0, deadNext_ = 0; int deadWere_ = 0;
std::vector<Ref> DeadNear() {
    std::vector<Ref> v;
    for (const Ref& r : Nearby(ctx_, SHVI_ENTITY_PED, 400.0f, true)) if (A::IS_ENTITY_DEAD(r) && !A::IS_PED_A_PLAYER(r)) v.push_back(r);
    return v;
}
void ClearDead() {
    if (!shvi::native_exists("_0x13EF4B1E67AE2185")) { flash_ = "NOT IN THIS GAME BUILD", flashUntil_ = GetTickCount64() + 2500; return; }
    deadWere_ = static_cast<int>(DeadNear().size());
    if (!deadWere_) { flash_ = "NO DEAD BODIES AROUND", flashUntil_ = GetTickCount64() + 2500; return; }
    deadNext_ = 0, deadUntil_ = GetTickCount64() + 6000;
}
void ClearDeadTick() {
    const std::uint64_t now = GetTickCount64();
    if (!deadUntil_ || now < deadNext_) return;
    deadNext_ = now + 150;
    const std::vector<Ref> dead = DeadNear();
    if (dead.empty() || now >= deadUntil_) {
        deadUntil_ = 0;
        int story = 0;
        for (const Ref& r : dead) story += A::IS_ENTITY_A_MISSION_ENTITY(r) ? 1 : 0;
        const int left = static_cast<int>(dead.size()), gone = std::max(0, deadWere_ - left);
        Log("trainer: clear dead: " + std::to_string(deadWere_) + " bodies, " + std::to_string(left) + " left (" + std::to_string(story) + " belong to a script)");
        flash_ = "CLEARED " + std::to_string(gone) + " OF " + std::to_string(deadWere_) + " BODIES", flashUntil_ = now + 2500;
        return;
    }
    const bool late = now + 3500 >= deadUntil_, story = !storyController_;
    static bool turn = false;
    turn = !turn;
    std::vector<Vec3> alive;
    if (late) for (const Ref& r : Nearby(ctx_, SHVI_ENTITY_PED, 400.0f, false)) if (!A::IS_ENTITY_DEAD(r)) alive.push_back(A::GET_ENTITY_COORDS(r, false));
    int done = 0;
    static std::size_t from = 0;
    for (std::size_t k = 0; k < dead.size() && done < 6; ++k) {
        const Ref r = dead[(from + k) % dead.size()];
        const Vec3 at = A::GET_ENTITY_COORDS(r, false);
        if (A::IS_ENTITY_A_MISSION_ENTITY(r)) { Ref d = r; A::DELETE_PED(shvi_p2u(&d)); if (!story) continue; }
        RawNative("_0x13EF4B1E67AE2185", {Fbits(at.x) | Fbits(at.y) << 32, Fbits(at.z), Fbits(1.5f), 0, story && turn ? 1ull : 0ull, 1});
        if (late && !A::IS_ENTITY_A_MISSION_ENTITY(r) && std::none_of(alive.begin(), alive.end(), [&](const Vec3& q) { return Dist2(q, at) < 9.0f; }))
            A::CLEAR_AREA(at, 1.0f, 0x00440000);
        ++done;
    }
    from += 6;
}
std::uint64_t pedsAt_ = 0; int pedsWere_ = 0; float pedsR_ = 0;
int PedsNear(float r) {
    int n = 0;
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, r, true)) n += A::IS_PED_A_PLAYER(p) ? 0 : 1;
    return n;
}
void ClearPeds() {
    pedsR_ = std::max(Find("world.radius")->f, 100.0f);
    pedsWere_ = PedsNear(pedsR_);
    for (Ref p : Nearby(ctx_, SHVI_ENTITY_PED, pedsR_, true))
        if (A::IS_ENTITY_A_MISSION_ENTITY(p) && !A::IS_PED_A_PLAYER(p)) A::DELETE_PED(shvi_p2u(&p));
    A::CLEAR_AREA(A::GET_ENTITY_COORDS(ctx_.ped, true), pedsR_, 0x00440000);
    pedsAt_ = GetTickCount64() + 700;
}
void ClearPedsTick() {
    if (!pedsAt_ || GetTickCount64() < pedsAt_) return;
    pedsAt_ = 0;
    const int left = PedsNear(pedsR_);
    Log("trainer: clear peds: " + std::to_string(pedsWere_) + " within " + std::to_string(static_cast<int>(pedsR_)) + " m, " + std::to_string(left) + " left");
    flash_ = "CLEARED " + std::to_string(std::max(0, pedsWere_ - left)) + " OF " + std::to_string(pedsWere_) + " PEOPLE", flashUntil_ = GetTickCount64() + 2500;
}
std::uint64_t carsAt_ = 0; int carsWere_ = 0; float carsR_ = 0;
int CarsNear(float r) { return static_cast<int>(Nearby(ctx_, SHVI_ENTITY_VEHICLE, r, true).size()); }
void ClearCars() {
    carsR_ = std::max(Find("world.radius")->f, 100.0f);
    carsWere_ = CarsNear(carsR_);
    A::CLEAR_AREA(A::GET_ENTITY_COORDS(ctx_.ped, true), carsR_, 0x0B5C0583);
    if (shvi::native_exists("_0xDDC1721536129101")) RawNative("_0xDDC1721536129101", {});
    carsAt_ = GetTickCount64() + 700;
}
struct { Ref car{}; std::uint64_t at = 0, end = 0; int tries = 0; bool quiet = false; } delCar_;
void OutOfCar() {
    if (exists_("_WARP_PED_OUT_OF_VEHICLE") && exists_("CLEAR_PED_TASKS")) A::CLEAR_PED_TASKS(ctx_.ped, true, false), A::_WARP_PED_OUT_OF_VEHICLE(ctx_.ped);
    else if (exists_("CLEAR_PED_TASKS_IMMEDIATELY")) A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, true);
}
void DelCar(const Ref& v) {
    if (!Valid(v)) return;
    delCar_ = {}, delCar_.car = v, delCar_.at = GetTickCount64() + 150, delCar_.end = GetTickCount64() + 8000;
    if (ctx_.inVehicle && Same(ctx_.veh, v)) OutOfCar(), delCar_.at += 850;
}
void DelCarTick() {
    const std::uint64_t now = GetTickCount64();
    if (!delCar_.at || now < delCar_.at) return;
    const auto over = [&](const char* log, const char* say) { Log(std::string("trainer: delete vehicle: ") + log + ", tries " + std::to_string(delCar_.tries)); if (!delCar_.quiet) flash_ = say, flashUntil_ = GetTickCount64() + 2500; delCar_ = {}; };
    if (!A::DOES_ENTITY_EXIST(delCar_.car)) { over("gone", "VEHICLE DELETED"); return; }
    if (now > delCar_.end) { over(ctx_.inVehicle && Same(ctx_.veh, delCar_.car) ? "still in the seat" : "the game kept it", "THE GAME DID NOT DELETE THIS VEHICLE"); return; }
    if (!Valid(ctx_.ped) || !exists_("SET_ENTITY_AS_MISSION_ENTITY") || !exists_("DELETE_VEHICLE")) return;
    if (ctx_.inVehicle && Same(ctx_.veh, delCar_.car)) {
        OutOfCar();
        delCar_.at = now + 1000;
        return;
    }
    if (!FxOwner()) return;
    ++delCar_.tries, delCar_.at = now + 300;
    TakeIt(delCar_.car, true, true);
    alignas(16) Ref v = delCar_.car;
    A::DELETE_VEHICLE(shvi_p2u(&v));
}
void ClearCarsTick() {
    DelCarTick();
    if (!carsAt_ || GetTickCount64() < carsAt_) return;
    carsAt_ = 0;
    const int left = CarsNear(carsR_);
    Log("trainer: clear cars: " + std::to_string(carsWere_) + " within " + std::to_string(static_cast<int>(carsR_)) + " m, " + std::to_string(left) + " left");
    flash_ = "CLEARED " + std::to_string(std::max(0, carsWere_ - left)) + " OF " + std::to_string(carsWere_) + " CARS", flashUntil_ = GetTickCount64() + 2500;
}
