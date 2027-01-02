    int soStage_ = 0, soKind_ = 0, soSeat_ = -1, soTry_ = 0, soPts_ = 0, soFrames_ = 0, soSaid_ = 0;
    std::uint64_t soPressed_ = 0, soAt_ = 0, soQuiet_ = 0, soReady_ = 0;
    Ref soCar_{};
    bool soGo_ = false, soHeld_ = false, soShown_ = false, soAsked_ = false;
    unsigned soMark_[3] = {};
    long long soPrev_ = 0;
    double soWorst_ = 0.0;
    const char* SoName() const { return soKind_ == 0 ? "HAIR & MAKEUP" : soKind_ == 1 ? "TATTOOS" : "WARDROBE"; }
    void SoSay(const std::string& s) { flash_ = std::string(SoName()) + ": " + s, flashUntil_ = GetTickCount64() + 4000; }
    void SoStep(int stage) { soStage_ = stage, soAt_ = GetTickCount64(), soTry_ = 0, soQuiet_ = 0; }
    void SoCarFree() {
        if (soHeld_ && Valid(soCar_) && A::DOES_ENTITY_EXIST(soCar_)) {
            A::FREEZE_ENTITY_POSITION(soCar_, false);
            A::SET_VEHICLE_HANDBRAKE(soCar_, false);
            A::ACTIVATE_PHYSICS(soCar_);
        }
        soHeld_ = false, soCar_ = Ref{};
    }
    bool SoPress(int kind) {
        if (soGo_) return false;
        const int was = soKind_;
        soKind_ = kind;
        if (moStage_ || mechTripPhase_ || wardhook::menuUp.load()) { SoSay("CLOSE THE MECHANIC FIRST"); soKind_ = was; return true; }
        if (GunShopUp()) { SoSay("CLOSE THE GUN SHOP FIRST"); soKind_ = was; return true; }
        if (soStage_) { SoSay("A SCREEN IS ALREADY OPEN OR OPENING"); soKind_ = was; return true; }
        if (!Valid(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped)) { SoSay("NOT RIGHT NOW"); return true; }
        soPressed_ = GetTickCount64(), soShown_ = soAsked_ = soHeld_ = false, soReady_ = 0, soPts_ = 0, soFrames_ = 0, soWorst_ = 0.0, soSaid_ = 0, soPrev_ = 0, soCar_ = Ref{};
        soMark_[0] = soMark_[1] = soMark_[2] = 0xFFFFFFFFu;
        wardhook::soShow.store(0);
        wardhook::menuClose.store(true);
        flash_ = std::string("OPENING ") + SoName() + "...", flashUntil_ = soPressed_ + 2500;
        if (!ctx_.inVehicle || !Valid(ctx_.veh)) { SoStep(3); return false; }
        soCar_ = ctx_.veh, soSeat_ = -1;
        for (int s = -1; s < 15; ++s) if (Same(A::GET_PED_IN_VEHICLE_SEAT(soCar_, s), ctx_.ped)) { soSeat_ = s; break; }
        char b[140];
        std::snprintf(b, sizeof(b), "trainer: shops own: %s asked in a vehicle, seat %d, %.1f m/s", SoName(), soSeat_, A::GET_ENTITY_SPEED(soCar_));
        Log(b);
        SoStep(1);
        return true;
    }
    static unsigned So4(unsigned long long at) { unsigned v = 0; return at > 0x10000 && vicat::SnapRead(&v, at, 4) ? v : 0u; }
    static unsigned long long So8(unsigned long long at) { unsigned long long v = 0; return at > 0x10000 && vicat::SnapRead(&v, at, 8) && vicat::Plausible(v) ? v : 0ull; }
    unsigned long long SoScreen() {
        if (soKind_ >= 2) return wardObj_ && vicat::WardIs(wardObj_) ? wardObj_ : 0ull;
        const unsigned long long type = wardhook::shopType.load();
        const unsigned long long live = vicat::ScreenIn(wardhook::makeList.load(), type);
        return live ? live : 0ull;
    }
    bool SoBusy(unsigned long long scr) {
        if (soKind_ >= 2) return wardTryUntil_ || wardWait_ || (scr && (So4(scr + 0x20) & 7));
        return shopOpenKind_ >= 0 || shopWatchObj_ || (scr && shopOpenKind_ < 0 && (So4(scr + 0x20) & 7));
    }
    void SoLoad(std::uint64_t now, unsigned long long scr) {
        LARGE_INTEGER q, hz;
        QueryPerformanceCounter(&q), QueryPerformanceFrequency(&hz);
        const double ms = soPrev_ ? static_cast<double>(q.QuadPart - soPrev_) * 1000.0 / static_cast<double>(hz.QuadPart) : 0.0;
        soPrev_ = q.QuadPart;
        if (!scr) return;
        static constexpr unsigned kScene[3] = {0x108, 0x128, 0x130}, kState[3] = {0x80, 0x60, 0x60}, kList[3] = {0xE8, 0x150, 0x148};
        const int k = std::min(soKind_, 2);
        const unsigned long long scene = So8(scr + kScene[k]), list = So8(scr + kList[k]);
        const unsigned m[3] = {So4(scr + 0x20), scene ? So4(scene + kState[k]) : 0u, list ? So4(list + 0x44) : 0u};
        char b[200];
        if (std::memcmp(m, soMark_, sizeof(m)) && soSaid_ < 60) {
            ++soSaid_;
            std::snprintf(b, sizeof(b), "trainer: shops own: %s %.2f s: screen %X, scene %X, lists %X", SoName(), static_cast<double>(now - soPressed_) / 1000.0, m[0], m[1], m[2]);
            Log(b);
        }
        std::memcpy(soMark_, m, sizeof(m));
        if (soShown_ || !(m[0] & 5)) return;
        if (m[1] & 0x10) {
            soShown_ = true;
            wardhook::soShow.store(0);
            if (wardhook::waitPace) wardhook::waitPace(3500);
            std::snprintf(b, sizeof(b), "trainer: shops own: %s OPEN %.2f s after the press (%d frames of loading, the longest %.0f ms, usually %.0f ms)", SoName(),
                          static_cast<double>(now - soPressed_) / 1000.0, soFrames_, soWorst_, moUsual_);
            Log(b);
            return;
        }
        if (ms > 0.0 && wardhook::waitPace && now < soPressed_ + 30000) {
            ++soFrames_, soWorst_ = std::max(soWorst_, ms);
            const double top = std::max(moUsual_ * 2.5, moUsual_ + 30.0);
            if (!soPts_) soPts_ = static_cast<int>(std::clamp(moUsual_ * 250.0, 3500.0, 9000.0));
            else soPts_ = ms > top * 2.0 ? soPts_ / 2 : ms > top ? soPts_ * 9 / 10 : ms < moUsual_ * 1.15 ? soPts_ * 3 / 2 : soPts_ * 5 / 4;
            soPts_ = std::clamp(soPts_, 3500, 20000);
            wardhook::waitPace(soPts_);
        }
        if (k < 2 && (m[1] & 0x38) == 8) {
            if (!soReady_) soReady_ = now;
            if (!soAsked_ && now >= soReady_ + (k ? 800u : 60u)) soAsked_ = true, wardhook::soShow.store(k + 1);
        } else soReady_ = 0;
    }
    float soLook_ = -1.0f, soNeed_ = 0.0f, soLamp_ = 0.0f;
    int soEye_ = 0, soLooks_ = 0;
    bool soLit_ = false;
    void SoLight(std::uint64_t now) {
        const int up = soStage_ == 3 && soShown_ ? 2 : soStage_ && soStage_ <= 3 ? 1 : 0;
        wardhook::soUp.store(up);
        if (!up) { soLook_ = -1.0f, soNeed_ = soLamp_ = 0.0f, soEye_ = soLooks_ = 0, soLit_ = false; return; }
        if (soEye_ && skyhook::eyeDone.load() >= soEye_) {
            soEye_ = 0;
            if (!soLit_) soLook_ = skyhook::eyeSeen.load();
        }
        if (up == 1) {
            if (!soEye_ && soLook_ < 0.0f && soLooks_ < 4 && skyhook::eye && now >= soPressed_ + 250 + 300u * static_cast<unsigned>(soLooks_)) ++soLooks_, soEye_ = skyhook::eyeDone.load() + 1, skyhook::eye();
            return;
        }
        if (!soLit_) {
            soLit_ = true, soNeed_ = LampNeed(soLook_, skyhook::hour.load());
            char b[140];
            std::snprintf(b, sizeof(b), "trainer: shop lamps: the place is %.0f bright (-1 = not measured) at %.1f h, lamps %.0f %%", soLook_, skyhook::hour.load(), soNeed_ * 100.0f);
            Log(b);
        }
        if (soNeed_ < 0.05f || !Valid(ctx_.ped) || !skyhook::lampDraw) return;
        soLamp_ += (7.0f * soNeed_ - soLamp_) * 0.06f;
        const Vec3 at = A::GET_ENTITY_COORDS(ctx_.ped, true), f = A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped);
        if (!std::isfinite(at.x + at.y + at.z + f.x + f.y) || (at.x == 0.0f && at.y == 0.0f)) return;
        static constexpr float kAt[3][4] = {{1.6f, 1.1f, 0.9f, 1.0f}, {1.6f, -1.1f, 0.7f, 0.7f}, {-1.4f, 0.0f, 1.2f, 0.5f}};
        skyhook::LampSet set{};
        set.reach = 6.0f;
        for (const auto& l : kAt) {
            float* p = set.at[set.n];
            p[0] = at.x + f.x * l[0] + f.y * l[1], p[1] = at.y + f.y * l[0] - f.x * l[1], p[2] = at.z + l[2], set.power[set.n++] = soLamp_ * l[3];
        }
        AcquireSRWLockExclusive(&skyhook::lampLock);
        skyhook::lampSet = set;
        ReleaseSRWLockExclusive(&skyhook::lampLock);
        skyhook::lampUntil.store(now + 400);
        skyhook::lampDraw();
    }
    void SoTick() {
        const std::uint64_t now = GetTickCount64();
        SoLight(now);
        if (!soStage_) return;
        if (!Valid(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped) || A::IS_PLAYER_SWITCH_IN_PROGRESS()) {
            if (!soQuiet_) soQuiet_ = now;
            if (now < soQuiet_ + 700) return;
            if (soStage_ != 3 || !SoBusy(SoScreen())) { Log("trainer: shops own: over, you are needed elsewhere"); wardhook::soShow.store(0); SoCarFree(); SoStep(0); }
            return;
        }
        const bool car = Valid(soCar_) && A::DOES_ENTITY_EXIST(soCar_);
        switch (soStage_) {
        case 1: {
            if (!car || !ctx_.inVehicle) { SoCarFree(), SoStep(0); return; }
            if (A::IS_ENTITY_IN_AIR(soCar_)) {
                if (now > soAt_ + 1500) { SoSay("LAND FIRST"); SoCarFree(), SoStep(0); return; }
                if (A::GET_ENTITY_HEIGHT_ABOVE_GROUND(soCar_, true) < 12.0f) A::SET_ENTITY_VELOCITY(soCar_, V(0.0f, 0.0f, -7.0f));
                return;
            }
            A::SET_ENTITY_VELOCITY(soCar_, V(0.0f, 0.0f, 0.0f));
            A::SET_VEHICLE_HANDBRAKE(soCar_, true);
            A::FREEZE_ENTITY_POSITION(soCar_, true);
            soHeld_ = true;
            SoStep(2);
            return;
        }
        case 2:
            if (ctx_.inVehicle) {
                if (now > soAt_ + 5000) { SoSay("YOU COULD NOT GET OUT HERE"); SoCarFree(), SoStep(0); return; }
                if (soTry_ < 3 && now >= soAt_ + 1600u * static_cast<unsigned>(soTry_)) ++soTry_, A::TASK_LEAVE_VEHICLE(ctx_.ped, soCar_, 16, Ref{}, 0, 0);
                return;
            }
            if (!soQuiet_) soQuiet_ = now;
            if (now < soQuiet_ + 200) return;
            if (A::IS_PED_SWIMMING(ctx_.ped)) { SoSay("NOT IN THE WATER"); SoStep(5); return; }
            SoStep(3);
            soGo_ = true;
            if (soKind_ >= 2) WardrobeAsk(ctx_, soKind_ == 3); else ShopOpenStart(soKind_);
            soGo_ = false;
            return;
        case 3: {
            const unsigned long long scr = SoScreen();
            SoLoad(now, scr);
            if (SoBusy(scr)) { soQuiet_ = 0; return; }
            if (!soQuiet_) soQuiet_ = now;
            if (now < soQuiet_ + 400) return;
            wardhook::soShow.store(0);
            if (!Valid(soCar_)) { SoStep(0); return; }
            SoStep(4);
            return;
        }
        case 4:
            if (!A::IS_ENTITY_VISIBLE(ctx_.ped) && now < soAt_ + 6000) return;
            if (now < soAt_ + 500) return;
            SoStep(5);
            return;
        case 5:
            if (ctx_.inVehicle || !car || soTry_ >= 3) {
                if (soTry_ >= 3 && !ctx_.inVehicle && now < soAt_ + 1200) return;
                Log(ctx_.inVehicle ? "trainer: shops own: back in the vehicle" : "trainer: shops own: not back in the vehicle");
                SoCarFree(), SoStep(0);
                return;
            }
            if (soTry_ && now < soAt_ + 1200) return;
            ++soTry_, soAt_ = now;
            if (A::IS_VEHICLE_SEAT_FREE(soCar_, soSeat_)) SitIn(ctx_.ped, soCar_, soSeat_);
            return;
        }
    }
