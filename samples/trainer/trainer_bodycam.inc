struct BcSpring {
    float w, d, x = 0, v = 0;
    BcSpring(float freq, float damp) : w(6.2831853f * freq), d(damp) {}
    void Step(float to, float h, float quick) { const float q = w * quick; v += (q * q * (to - x) - 2 * d * q * v) * h, x += v * h; }
};
struct BcKind { float quick, swing, up, back, shake; };
struct BcArms {
    BcSpring lead[2] = {{1.7f, 0.42f}, {1.9f, 0.46f}};
    BcSpring weight[3] = {{1.5f, 0.48f}, {1.4f, 0.55f}, {1.9f, 0.42f}};
    BcSpring foot[3] = {{2.6f, 0.55f}, {2.0f, 0.55f}, {2.2f, 0.5f}};
    BcSpring kick[4] = {{4.4f, 0.46f}, {4.0f, 0.40f}, {3.6f, 0.32f}, {3.1f, 0.42f}};
    float climbX = 0, climbZ = 0, on = 0, t = 0, phase = 0, pace = 0, aim = 0, tired = 0, nerves = 0, low = 0, side = 1, was[3] = {}, vel[3] = {};
    int shots = -1;
    bool wasAir = false, seen = false, moving = false;
    double kindAt = -9;
    BcKind kind{1, 1, 0.85f, 1, 0.8f};
};
BcArms bcArms_;
bodycam::BodyState bcState_;
struct BcPast { double at; float speed, z, turn, up; bool hasUp; };
std::vector<BcPast> bcPast_;
double bcLast_ = 0, bcShotAt_ = -9, bcCrashAt_ = -9, bcSayAt_ = 0;
float bcYaw_ = 0, bcPitch_ = 0, bcCarYaw_ = 0, bcHealth_ = -1;
bool bcHasYaw_ = false, bcHasCarYaw_ = false, bcRun_ = false, bcArmsOk_ = false, bcArmsTried_ = false;
unsigned char* bcView_ = nullptr;
int bcOwn_ = 0, bcSaved_ = -1;
std::uint64_t bcBackBy_ = 0;

static float BcWrap(float a) { a = std::fmod(a + 3.14159265f, 6.2831853f); return (a < 0 ? a + 6.2831853f : a) - 3.14159265f; }
static float BcHash(int n) { const float v = std::sin(n * 127.1f + 311.7f) * 43758.5453f; return (v - std::floor(v)) * 2 - 1; }
static float BcNoise(float p, int seed) {
    const float i = std::floor(p); float f = p - i; f = f * f * (3 - 2 * f);
    const float a = BcHash(static_cast<int>(i) + seed * 57), b = BcHash(static_cast<int>(i) + 1 + seed * 57);
    return a + (b - a) * f;
}
static float BcHand(float p, int s) { return BcNoise(p, s) + 0.5f * BcNoise(p * 2.3f, s + 20) + 0.22f * BcNoise(p * 5.1f, s + 40); }
static float BcTremble(float p, int s) { return BcNoise(p * 2.4f, s) + 0.5f * BcNoise(p * 5.3f, s + 20); }
static float BcRnd() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }

void BcEyes(bool on) {
    unsigned char* base = mny::Base();
    static int known = 0;
    if (!base || (!on && !bcOwn_)) return;
    if (!known) { known = bodycam::ViewKnown(base) ? 1 : -1; if (known < 0) Log("trainer: bodycam: this game's view switch looks different, no first person"); }
    if (known < 0) return;
    unsigned char* o = bodycam::ViewObject(base);
    if (!o) return;
    if (o != bcView_) bcView_ = o, bcOwn_ = 0;
    const int asked = bodycam::ViewRead(o, 0xA8), now = bodycam::ViewRead(o, 0x98);
    if (on) {
        if (bcOwn_ != 1) {
            if (asked == 2 && !bcOwn_) return;
            if (!bcOwn_) bcSaved_ = asked == -9 ? -1 : asked;
            bcOwn_ = 1, Log("trainer: bodycam: first person asked for (view " + std::to_string(now) + ", asked before " + std::to_string(asked) + ")");
        }
        if (asked != 2) bodycam::ViewAsk(o, 2);
        return;
    }
    if (bcOwn_ == 1) bcOwn_ = 2, bcBackBy_ = GetTickCount64() + 3000;
    if (now == 2 && GetTickCount64() < bcBackBy_) { if (asked != 0) bodycam::ViewAsk(o, 0); return; }
    bodycam::ViewAsk(o, bcSaved_ == 2 ? -1 : bcSaved_), bcOwn_ = 0;
    Log("trainer: bodycam: the view is the game's own again");
}
void BcArmsOff() { if (bcArms_.moving) posesync::ArmsSet(nullptr, nullptr, nullptr, 0); bcArms_ = BcArms(); }
void BcStop() {
    if (!bcRun_) return;
    bcRun_ = false, bcHasYaw_ = bcHasCarYaw_ = false, bcHealth_ = -1, bcPast_.clear();
    bodycam::Quiet(), BcArmsOff();
}
void BcArmsTick(const bodycam::BodyState& s, const Vec3& look, const Vec3& me, const Vec3& ahead, float dt, double now, bool armed, float size) {
    BcArms& a = bcArms_;
    const bool want = armed && !s.down && size > 0;
    if (!want && !a.moving) { a.shots = s.shots; return; }
    const auto ease = [dt](float& v, float to, float rate) { v += (to - v) * (1 - std::exp(-rate * dt)); };
    const auto lim = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; };
    ease(a.on, want ? 1.0f : 0.0f, 7);
    if (!want && a.on < 0.02f) { BcArmsOff(); a.shots = s.shots; return; }
    if (!bcArmsTried_) {
        bcArmsTried_ = true, bcArmsOk_ = posesync::ArmsInstall(mny::Base(), mny::Base() ? 0x0B000000ull : 0);
        Log(bcArmsOk_ ? "trainer: bodycam: the arms follow" : "trainer: bodycam: the arms can't be moved here (another mod is there), the view still moves");
    }
    if (!bcArmsOk_) return;
    a.t += dt;
    if (now - a.kindAt > 1) {
        a.kindAt = now;
        alignas(16) std::uint32_t gun[4] = {};
        A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(gun), 0, true);
        a.kind = A::IS_WEAPON_PISTOL(gun[0]) || A::IS_WEAPON_REVOLVER(gun[0]) ? BcKind{1.35f, 0.85f, 1.7f, 0.75f, 1.35f} : A::IS_WEAPON_SHOTGUN(gun[0]) ? BcKind{0.8f, 1.2f, 1.6f, 1.7f, 0.9f} : BcKind{1, 1, 0.85f, 1, 0.8f};
    }
    const BcKind& kind = a.kind;
    const float cp = std::cos(look.x), sp = std::sin(look.x), cy = std::cos(look.z), sy = std::sin(look.z);
    const float f[3] = {-sy * cp, cy * cp, sp}, r[3] = {cy, sy, 0}, u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    ease(a.aim, s.aiming ? 1.0f : 0.0f, 6);
    ease(a.pace, s.air ? 0 : lim(s.speed, 0, 7), 6);
    const float walk = lim(a.pace / 1.4f, 0, 1), run = lim((a.pace - 2.2f) / 3.5f, 0, 1);
    ease(a.tired, run > 0.4f ? 1.0f : 0.0f, run > 0.4f ? 0.10f : 0.07f);
    ease(a.nerves, 0, 1.6f);
    ease(a.low, s.aiming ? 0 : run, s.aiming ? 9.0f : 4.0f);
    float push[3] = {};
    const float at[3] = {me.x, me.y, me.z};
    if (a.seen) {
        const float v[3] = {(at[0] - a.was[0]) / dt, (at[1] - a.was[1]) / dt, (at[2] - a.was[2]) / dt};
        if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < 400) {
            float g[3];
            for (int i = 0; i < 3; ++i) g[i] = (v[i] - a.vel[i]) * 6, ease(a.vel[i], v[i], 6);
            push[0] = lim(g[0] * r[0] + g[1] * r[1] + g[2] * r[2], -14, 14), push[1] = lim(g[0] * f[0] + g[1] * f[1] + g[2] * f[2], -14, 14), push[2] = lim(g[0] * u[0] + g[1] * u[1] + g[2] * u[2], -14, 14);
        }
    }
    a.seen = true, a.was[0] = at[0], a.was[1] = at[1], a.was[2] = at[2];
    const int before = static_cast<int>(std::floor(a.phase * 2));
    a.phase = std::fmod(a.phase + dt * (0.92f + 0.52f * lim((a.pace - 1.4f) / 4.6f, 0, 1)) * (a.pace > 0.3f ? 1 : 0), 1000.0f);
    if (static_cast<int>(std::floor(a.phase * 2)) != before && walk > 0.1f) {
        a.side = -a.side;
        const float n = walk * (0.38f + 0.62f * run) * (0.75f + 0.5f * BcRnd()) * (1 - 0.72f * a.aim);
        a.foot[0].v -= 0.50f * n, a.foot[1].v += a.side * 0.27f * n * (0.7f + 0.6f * BcRnd()), a.foot[2].v += a.side * 0.85f * n * (0.7f + 0.6f * BcRnd());
    }
    if (a.shots >= 0 && s.shots > a.shots) {
        const float n = static_cast<float>(std::min(s.shots - a.shots, 3));
        a.kick[0].v -= 1.35f * n * kind.back * (0.85f + 0.3f * BcRnd()), a.kick[1].v += (2.9f + 1.2f * BcRnd()) * n * kind.up;
        a.kick[2].v += (BcRnd() - 0.5f) * 3.4f * n * kind.up, a.kick[3].v += (BcRnd() - 0.38f) * 1.9f * n * kind.up;
        a.climbX = std::min(a.climbX + 0.011f * n * kind.up, 0.06f), a.climbZ = lim(a.climbZ + (BcRnd() - 0.45f) * 0.012f * n, -0.03f, 0.03f);
        a.nerves = std::min(a.nerves + 0.35f * n, 1.5f);
    }
    a.shots = s.shots;
    ease(a.climbX, 0, 2.6f), ease(a.climbZ, 0, 2.6f);
    if (a.wasAir && !s.air) a.foot[0].v -= 0.75f, a.foot[2].v += (BcRnd() - 0.5f) * 1.4f, a.nerves += 0.3f;
    a.wasAir = s.air;
    const float yaw = lim(s.yawRate, -5, 5), pitch = lim(s.pitchRate, -4, 4);
    for (float left = dt; left > 1e-6f;) {
        const float h = std::min(left, 1 / 240.0f);
        a.lead[0].Step(yaw, h, kind.quick), a.lead[1].Step(pitch, h, kind.quick);
        for (int i = 0; i < 3; ++i) a.weight[i].Step(-push[i] * 0.0038f, h, kind.quick);
        a.foot[0].Step(s.air ? 0.02f : 0.0f, h, kind.quick), a.foot[1].Step(0, h, kind.quick), a.foot[2].Step(0, h, kind.quick);
        for (BcSpring& k : a.kick) k.Step(0, h, kind.quick);
        left -= h;
    }
    const float k = size * a.on, free = 1 - 0.85f * a.aim, g = kind.swing, t = a.t, low = a.low, ly = a.lead[0].x, lp = a.lead[1].x;
    const float shake = kind.shake * (1 + 1.6f * a.tired + 1.3f * a.nerves) * (1 - 0.6f * a.aim), breath = std::sin(t * (1.35f + 1.9f * a.tired)) * (0.0022f + 0.0065f * a.tired) * (1 - 0.7f * a.aim);
    float move[3] = {
        (-ly * 0.0085f * g + a.weight[0].x * g + a.foot[1].x + 0.0030f * BcHand(t * 0.55f, 1)) * free + 0.0009f * shake * BcTremble(t, 2),
        (a.weight[1].x * g - 0.030f * low + 0.0020f * BcNoise(t * 0.4f, 3)) * free + lim(a.kick[0].x, -0.07f, 0.025f),
        (lp * 0.0065f * g + a.weight[2].x * g + a.foot[0].x - 0.045f * low + 0.0030f * BcHand(t * 0.5f, 4)) * free + breath + 0.0009f * shake * BcTremble(t, 5)};
    float turn[3] = {
        (lp * 0.026f * g + a.weight[1].x * 0.9f + a.foot[0].x * 1.5f - 0.20f * low + 0.007f * BcHand(t * 0.45f, 6)) * free + a.kick[1].x + a.climbX - breath * 0.7f + 0.0028f * shake * BcTremble(t, 7),
        (-ly * 0.024f * g + a.weight[0].x * 1.3f + a.foot[2].x + 0.12f * low - 0.035f + 0.008f * BcHand(t * 0.4f, 8)) * free + a.kick[2].x,
        (ly * 0.034f * g - a.weight[0].x * 0.7f + a.foot[1].x * 1.1f + 0.16f * low + 0.007f * BcHand(t * 0.5f, 9)) * free + a.kick[3].x * 0.6f + a.climbZ + 0.0028f * shake * BcTremble(t, 10)};
    const float n = std::sqrt(ahead.x * ahead.x + ahead.y * ahead.y);
    float sum = 0, m[3], w[3];
    for (int i = 0; i < 3; ++i) move[i] = lim(move[i] * k, -0.11f, 0.11f), turn[i] = lim(turn[i] * k, -0.32f, 0.32f), sum += move[i] + turn[i];
    if (!(std::fabs(sum) < 10) || n < 0.01f) { BcArmsOff(); return; }
    const float px[3][3] = {{ahead.y / n, -ahead.x / n, 0}, {ahead.x / n, ahead.y / n, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i) {
        m[i] = w[i] = 0;
        for (int j = 0; j < 3; ++j) {
            m[i] += (r[j] * move[0] + f[j] * move[1] + u[j] * move[2]) * px[i][j];
            w[i] += (r[j] * turn[0] + f[j] * turn[1] + u[j] * turn[2]) * px[i][j];
        }
    }
    void* e = shvi::entity_ptr(ctx_.ped);
    void* skel = e ? posesync::SkeletonOf(e) : nullptr;
    a.moving = true;
    posesync::ArmsSet(skel, m, w, skel ? GetTickCount64() + 150 : 0);
}
struct BcSightState { bool on = false, seen = false, pressed = false, tap = false, before = false; std::uint64_t at = 0, last = 0, aimedAt = 0; int pick = 0, falls = 0; };
BcSightState bcSight_;
int bcSightGood_ = -1, bcSightBad_ = 0, bcSightSaid_ = 0, bcSightNext_ = 0;
std::uint64_t bcBlind_ = 0; bool bcTapped_ = false;
int BcSightUp() {
    static constexpr unsigned char kTask[15] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC7, 0x89, 0xD3, 0x89, 0xCD};
    static constexpr unsigned char kAsk[7] = {0xF6, 0x80, 0x1F, 0x05, 0x00, 0x00, 0x01};
    unsigned char* base = mny::Base();
    static int known = 0;
    if (!base) return -1;
    if (!known) known = std::memcmp(base + 0x04F3E9A0u, kTask, sizeof(kTask)) == 0 && std::memcmp(base + 0x020B96B0u, kAsk, sizeof(kAsk)) == 0 ? 1 : -1;
    if (known < 0) return -1;
    unsigned char* e = static_cast<unsigned char*>(shvi::entity_ptr(ctx_.ped));
    if (!e) return -1;
    const unsigned char* task = reinterpret_cast<unsigned char* (*)(std::uint32_t, int, int)>(base + 0x04F3E9A0u)(*reinterpret_cast<std::uint32_t*>(e + 0x9C), 0, -1);
    return task ? task[0x51F] & 1 : -1;
}
void BcSight(bool want) {
    static constexpr std::uint32_t kInput[] = {0x406ADFAEu , 0x208E9128u, 0xF45318FBu, 0xCC849F51u, 0xBC0CA4DAu, 0x88A0EB6Eu, 0xA5B72E59u};
    constexpr int kAll = static_cast<int>(std::size(kInput));
    BcSightState& s = bcSight_;
    const std::uint64_t now = GetTickCount64();
    const auto say = [&](const std::string& t) { if (bcSightSaid_ < 16) ++bcSightSaid_, Log("trainer: bodycam: sight: " + t); };
    const bool aim = want && mny::GameFocused() && mny::AimHeld(mny::ReadPad()) && HoldingGun();
    const int up = aim && bcSightBad_ < 3 ? BcSightUp() : -1;
    if (!aim) bcBlind_ = 0, bcTapped_ = false;
    else if (up < 0 && !s.on) {
        if (!bcBlind_) bcBlind_ = now;
        if (now > bcBlind_ + 250 && now < bcBlind_ + 340) {
            if (!bcTapped_) bcTapped_ = true, say("no aiming task found, the scope button is pressed once");
            for (const std::uint32_t h : kInput) A::SET_CONTROL_VALUE_NEXT_FRAME(0, h, 1.0f);
        }
    }
    if (up < 0) { if (s.on && now - s.last > 250) s = BcSightState(); return; }
    if (!s.on || now - s.last > 250) s = BcSightState(), s.on = true, s.aimedAt = now, s.before = up == 1, s.pick = bcSightGood_ >= 0 ? bcSightGood_ : (bcSightNext_ + kAll) % (kAll + 1);
    s.last = now;
    if (now - s.aimedAt < 120) return;
    const std::uint64_t since = now - s.at;
    if (up == 1 && s.at && !s.seen) {
        s.seen = true;
        if (bcSightGood_ != s.pick) bcSightGood_ = s.pick, say("up with input " + std::to_string(s.pick) + " after " + std::to_string(since) + " ms" + (s.before ? ", it was up before" : ""));
        bcSightBad_ = 0;
    }
    if (!s.pressed) {
        if (s.at && since < 60) return;
        if (s.tap && up == 1) return;
        s.pressed = true, s.seen = false, s.at = now;
    } else if (s.tap ? since >= 80 : s.seen && up == 0) {
        if (!s.tap && ++s.falls >= 2) s.tap = true, say("holding does not keep it, a tap instead");
        s.pressed = false, s.at = now;
        return;
    } else if (!s.seen && since >= 400) {
        s.pressed = false, s.at = now, bcSightGood_ = -1, ++bcSightNext_, s.pick = (bcSightNext_ + kAll) % (kAll + 1);
        if (bcSightNext_ % (kAll + 1) == 0) ++bcSightBad_, say("FAILED, none of the scope button's inputs brings it up");
        return;
    }
    for (int i = 0; i < kAll; ++i) if (s.pick == i || s.pick == kAll) A::SET_CONTROL_VALUE_NEXT_FRAME(0, kInput[i], 1.0f);
}
void BodycamTick(std::uint64_t) {
    const Feature *on = W8F("bc.on"), *eyes = W8F("bc.eyes"), *move = W8F("bc.move"), *weapon = W8F("bc.weapon"), *inCar = W8F("bc.car"), *sight = W8F("bc.ads");
    if (!on || !eyes || !move || !weapon || !inCar || !sight) return;
    if (!on->on || !W8Here()) { BcStop(); BcEyes(false); return; }
    if (leoCam_ || fc_.on || StudioOn() || dvCam_ > 0 || mechCam_ > 0 || poEye_.stage || wardhook::menuUp.load() || A::IS_SCREEN_FADED_OUT() || A::IS_PLAYER_SWITCH_IN_PROGRESS()) { BcStop(); return; }
    BcEyes(eyes->on);
    BcSight(eyes->on && sight->on && !ctx_.inVehicle);
    const double now = bodycam::Seconds();
    const float dt = bcRun_ ? static_cast<float>(std::min(now - bcLast_, 0.1)) : 0.0f;
    bcLast_ = now, bcRun_ = true;
    const bool car = ctx_.inVehicle;
    bodycam::BodyState& s = bcState_;
    const Vec3 look = A::GET_GAMEPLAY_CAM_ROT(2), me = A::GET_ENTITY_COORDS(ctx_.ped, true), ahead = A::GET_ENTITY_FORWARD_VECTOR(car ? ctx_.veh : ctx_.ped);
    s.speed = A::GET_ENTITY_SPEED(car ? ctx_.veh : ctx_.ped);
    const float sum = look.x + look.z + me.x + me.y + me.z + s.speed + ahead.x + ahead.y;
    if (!(std::fabs(sum) < 1e6f)) { bcHasYaw_ = false; return; }
    s.yawRate = s.pitchRate = s.accelAlong = s.accelAcross = s.bump = 0;
    if (bcHasYaw_ && dt > 0.001f) {
        const float turn = BcWrap(look.z - bcYaw_), tilt = look.x - bcPitch_;
        if (std::fabs(turn) < 1.2f && std::fabs(tilt) < 1) s.yawRate = std::clamp(turn / dt, -12.0f, 12.0f), s.pitchRate = std::clamp(tilt / dt, -12.0f, 12.0f);
    }
    bcHasYaw_ = true, bcYaw_ = look.z, bcPitch_ = look.x;
    const float hp = static_cast<float>(A::GET_ENTITY_HEALTH(ctx_.ped));
    if (bcHealth_ >= 0 && hp < bcHealth_) ++s.hits, s.hitForce = std::clamp((bcHealth_ - hp) / 60, 0.1f, 1.0f);
    bcHealth_ = hp;
    if (now - bcShotAt_ > 0.055 && A::IS_PED_SHOOTING(ctx_.ped)) bcShotAt_ = now, ++s.shots;
    s.driving = car, s.aiming = A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX()) || now - bcShotAt_ < 0.4;
    s.down = !car && A::IS_PED_RAGDOLL(ctx_.ped), s.air = !car && !s.down && (A::IS_PED_JUMPING(ctx_.ped) || A::IS_PED_FALLING(ctx_.ped));
    if (car) {
        const float heading = std::atan2(-ahead.x, ahead.y);
        bcPast_.push_back({now, s.speed, A::GET_ENTITY_COORDS(ctx_.veh, true).z, bcHasCarYaw_ ? BcWrap(heading - bcCarYaw_) : 0, 0, false});
        bcHasCarYaw_ = true, bcCarYaw_ = heading;
        while (bcPast_.size() > 2 && now - bcPast_.front().at > 0.26) bcPast_.erase(bcPast_.begin());
        const std::size_t n = bcPast_.size();
        if (n > 2) {
            BcPast &z = bcPast_[n - 1], &y = bcPast_[n - 3];
            const float d = static_cast<float>(z.at - y.at);
            if (d > 0.004f) {
                z.up = (z.z - y.z) / d, z.hasUp = true;
                if (y.hasUp) { const float j = (z.up - y.up) / d; if (std::fabs(j) > 1.5f) s.bump = std::clamp(j - (j > 0 ? 1.5f : -1.5f), -30.0f, 30.0f); }
            }
        }
        const BcPast& first = bcPast_.front();
        const float span = static_cast<float>(now - first.at);
        if (span > 0.1f) {
            float turned = 0;
            for (std::size_t i = 1; i < n; ++i) turned += bcPast_[i].turn;
            s.accelAlong = std::clamp((s.speed - first.speed) / span, -60.0f, 60.0f), s.accelAcross = std::clamp(turned / span, -3.0f, 3.0f) * s.speed;
            if (first.speed - s.speed > 8 && s.accelAlong < -32 && now - bcCrashAt_ > 1.5) bcCrashAt_ = now, ++s.hits, s.hitForce = 0.45f;
        }
    } else bcPast_.clear(), bcHasCarYaw_ = false;
    bodycam::Tell({s, move->f, inCar->f, GetTickCount64() + 300});
    if (car) BcArmsOff();
    else if (dt > 0) BcArmsTick(s, look, me, ahead, dt, now, HoldingGun(), weapon->f);
    if (now > bcSayAt_) {
        bcSayAt_ = now + 60;
        unsigned char* o = bcView_;
        Log("trainer: bodycam: pictures moved " + std::to_string(bodycam::g_pictures.load()) + ", arms moved " + std::to_string(posesync::ArmsMoved()) + ", view " + std::to_string(o ? bodycam::ViewRead(o, 0x98) : -9));
    }
}
