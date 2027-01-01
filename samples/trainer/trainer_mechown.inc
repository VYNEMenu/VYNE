    int moJobNo_ = 0, moStage_ = 0, moOwed_ = 0, moTold_ = 0, moFrames_ = 0, moPoints_ = 0, moFails_ = 0;
    std::uint64_t moJobAt_ = 0, moAt_ = 0, moPressed_ = 0, moLost_ = 0, moLookAt_ = 0, moTimerAt_ = 0;
    long long moPrev_ = 0;
    std::uint64_t moFirst_ = 0, moPrepAt_ = 0, moSatAt_ = 0;
    int moPrepN_ = 0;
    bool moReady_ = false;
    unsigned moCarId_ = 0, moCarTab_ = 0;
    unsigned moTimer_ = 0;
    bool moFrozen_ = false, moBusy_ = false;
    double moUsual_ = 33.0, moWorst_ = 0.0;
    Ref moCar_{};
    void MoGo(int stage) { moStage_ = stage, moAt_ = GetTickCount64(); }
    void MoJob(int job) { wardhook::moDone.store(0), moBusy_ = true, moJobNo_ = job, moJobAt_ = GetTickCount64(), wardhook::moJob.store(job); }
    void MechCarTake(const Ref& v) {
        mechHeldVeh_ = v;
        wardhook::noSpoof = true;
        const Vec3 at = A::GET_ENTITY_COORDS(v, true);
        wardhook::noSpoof = false;
        wardhook::carX.store(at.x), wardhook::carY.store(at.y), wardhook::carZ.store(at.z), wardhook::carH.store(A::GET_ENTITY_HEADING(v));
        wardhook::wheelsGot.store(0);
        Vec3 f{}, r{};
        const bool ok = MechWheels(v, f, r);
        wardhook::wheelRad.store(ok ? MechWheelHeight(f) : 0.0f);
        if (ok) {
            const float a[3] = {f.x, f.y, f.z}, b[3] = {r.x, r.y, r.z};
            for (int i = 0; i < 3; ++i) wardhook::wheelF[i].store(a[i]), wardhook::wheelNowF[i].store(a[i]), wardhook::wheelR[i].store(b[i]), wardhook::wheelNowR[i].store(b[i]);
            Vec3 mn{}, mx{};
            ModelDims(ModelOf(v), &mn, &mx);
            wardhook::carBack.store(-mn.y > 0.5f && -mn.y < 15.0f ? -mn.y : 0.0f);
            wardhook::wheelsGot.store(1);
        }
        wardhook::bayX.store(at.x), wardhook::bayY.store(at.y), wardhook::bayZ.store(at.z), wardhook::bayH.store(wardhook::carH.load());
        wardhook::carLo.store(v.lo), wardhook::carHi.store(v.hi), wardhook::carGot.store(1), wardhook::bayGot.store(1);
    }
    void MoCarFree() {
        if (Valid(moCar_) && A::DOES_ENTITY_EXIST(moCar_)) {
            A::FREEZE_ENTITY_POSITION(moCar_, false);
            A::SET_VEHICLE_HANDBRAKE(moCar_, false);
            A::ACTIVATE_PHYSICS(moCar_);
        }
        moFrozen_ = false, moCar_ = Ref{};
    }
    void MoEnd(const char* why, bool oldWay) {
        char b[160];
        std::snprintf(b, sizeof(b), "trainer: mechanic own: over (%s) at step %d, %.2f s after the press", why, moStage_, static_cast<double>(GetTickCount64() - moPressed_) / 1000.0);
        Log(b);
        wardhook::moJob.store(0), moBusy_ = false;
        wardhook::mechOp(3, 0), wardhook::mechOp(4, 0);
        if (wardhook::mechFree) wardhook::mechFree(false);
        wardhook::menuUp.store(0), wardhook::mechOwn.store(0), wardhook::moUp.store(false);
        wardhook::bayGot.store(0), wardhook::carGot.store(0), wardhook::wheelsGot.store(0), wardhook::carLo.store(0), wardhook::carHi.store(0);
        mechHeldVeh_ = Ref{}, mechLetGo_ = false, mechStill_ = false, mechSkipOut_ = false;
        MoCarFree();
        moStage_ = 0;
        if (!oldWay) return;
        ++moFails_;
        Log("trainer: mechanic own: going on the old way (a garage's own menu)");
        mechTry_ = true;
        if (Feature* f = Find("mech.find")) f->run(ctx_, *f);
    }
    bool MoPress(const Ctx& c) {
        if (moStage_) { flash_ = "MECHANIC: ALREADY OPEN OR OPENING", flashUntil_ = GetTickCount64() + 3000; return true; }
        if (!wardhook::mechOp || mechTripAsk_ || mechTripPhase_ || wardhook::mechHoldSince.load() || moFails_ >= 3 || wardhook::mechOp(6, 0)) return false;
        if (wardhook::shopScreen.load() || gsStage_ || soStage_) { flash_ = "MECHANIC: CLOSE THE OTHER SCREEN FIRST", flashUntil_ = GetTickCount64() + 4000; return true; }
        if (!Valid(c.veh) || !Same(A::GET_PED_IN_VEHICLE_SEAT(c.veh, -1), c.ped) || OwMission()) return false;
        moCar_ = c.veh, moPressed_ = GetTickCount64(), moFrozen_ = moBusy_ = false, moOwed_ = 0, moTold_ = 0, moLost_ = 0;
        wardhook::moUp.store(false);
        wardhook::mechOwn.store(moPressed_);
        wardhook::mechOp(0, 0);
        MoGo(1);
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic own: asked at %.1f m/s", A::GET_ENTITY_SPEED(c.veh));
        Log(b);
        flash_ = "OPENING THE MECHANIC MENU...", flashUntil_ = moPressed_ + 2500;
        wardhook::menuClose.store(true);
        return true;
    }
    bool MoRest(std::uint64_t now) {
        if (moFrozen_) return true;
        const bool air = A::IS_ENTITY_IN_AIR(moCar_);
        if (air && now < moAt_ + 1500) {
            A::SET_ENTITY_VELOCITY(moCar_, V(0.0f, 0.0f, -7.0f));
            return false;
        }
        A::SET_ENTITY_VELOCITY(moCar_, V(0.0f, 0.0f, 0.0f));
        A::SET_VEHICLE_HANDBRAKE(moCar_, true);
        A::FREEZE_ENTITY_POSITION(moCar_, true);
        moFrozen_ = true;
        return true;
    }
    void MoArgs() {
        std::uint32_t c[28] = {};
        const auto f = [&](int at, float x) { std::memcpy(&c[at], &x, 4); };
        c[2] = 10, c[3] = 0x53424D30u, f(4, 1.0f);
        std::memcpy(&c[5], &moCar_.lo, 8), std::memcpy(&c[7], &moCar_.hi, 8);
        c[10] = 0x4AF2946Eu;
        f(12, wardhook::carX.load()), f(13, wardhook::carY.load()), f(14, wardhook::carZ.load()), f(16, wardhook::carH.load()), c[17] = 0xA7A53F4Cu;
        std::memcpy(&c[18], &ctx_.ped.lo, 8), std::memcpy(&c[20], &ctx_.ped.hi, 8);
        c[24] = 1;
        std::memcpy(wardhook::moArgs, c, 13 * 8), wardhook::moArgs[13] = 0;
    }
    void MoPace(double ms) {
        ++moFrames_, moWorst_ = std::max(moWorst_, ms);
        const double top = std::max(moUsual_ * 2.5, moUsual_ + 30.0);
        moPoints_ = ms > top * 2.0 ? moPoints_ / 2 : ms > top ? moPoints_ * 9 / 10 : ms < moUsual_ * 1.15 ? moPoints_ * 3 / 2 : moPoints_ * 5 / 4;
        moPoints_ = std::clamp(moPoints_, static_cast<int>(std::clamp(moUsual_ * 80.0, 700.0, 7000.0)), 20000);
        wardhook::mechOp(4, static_cast<unsigned long long>(moPoints_));
    }
    bool MoPrep(std::uint64_t now) {
        if (moReady_ || moPrepN_ >= 8) return true;
        if (now < moPrepAt_) return false;
        const std::uint64_t t = GetTickCount64();
        moReady_ = wardhook::mechOp(7, 0) != 0, ++moPrepN_, moPrepAt_ = GetTickCount64() + 700;
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic own: VYNE's tabs %s (%llu ms)", moReady_ ? "are ready" : "not ready yet", static_cast<unsigned long long>(GetTickCount64() - t));
        Log(b);
        return moReady_;
    }
    void MoTick(std::uint64_t now) {
        if (!wardhook::mechOp) return;
        LARGE_INTEGER q, hz;
        QueryPerformanceCounter(&q), QueryPerformanceFrequency(&hz);
        const double ms = moPrev_ ? static_cast<double>(q.QuadPart - moPrev_) * 1000.0 / static_cast<double>(hz.QuadPart) : 0.0;
        moPrev_ = q.QuadPart;
        if (!moStage_) {
            if (ms > 0.0 && ms < 100.0 && !soStage_) moUsual_ += (std::clamp(ms, 4.0, 50.0) - moUsual_) * 0.05;
            if (!moFirst_ && Valid(ctx_.ped)) moFirst_ = now;
            if (!moReady_ && moFirst_ && now > moFirst_ + 1500) { MoPrep(now); return; }
            if (!ctx_.inVehicle) moCarId_ = 0;
            else if (moReady_) {
                if (!moCarId_ && Valid(ctx_.veh)) moCarId_ = CgVehicleId(mny::Ptr(ctx_.veh)), moCarTab_ = 0, moSatAt_ = now;
                if (moCarId_ && moCarTab_ < 1000 && now > moSatAt_ + 1500 && !wardhook::menuUp.load()) {
                    if (wardhook::mechOp(8, moCarId_ | static_cast<unsigned long long>(moCarTab_) << 32)) ++moCarTab_;
                    else moCarTab_ = 1000;
                }
            }
            if (ctx_.inVehicle && now >= moLookAt_) moLookAt_ = now + 20000, wardhook::mechOp(0, 0);
            return;
        }
        const bool lost = !Valid(ctx_.ped) || A::IS_ENTITY_DEAD(ctx_.ped) || !Valid(moCar_) || !A::DOES_ENTITY_EXIST(moCar_) || !Same(A::GET_PED_IN_VEHICLE_SEAT(moCar_, -1), ctx_.ped) || A::IS_PLAYER_SWITCH_IN_PROGRESS();
        if (!lost) moLost_ = 0;
        else if (!moLost_) moLost_ = now;
        else if (now > moLost_ + 500 && moStage_ < 7) {
            if (moStage_ < 4 || (moStage_ == 4 && wardhook::moJob.exchange(0))) { MoEnd("not at the wheel any more", false); return; }
            Log("trainer: mechanic own: not at the wheel any more, closing");
            moOwed_ = 2, MoGo(7);
        }
        const int done = moBusy_ ? wardhook::moDone.load() : 0;
        if (moBusy_ && !done) {
            if (now < moJobAt_ + 4000 || !wardhook::moJob.exchange(0)) return;
            moBusy_ = false;
            if (moStage_ < 5) MoEnd("the story script never had a turn", true);
            else if (moJobNo_ == 4) ++moOwed_;
            return;
        }
        if (moBusy_) moBusy_ = false;
        const unsigned long long ctl = wardhook::moCtl.load();
        unsigned long long menu = 0;
        unsigned flags = 0, going = 0, up = 0, live = 0;
        if (ctl) vicat::SnapRead(&menu, ctl + 0x148, 8), vicat::SnapRead(&going, ctl + 0x170, 4), vicat::SnapRead(&up, ctl + 0x158, 4), vicat::SnapRead(&live, ctl + 0x20, 4);
        if (menu) vicat::SnapRead(&flags, menu + 0x60, 4);
        char b[200];
        switch (moStage_) {
        case 1: {
            const bool held = MoRest(now);
            const unsigned long long st = wardhook::mechOp(1, 0);
            const bool tabs = MoPrep(now);
            if (st == 0 || now > moAt_ + 9000) { MoEnd("the story's parts were not found", true); return; }
            if (held && tabs && st == 3) MoJob(1), MoGo(2);
            return;
        }
        case 2:
            if (done < 0) {
                if (moTold_++ < 1) { wardhook::mechOp(0, 1), MoGo(1); return; }
                MoEnd("not made", true);
                return;
            }
            MoGo(3);
            return;
        case 3:
            if (!wardhook::mechOp(2, 0)) { if (now > moAt_ + 5000) MoEnd("the menu did not settle", true); return; }
            MechCarTake(moCar_);
            MoArgs();
            if (wardhook::mechFree) wardhook::mechFree(true);
            moPoints_ = static_cast<int>(std::clamp(moUsual_ * 110.0, 1000.0, 7000.0)), moFrames_ = 0, moWorst_ = 0.0;
            wardhook::mechOp(4, static_cast<unsigned long long>(moPoints_));
            mechLetGo_ = mechSkipOut_ = mechStill_ = false, mechStillSaid_ = 0, mechStillUntil_ = 0, mechBrakeAt_ = 0, mechTabStep_ = 100;
            wardhook::menuUp.store(1);
            MoJob(2), MoGo(4);
            return;
        case 4:
            if (done < 0) { MoEnd("not started", true); return; }
            MoGo(5);
            return;
        case 5:
            if (flags & 0x10) {
                std::snprintf(b, sizeof(b), "trainer: mechanic own: OPEN %.2f s after the press (%d frames of loading, the longest %.0f ms, usually %.0f ms)", static_cast<double>(now - moPressed_) / 1000.0, moFrames_, moWorst_, moUsual_);
                Log(b);
                moTold_ = 3, moTimer_ = 0, moFails_ = 0;
                wardhook::mechOp(4, 1200);
                MoCarOnBrake();
                wardhook::moUp.store(true);
                MoGo(6);
                return;
            }
            if (menu && (flags & 4) && !going) { MoJob(3); return; }
            if (ms > 0.0) MoPace(ms);
            if (now > moAt_ + 17000) { Log("trainer: mechanic own: not open in time"); ++moFails_, moOwed_ = 2, MoGo(7); }
            return;
        case 6: {
            if (!menu || !up) {
                wardhook::menuUp.store(0), wardhook::exitCamUntil.store(now + 4000);
                moOwed_ = 1, MoGo(7);
                return;
            }
            const unsigned timer = static_cast<unsigned>(wardhook::mechOp(5, ctl));
            if (timer && timer != moTimer_) moTimer_ = timer, moTimerAt_ = now, moTold_ = 0;
            static constexpr unsigned kAt[3] = {500, 1000, 1700};
            if (moTimer_ && moTold_ < 3 && now >= moTimerAt_ + kAt[moTold_]) { ++moTold_; MoJob(moTold_ == 3 ? 6 : 5); }
            return;
        }
        case 7:
            if (wardhook::menuUp.load()) wardhook::menuUp.store(0), wardhook::exitCamUntil.store(now + 4000);
            if (moOwed_ > 0 && ctl) { --moOwed_; MoJob(4); return; }
            if ((menu || live) && now < moAt_ + 10000) return;
            moTold_ = 0;
            MoEnd(menu || live ? "the menu did not say it was over" : "closed", false);
            return;
        }
    }
    void MoCarOnBrake() {
        A::SET_VEHICLE_HANDBRAKE(moCar_, true);
        A::FREEZE_ENTITY_POSITION(moCar_, false);
        A::ACTIVATE_PHYSICS(moCar_);
        mechLetGo_ = true;
    }
