struct FtItem { Ref r{}, twin{}; bool timed = false; unsigned long long obj = 0; unsigned id = 0; std::uint32_t gun = 0; std::uint64_t born = 0, gone = 0; Vec3 at{}; double t = 0; bool rest = false, seen = false; int bounce = 0; };
std::vector<FtItem> ftOut_List_;
int ftTook_ = 0, ftSaid_ = 0, ftDidBurst_ = 0, ftDidStick_ = 0, ftDidGame_ = 0;
std::uint64_t ftLogAt_ = 0;
enum { FTK_BURST, FTK_STICK, FTK_TIMER, FTK_LOOSE };
struct FtKind { int how, boom; float scale; unsigned fuse; };
static FtKind FtKindOf(std::uint32_t gun) {
    switch (gun) {
    case 0x517AB3F0u: return {FTK_BURST, 2, 1.0f, 0};
    case 0x25EAE03Cu: return {FTK_STICK, 1, 1.0f, 0};
    case 0xC24E18BFu: return {FTK_TIMER, 0, 1.0f, 3200};
    case 0x82ACE2D4u: return {FTK_TIMER, 53, 1.0f, 1800};
    }
    return {FTK_LOOSE, -1, 0.0f, 0};
}
bool FtLook(const Vec3& a, const Vec3& b, const Ref& mine, Vec3* at, Vec3* n, Ref* what) {
    alignas(16) std::int32_t hit[8] = {};
    alignas(16) float e[12] = {}, nn[12] = {};
    alignas(16) std::uint64_t ent[4] = {};
    A::GET_SHAPE_TEST_RESULT(A::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, -1, mine, 7), reinterpret_cast<std::uint64_t>(&hit[0]), reinterpret_cast<std::uint64_t>(&e[0]), reinterpret_cast<std::uint64_t>(&nn[0]), reinterpret_cast<std::uint64_t>(&ent[0]), false);
    if (!hit[0]) return false;
    const float len = std::sqrt(Dist2(a, b)) + 0.5f;
    const auto fits = [&](const Vec3& p) { return std::isfinite(p.x + p.y + p.z) && Dist2(p, a) <= len * len; };
    const Vec3 packed = V(e[0], e[1], e[2]), wide = V(e[0], e[2], e[4]);
    const bool isWide = !fits(packed);
    if (isWide && !fits(wide)) return false;
    *at = isWide ? wide : packed, *n = isWide ? V(nn[0], nn[2], nn[4]) : V(nn[0], nn[1], nn[2]);
    if (const float l = std::sqrt(n->x * n->x + n->y * n->y + n->z * n->z); l > 0.5f && l < 1.5f) *n = Mul(*n, 1.0f / l); else *n = V(0, 0, 1);
    std::memcpy(what, ent, sizeof(Ref));
    if (!Valid(*what) || !A::DOES_ENTITY_EXIST(*what)) *what = Ref{};
    return true;
}
static unsigned FtListId(unsigned long long object) {
    const unsigned long long base = reinterpret_cast<unsigned long long>(mny::Base());
    unsigned long long pool = 0, gens = 0;
    struct { unsigned long long data; std::uint32_t stride, count; } h{};
    std::uint32_t gen = 0;
    if (!base || !vicat::QuietRead(&pool, base + 0xABBE2E8u, 8) || !mny::Ok(pool) || !vicat::QuietRead(&h, pool, 16) || !vicat::QuietRead(&gens, pool + 0x28, 8) || !mny::Ok(gens) || !h.stride || object < h.data) return 0xFFFFFFFFu;
    const unsigned long long i = (object - h.data) / h.stride;
    if (i >= h.count || (object - h.data) % h.stride || !vicat::QuietRead(&gen, gens + 4 * i, 4)) return 0xFFFFFFFFu;
    return static_cast<unsigned>(i) | (gen & 0xFFFE0000u);
}
int ftNo_ = 0, ftLookSaid_ = 0;
void FtShow(const FtItem& i) {
    static const bool can = exists_("SET_ENTITY_ALPHA");
    A::SET_ENTITY_VISIBLE(i.r, true);
    if (can) A::SET_ENTITY_ALPHA(i.r, 255, false);
}
void FtLookLog(const FtItem& i, const char* when) {
    if (ftLookSaid_ >= 16) return;
    std::uint32_t f[2] = {}, a = 0; unsigned long long draw = 0;
    vicat::QuietRead(f, i.obj + 0x30, 8), vicat::QuietRead(&a, i.obj + 0x90, 4), vicat::QuietRead(&draw, i.obj + 0x28, 8);
    char b[180]; std::snprintf(b, sizeof(b), "trainer: thrown item %08X %s: flags %08X %08X, solid %u, model %s", i.gun, when, f[0], f[1], a & 0xFF, draw ? "there" : "MISSING"); Log(b), ++ftLookSaid_;
}
bool FtMine(const Ref& r) const { return std::any_of(ftOut_List_.begin(), ftOut_List_.end(), [&](const FtItem& i) { return Same(i.r, r); }); }
struct FtTwin { Ref r{}; ModelKey model = 0; std::uint64_t at = 0; bool ready = false; };
std::vector<FtTwin> ftSpare_;
std::vector<Ref> ftTrash_;
Ref ftTwinWas_{}, ftTwinPed_{}; ModelKey ftTwinModel_ = 0; std::uint64_t ftTwinAt_ = 0, ftTwinUse_ = 0; int ftTwinBad_ = 0, ftTwinSaid_ = 0;
static bool FtDrawn(const Ref& r) {
    const unsigned long long o = reinterpret_cast<unsigned long long>(shvi::entity_ptr(r));
    unsigned long long draw = 0;
    return o && vicat::QuietRead(&draw, o + 0x28, 8) && draw;
}
void FtOnYou(const Ref& t) {
    A::SET_ENTITY_VISIBLE(t, false), A::SET_ENTITY_COLLISION(t, false, false, false);
    A::ATTACH_ENTITY_TO_ENTITY(t, ctx_.ped, -1, V(0, 0, 0.3f), V(0, 0, 0), false, false, false, false, 2);
}
void FtTwinPut(FtItem& i) {
    const ModelKey m = ModelOf(i.r);
    const auto s = std::find_if(ftSpare_.begin(), ftSpare_.end(), [&](const FtTwin& t) { return t.ready && t.model == m && Valid(t.r) && A::DOES_ENTITY_EXIST(t.r); });
    if (s != ftSpare_.end()) {
        i.twin = s->r, ftSpare_.erase(s);
        A::DETACH_ENTITY(i.twin, false, false);
        A::SET_ENTITY_COLLISION(i.twin, false, false, false);
        A::SET_ENTITY_COORDS_NO_OFFSET(i.twin, A::GET_ENTITY_COORDS(i.r, false), false, false, false, 0.0f);
        A::ATTACH_ENTITY_TO_ENTITY(i.twin, i.r, -1, V(0, 0, 0), V(0, 0, 0), false, false, false, false, 2);
        A::SET_ENTITY_VISIBLE(i.twin, true), A::SET_ENTITY_ALPHA(i.twin, 255, false);
    }
    if (ftTwinSaid_ < 14) ++ftTwinSaid_, Log(!Valid(i.twin) ? "trainer: thrown item: no copy ready to show" : FtDrawn(i.twin) ? "trainer: thrown item: shown by a copy" : "trainer: thrown item: has a copy, but that one has no drawing");
}
void FtTwinBack(FtItem& i) {
    const Ref t = i.twin;
    i.twin = Ref{};
    if (!Valid(t) || !A::DOES_ENTITY_EXIST(t)) return;
    A::DETACH_ENTITY(t, false, false);
    if (ftSpare_.size() < 12 && Valid(ctx_.ped)) FtOnYou(t), ftSpare_.push_back({t, ModelOf(t), GetTickCount64(), true});
    else A::SET_ENTITY_VISIBLE(t, false), ftTrash_.push_back(t);
}
void FtTwinTick(std::uint64_t now, ModelKey want) {
    if (!ftTrash_.empty() && FxOwner()) {
        for (Ref r : ftTrash_) if (Valid(r) && A::DOES_ENTITY_EXIST(r)) A::SET_ENTITY_AS_MISSION_ENTITY(r, true, true), A::DELETE_OBJECT(shvi_p2u(&r));
        ftTrash_.clear();
    }
    if (want) ftTwinUse_ = now;
    const bool body = Valid(ftTwinPed_) && Valid(ctx_.ped) && !Same(ftTwinPed_, ctx_.ped);
    ftTwinPed_ = ctx_.ped;
    std::erase_if(ftSpare_, [&](const FtTwin& t) {
        if (!Valid(t.r) || !A::DOES_ENTITY_EXIST(t.r)) return true;
        if (!body && now < ftTwinUse_ + 30000 && (!want || t.model == want)) return false;
        A::DETACH_ENTITY(t.r, false, false), A::SET_ENTITY_VISIBLE(t.r, false), ftTrash_.push_back(t.r);
        return true;
    });
    for (FtTwin& t : ftSpare_) {
        if (t.ready) continue;
        const bool drawn = FtDrawn(t.r);
        if (!drawn && now < t.at + 3000) continue;
        if (!drawn && ftTwinSaid_ < 14) ++ftTwinSaid_, Log("trainer: thrown item: a copy got no drawing in 3 s");
        t.ready = true, FtOnYou(t.r);
    }
    if (ftTwinModel_) {
        Ref made{};
        const bool ours = (watch_.active && watch_.model == ftTwinModel_) || (retry_.active && retry_.model == ftTwinModel_);
        if (!(watch_.active && watch_.model == ftTwinModel_ && watch_.task && ReadTaskResult(watch_.task, &made)) && !watch_.active && !Same(lastSpawned_, ftTwinWas_) && !FtMine(lastSpawned_)) made = lastSpawned_;
        if (Valid(made) && A::DOES_ENTITY_EXIST(made) && ModelOf(made) == ftTwinModel_) {
            if (watch_.active) EndWatch();
            retry_.active = false;
            lastSpawned_ = ftTwinWas_;
            A::SET_ENTITY_COLLISION(made, false, false, false);
            A::ATTACH_ENTITY_TO_ENTITY(made, ctx_.ped, -1, V(0, 0, 0.3f), V(0, 0, 0), false, false, false, false, 2);
            ftSpare_.push_back({made, ftTwinModel_, now, false});
            ftTwinModel_ = 0, ftTwinBad_ = 0;
        } else if (!ours || now > ftTwinAt_ + 6000) {
            if (watch_.active && watch_.model == ftTwinModel_) EndWatch();
            retry_.active = retry_.active && retry_.model != ftTwinModel_;
            ftTwinModel_ = 0, ftTwinAt_ = now;
            if (++ftTwinBad_ == 5) Log("trainer: thrown item: no copies could be made, 5 tries, again in 20 s");
        }
        return;
    }
    if (ftTwinBad_ >= 5 && now > ftTwinAt_ + 20000) ftTwinBad_ = 0;
    if (!want || ftTwinBad_ >= 5 || ftSpare_.size() >= 12 || watch_.active || retry_.active || propWait_ || hold_.stage || now < ftTwinAt_ + 120) return;
    if (!ModelQuery("HAS_MODEL_LOADED", want)) return;
    Vec3 at = A::GET_ENTITY_COORDS(ctx_.ped, true); at.z -= 2.5f;
    ftTwinWas_ = lastSpawned_, ftTwinModel_ = want, ftTwinAt_ = now;
    SpawnObject(ctx_, want, &at);
}
void FtAway(FtItem& i) {
    if (Valid(i.twin)) FtTwinBack(i);
    if (!i.gone) i.gone = GetTickCount64(), A::SET_ENTITY_VISIBLE(i.r, false), A::FREEZE_ENTITY_POSITION(i.r, true);
    if (!FxOwner()) return;
    A::SET_ENTITY_AS_MISSION_ENTITY(i.r, true, true);
    Ref x = i.r;
    A::DELETE_OBJECT(shvi_p2u(&x));
}
void FtBoom(FtItem& i, const FtKind& k, const Vec3& at) {
    A::ADD_OWNED_EXPLOSION(ctx_.ped, at, k.boom, k.scale, true, false, k.boom == 2 ? 0.05f : 0.4f);
    FtAway(i);
}
void FtFollow() {
    const std::uint64_t now = GetTickCount64();
    for (int have = throwhook::head.load(std::memory_order_acquire); ftTook_ != have; ++ftTook_) {
        const throwhook::Item& n = throwhook::items[ftTook_ & 63];
        shvi_entity_info in{};
        unsigned own = 0;
        FtItem i;
        if (have - ftTook_ > 60 || !vicat::QuietRead(&own, n.object + 0x9C, 4) || own != n.id) continue;
        in.object = reinterpret_cast<void*>(n.object), in.id = FtListId(n.object);
        if (!shvi::world_ref(SHVI_ENTITY_OBJECT, in, &i.r) || !Valid(i.r) || !A::DOES_ENTITY_EXIST(i.r)) { if (++ftNo_ <= 5) Log("trainer: thrown item: could not be followed"); continue; }
        i.obj = n.object, i.id = n.id, i.gun = n.gun, i.born = now, i.at = V(n.at[0], n.at[1], n.at[2]), i.t = AvNow();
        A::SET_ENTITY_COLLISION(i.r, true, true, false);
        FtShow(i), FtTwinPut(i);
        ftOut_List_.push_back(i);
    }
    if (ftOut_List_.empty()) return;
    static const bool can = exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("GET_SHAPE_TEST_RESULT") && exists_("ADD_OWNED_EXPLOSION") && exists_("FREEZE_ENTITY_POSITION");
    if (!can || !Valid(ctx_.ped)) return;
    static const bool boomCall = exists_("_0x2A22DD533106013E");
    static const std::uint32_t kBoom = HashName32("INPUT_DETONATE");
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const bool press = A::IS_CONTROL_PRESSED(0, kBoom) || (!(hkMenu_ && hkMenu_->IsOpen()) && !fc_.on && mny::GameFocused() && (mny::Key(VK_RIGHT) || mny::Key(VK_HOME) || (mny::ReadPad().buttons & 0x0008)));
    if (press && !ftBoomAt_) ftBoomAt_ = now + (boomCall ? 500 : 0);
    const bool all = ftBoomAt_ && now >= ftBoomAt_ && now < ftBoomAt_ + 3000;
    if (ftBoomAt_ && now >= ftBoomAt_ + 100 && !press) ftBoomAt_ = 0;
    int looks = 0, sticks = 0, others = 0, booms = 0;
    for (std::size_t n = 0; n < ftOut_List_.size();) {
        FtItem& i = ftOut_List_[n];
        if (!A::DOES_ENTITY_EXIST(i.r)) { if (Valid(i.twin)) FtTwinBack(i); if (!i.gone) ++ftDidGame_; ftOut_List_.erase(ftOut_List_.begin() + static_cast<std::ptrdiff_t>(n)); continue; }
        ++n;
        if (i.gone) { FtAway(i); continue; }
        if (now < i.born + 1500) FtShow(i);
        else if (!i.seen) i.seen = true, FtLookLog(i, "after 1.5 s");
        const FtKind k = FtKindOf(i.gun);
        (k.how == FTK_STICK ? sticks : others)++;
        const Vec3 p = A::GET_ENTITY_COORDS(i.r, false);
        if (k.how == FTK_STICK && all && booms < 4) { ++booms, FtBoom(i, k, p); continue; }
        if (k.how == FTK_TIMER && now > i.born + k.fuse) { FtBoom(i, k, i.rest ? i.at : p); continue; }
        if (now > i.born + (k.how == FTK_STICK ? 600000u : k.how == FTK_LOOSE ? 60000u : 20000u) || p.z < me.z - 400.0f) { FtAway(i); continue; }
        if (i.rest) continue;
        const double t = AvNow();
        const float dt = static_cast<float>(t - i.t);
        const Vec3 d = V(p.x - i.at.x, p.y - i.at.y, p.z - i.at.z);
        const float far2 = d.x * d.x + d.y * d.y + d.z * d.z;
        if (dt < 0.004f || looks >= 48) continue;
        if (far2 < 0.0004f) {
            i.t = t;
            if (now > i.born + 1500 && ++i.bounce > 40) { if (k.how == FTK_BURST) FtBoom(i, k, p); else i.rest = true; }
            continue;
        }
        ++looks;
        const float len = std::sqrt(far2), more = (len + 0.12f) / len;
        static int fastSaid = 0;
        if (!i.timed) { i.timed = true; if (fastSaid++ < 6) Log("trainer: thrown item: flies " + std::to_string(static_cast<int>(len / dt)) + " m/s"); }
        Vec3 hit{}, face{};
        Ref what{};
        const Vec3 from = i.at;
        i.t = t;
        if (!FtLook(from, V(from.x + d.x * more, from.y + d.y * more, from.z + d.z * more), i.r, &hit, &face, &what) || Same(what, ctx_.ped) || (Valid(what) && FtMine(what))) { i.at = p; continue; }
        if (face.x * d.x + face.y * d.y + face.z * d.z > 0.0f) face = Mul(face, -1.0f);
        const bool person = Valid(what) && A::IS_ENTITY_A_PED(what);
        const Vec3 on = V(hit.x + face.x * 0.05f, hit.y + face.y * 0.05f, hit.z + face.z * 0.05f);
        if (k.how == FTK_BURST) { ++ftDidBurst_, FtBoom(i, k, on), W8Shoot(kFxEnt, "ent_dst_glass_bottle_liquid", on, 1.0f); continue; }
        if (k.how == FTK_STICK && !person) {
            ++ftDidStick_;
            A::SET_ENTITY_VELOCITY(i.r, V(0, 0, 0));
            A::SET_ENTITY_COORDS_NO_OFFSET(i.r, on, false, false, false, 0.0f);
            i.at = on, i.rest = true;
            if (Valid(what) && A::IS_ENTITY_A_VEHICLE(what)) {
                const Vec3 c = A::GET_ENTITY_COORDS(what, false), r = V(on.x - c.x, on.y - c.y, on.z - c.z), fw = A::GET_ENTITY_FORWARD_VECTOR(what);
                float up[3] = {0, 0, 1};
                mny::EntUp(mny::Ptr(what), up);
                const Vec3 rt = V(fw.y * up[2] - fw.z * up[1], fw.z * up[0] - fw.x * up[2], fw.x * up[1] - fw.y * up[0]);
                A::ATTACH_ENTITY_TO_ENTITY(i.r, what, -1, V(r.x * rt.x + r.y * rt.y + r.z * rt.z, r.x * fw.x + r.y * fw.y + r.z * fw.z, r.x * up[0] + r.y * up[1] + r.z * up[2]), V(0, 0, 0), false, false, false, false, 2);
            } else A::FREEZE_ENTITY_POSITION(i.r, true);
            continue;
        }
        const Vec3 v = Mul(d, 1.0f / dt);
        const float into = v.x * face.x + v.y * face.y + v.z * face.z, keep = person ? 0.15f : 0.55f, back = person ? 0.1f : 0.38f;
        const Vec3 flat = V(v.x - face.x * into, v.y - face.y * into, v.z - face.z * into);
        const Vec3 out = V(flat.x * keep - face.x * into * back, flat.y * keep - face.y * into * back, flat.z * keep - face.z * into * back);
        A::SET_ENTITY_COORDS_NO_OFFSET(i.r, on, false, false, false, 0.0f);
        i.at = on;
        if ((face.z > 0.6f && out.x * out.x + out.y * out.y + out.z * out.z < 1.4f) || ++i.bounce > 30) { i.rest = true; A::SET_ENTITY_VELOCITY(i.r, V(0, 0, 0)); A::FREEZE_ENTITY_POSITION(i.r, true); }
        else A::SET_ENTITY_VELOCITY(i.r, out);
    }
    for (FtItem& i : ftOut_List_) {
        if (sticks <= 60 && others <= 60) break;
        if (i.gone) continue;
        int& n = FtKindOf(i.gun).how == FTK_STICK ? sticks : others;
        if (n > 60) FtAway(i), --n;
    }
    if (now > ftLogAt_ && ftSaid_ < 60 && (ftDidBurst_ || ftDidStick_ || ftDidGame_)) {
        ftLogAt_ = now + 3000, ++ftSaid_;
        char b[170]; std::snprintf(b, sizeof(b), "trainer: thrown items: %d burst, %d stuck, %d ended by the game, %d out there", ftDidBurst_, ftDidStick_, ftDidGame_, static_cast<int>(ftOut_List_.size())); Log(b);
    }
}
std::uint64_t ftBoomAt_ = 0;
