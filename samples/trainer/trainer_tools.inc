enum class Tk { Blow, Water, Jet, Clean, Mop, Sweep, Cut, Hit, Weld, Break, Pick, Toss, Info, Note, Remote, Map, Photo, Train, Fish, Stop, Eat, Drink, Smoke, Heal, Lotion, Pose, Fire, Rain };
static bool TkClick(Tk k) { return k == Tk::Pick || k == Tk::Toss || (k >= Tk::Info && k <= Tk::Photo) || (k >= Tk::Eat && k != Tk::Pose); }
struct ToolRow {
    const char *name, *model; unsigned way;
    Tk kind; const char *fx, *dict; float reach, up; const char* does; const char* clip = "base"; float phase = 0.0f, rate = 1.0f; int ms = 2600; char ph = 0;
};
#define TKD(x) "ambient@scenarios@" x "@average@base"
static constexpr ToolRow kWorkTools[] = {
    {"Leaf blower", "prop_am_leaf_blower_01a", 0, Tk::Blow, "ent_anm_tool_leaf_blower", TKD("stand@leafblower@male_a"), 1.3f, -0.7f, "Blows things and people away"},
    {"Litter picker", "prop_am_ped_grabber_rubbish_01a", 0, Tk::Pick, nullptr, TKD("stand@grabberarm@pickup@trash@female_a"), 1.0f, -0.8f, "Picks up the litter in front of you"},
    {"Trash bag", "prop_am_ped_bag_rubbish_02a", 0, Tk::Toss, nullptr, nullptr, 0, 0, "Throws the bag"},
    {"Broom", "prop_am_tool_broom_01a", 0, Tk::Sweep, "ent_anm_tool_broom_sweep", TKD("stand@sweep@withstrawbroom@male_a"), 1.0f, -0.9f, "Sweeps small things away"},
    {"Push broom", "prop_am_tool_broom_02a", 0, Tk::Sweep, "ent_anm_tool_broom_sweep", TKD("stand@sweep@withpushbroom@male_a"), 1.0f, -0.9f, "Sweeps small things away"},
    {"Mop", "prop_am_ped_mop_01a", 0, Tk::Mop, nullptr, TKD("stand@mop@floor@bucket@work@male_a"), 1.0f, -0.9f, "Cleans blood and marks off the ground"},
    {"Rake", "prop_am_tool_rake_01a", 0, Tk::Sweep, "ent_anm_tool_rake", TKD("stand@rake@male_a"), 1.2f, -0.9f, "Rakes small things away"},
    {"Hoe", "prop_am_tool_hoe_03a", 0, Tk::Hit, "ent_anm_tool_hoe_till_ground_hit", TKD("stand@till@soil@male_a"), 1.1f, -0.9f, "Hits what is in front of you"},
    {"Hammer", "prop_am_tool_hammer_01a", 0xD3BAB669u, Tk::Hit, "ent_anm_tool_crowbar_dust", TKD("stand@hammer@wall@male_a"), 0.8f, 0.3f, "Hits what is in front of you", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Sledgehammer", "prop_am_tool_sledgehammer_01a", 0x8A65B8F9u, Tk::Hit, "ent_anm_tool_hoe_till_ground_hit", TKD("stand@till@soil@male_a"), 1.1f, -0.9f, "Hits hard. It moves cars too"},
    {"Jackhammer", "prop_am_tool_jackhammer_01a", 0, Tk::Break, "ent_anm_tool_jackhammer", TKD("prop@jackhammer@ground@male_a"), 0.6f, -0.95f, "Breaks the ground open"},
    {"Weed wacker", "prop_am_weedwacker_01a", 0, Tk::Cut, "ent_anm_tool_weed_whacker_grass", TKD("stand@weedwacker@ground@male_a"), 1.3f, -0.9f, "Grass flies, and it hurts people"},
    {"Hedge trimmer", "prop_am_hedge_trimmer_01a", 0, Tk::Cut, "ent_anm_tool_HedgeTrimmer", TKD("stand@hedgetrimmer@male_a"), 1.1f, 0.1f, "Leaves fly, and it hurts people"},
    {"Hedge clippers", "prop_am_tool_shears_01a", 0, Tk::Cut, "ent_anm_tool_HedgeClippers", TKD("stand@hedgeclippers@male_a"), 0.9f, 0.1f, "Leaves fly, and it hurts people"},
    {"Drill", "prop_am_tool_drill_01a", 0, Tk::Cut, "ent_anm_tool_drill", TKD("stand@drill@wall@male_a"), 0.7f, 0.3f, "Hurts people and bursts tyres"},
    {"Angle grinder", "prop_am_tool_grinder_01a", 0x1AF2A4EFu, Tk::Cut, "ent_anm_tool_angle_grinder_sparks", TKD("kneel@anglegrinder@ground@male_a"), 0.7f, 0.2f, "Sparks fly. Hurts people and bursts tyres", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Welding torch", "prop_am_ped_welding_wand_anim_01a", 0x1AF2A4EFu, Tk::Weld, "ent_anm_tool_welding_sparks", TKD("kneel@weld@wall@male_a"), 0.7f, 0.2f, "Hold it on a car for 4 seconds to repair it", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Garden hose", "prop_am_ped_gardenhose_wand_anim_01a", 0x1AF2A4EFu, Tk::Water, "ent_anm_tool_hose_driveway", TKD("stand@hose@lawn@male_a"), 0.7f, 0.1f, "Puts out fires, washes cars and the ground", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Pressure washer", "prop_am_ped_pressurewasher_wand_anim_01a", 0x41311FCDu, Tk::Jet, "ent_anm_tool_pressure_washer", TKD("prop@pressurewasher@wall@male_a"), 1.0f, 0.0f, "Washes cars and the ground, and pushes people over", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Watering can", "prop_am_wateringcan_01a", 0, Tk::Water, "ent_anm_tool_watering_can", TKD("stand@wateringcan@planters@female_a"), 0.7f, 0.0f, "Puts out small fires and washes the ground"},
    {"Spray bottle", "prop_am_bottle_spray_01a", 0, Tk::Clean, "ent_anm_spray_bottle", "ambient@iteminteraction@misc@fob@righthand@male", 0.6f, 0.3f, "Squirts. It cleans the car in front of you", "aim_0", 0.12f, 1.3f},
    {"Window squeegee", "prop_am_cleaning_squeegee_01a", 0xD5537D10u, Tk::Clean, nullptr, TKD("stand@clean@window@male_a"), 0.6f, 0.3f, "Wipes the car in front of you clean", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Dustpan", "prop_am_tool_dustpan_01a", 0, Tk::Pick, nullptr, TKD("stand@sweep@withdustpan@male_a"), 1.0f, -0.8f, "Picks up the litter in front of you"},
    {"Traffic paddle", "prop_am_trafficpaddle_01a", 0xD3BAB669u, Tk::Stop, nullptr, TKD("stand@construction@flagger@male_a"), 0, 0, "Stops the traffic in front of you", "base", 0.0f, 1.0f, 2600, 'R'},
    {"Fishing rod", "w_sports_fishingrod_01", 0, Tk::Fish, nullptr, "gameplay@sports@fishing@shore@reeling@slow", 0, 0, "Face the water and wait for a catch. It goes into your last vehicle", "reel"},
    {"Dumbbell", "prop_am_dumbbell_01a", 0, Tk::Train, nullptr, TKD("stand@dumbbell@frontraises@male_a"), 0, 0, "Train for 20 seconds and your strength is full"},
    {"Clipboard", "prop_am_ped_clipboard_01a", 0, Tk::Info, nullptr, TKD("stand@clipboard@inventory@male_a"), 0, 0, "Tells you about the car or person in front of you"},
    {"Notebook", "prop_am_ped_notepad_01a", 0x67AA7B97u, Tk::Note, nullptr, TKD("stand@write@notebook@male_a"), 0, 0, "Writes this place into your Saved Locations", "base", 0.0f, 1.0f, 2600, 'L'},
    {"Tablet", "prop_am_tablet_01a", 0xF993E90Eu, Tk::Remote, nullptr, TKD("stand@tablet@male_a"), 0, 0, "Hacks the car in front of you: it stops and its alarm goes off"},
    {"Map", "prop_am_cs_kenton_map_01a", 0x67AA7B97u, Tk::Map, nullptr, TKD("stand@checkmap@male_a"), 0, 0, "Takes you to your waypoint"},
    {"Camera", "prop_am_camera_digital_01a", 0xE963CBE4u, Tk::Photo, nullptr, TKD("stand@camera@takephoto@male_a"), 0, 0, "Opens the Photo Studio", "base", 0.0f, 1.0f, 2600, 'R'},
};
#undef TKD
#include "trainer_things_data.inc"
static const ToolRow& TkRow(int i) { return i < static_cast<int>(std::size(kWorkTools)) ? kWorkTools[i] : kThings[i - static_cast<int>(std::size(kWorkTools))]; }
static constexpr int kTkAll = static_cast<int>(std::size(kWorkTools) + std::size(kThings));
struct ToolLong { int axis; float lo, hi; };
static constexpr ToolLong kToolLong[] = {{0, -0.127f, 0.842f}, {0, -0.400f, 0.402f}, {2, -0.309f, 0.294f}, {2, -0.019f, 1.323f}, {2, 0.000f, 1.360f}, {2, -0.001f, 1.883f}, {2, 0.000f, 1.500f}, {2, 0.000f, 1.480f}, {2, -0.148f, 0.194f}, {2, -0.137f, 0.780f}, {2, -0.948f, 0.151f}, {1, -0.624f, 0.695f}, {0, -0.110f, 1.028f}, {1, -0.311f, 0.208f}, {1, -0.237f, 0.223f}, {1, -0.251f, 0.284f}, {0, -0.237f, 0.125f}, {0, -0.093f, 0.094f}, {1, -0.167f, 0.894f}, {0, -0.178f, 0.283f}, {2, 0.000f, 0.326f}, {0, -0.125f, 0.125f}, {2, 0.000f, 0.965f}, {2, 0.000f, 2.674f}, {0, 0.0f, 0.0f}, {0, -0.114f, 0.114f}, {2, 0.000f, 0.318f}, {1, -0.073f, 0.073f}, {1, -0.143f, 0.144f}, {0, -0.162f, 0.163f}, {1, -0.187f, 0.046f}};
static_assert(std::size(kToolLong) == std::size(kWorkTools));
struct ToolNow {
    int stage = 0, at = -1, fx = 0, tries = 0, picked = 0, backs = 0; bool on = false, anim = false;
    int pose = 0; std::uint64_t poseAt = 0, dropAt = 0, t = 0, from = 0, act = 0, ask = 0, till = 0, list = 0, animAt = 0, carAt = 0; Ref car{};
    std::uint64_t wind = 0, windAt = 0; float windWas = 0, windTop = 0, windV = 0; bool windPlays = false;
} tool_;
std::vector<Ref> toolThings_;
bool toolDown_ = true;
int toolSaid_ = 0;
std::vector<int> toolNoAnim_;
bool ToolStill(int i) const { return std::find(toolNoAnim_.begin(), toolNoAnim_.end(), i) != toolNoAnim_.end(); }
void ToolLog(const std::string& what) { Log(std::string("trainer: tool: ") + TkRow(tool_.at).name + ": " + what); }
void ToolRest() {
    if (!tool_.on) return;
    tool_.on = false, tool_.from = 0;
    if (TkRow(tool_.at).kind != Tk::Remote) tool_.car = Ref{}, tool_.carAt = 0;
    if (tool_.fx > 0) fxGone_.push_back({tool_.fx, 0});
    tool_.fx = 0;
    if (tool_.anim && !TkRow(tool_.at).ph && Valid(ctx_.ped) && exists_("STOP_ANIM_TASK"))
        A::STOP_ANIM_TASK(ctx_.ped, static_cast<std::int32_t>(vicat::Joaat(TkRow(tool_.at).dict)), static_cast<std::int32_t>(vicat::Joaat(TkRow(tool_.at).clip)), -8.0f);
    tool_.anim = false;
}
void ToolEnd() {
    ToolRest();
    if (tool_.pose && Valid(ctx_.ped) && exists_("STOP_ANIM_TASK")) { const ToolRow& k = TkRow(tool_.at); A::STOP_ANIM_TASK(ctx_.ped, static_cast<std::int32_t>(vicat::Joaat(k.dict)), static_cast<std::int32_t>(vicat::Joaat(k.clip)), -8.0f); }
    tool_ = ToolNow{}, holdForce_ = 0, holdPh_ = 0;
}
bool ToolHold() {
    const ToolRow& k = TkRow(tool_.at);
    if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) HoldDelete(heldMine_);
    heldMine_ = Ref{}, holdBeast_ = false, holdId_ = 0, holdAgain_ = 0;
    const Ref before = lastSpawned_;
    EnsurePedNames();
    PropSpawnKey(PedKey(k.model), k.name);
    if (!propWait_) return false;
    hold_.stage = 1, hold_.before = before, hold_.model = propWait_, hold_.end = GetTickCount64() + 25000, hold_.name = SvUp(k.name), hold_.food = false;
    holdPlain_ = true, holdAsked_ = false, holdForce_ = k.way, holdPh_ = k.ph;
    tool_.stage = 1, tool_.t = GetTickCount64();
    return true;
}
static constexpr std::uint32_t kRod = 0xF71EAF88u;
bool ToolRodOut() {
    std::uint32_t hand = 0;
    A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&hand), 0, true);
    return hand == kRod;
}
bool ToolRodAway() {
    if (!Valid(ctx_.ped) || !ToolRodOut()) return false;
    A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0), heldWeapon_ = 0;
    return true;
}
void ToolRodGive() {
    unsigned long long size = 0;
    tool_.stage = 1, tool_.t = tool_.ask = GetTickCount64();
    if (!A::HAS_PED_GOT_WEAPON(ctx_.ped, kRod, 0, false)) ToolLog("given: " + std::to_string(vicat::GiveWeapon(vicat::TitleBase(&size), kRod, 0)));
}
bool ToolHas() { return TkRow(tool_.at).kind == Tk::Fish ? ToolRodOut() : HoldingMine(); }
void ToolGo(int i) {
    if (!std::strcmp(TkRow(i).name, "Sledgehammer")) { GearGo(0); return; }
    if (lpNow_ != LP_NONE) LpType(LP_NONE);
    if (!exists_("TASK_CARRIABLE") || !exists_("_GET_FIRST_ENTITY_PED_IS_CARRYING")) { WswSay("NOT POSSIBLE ON THIS GAME VERSION"); return; }
    if (hold_.stage || propWait_) { WswSay("WAIT, THE LAST ONE IS STILL COMING"); return; }
    if (!Valid(ctx_.ped) || ctx_.inVehicle || A::IS_ENTITY_IN_AIR(ctx_.ped)) { WswSay("STAND ON THE GROUND FIRST, NOT IN A VEHICLE"); return; }
    ToolEnd();
    if (food_.on || food_.want) { FoodEnd(); if (Using()) A::CLEAR_PED_TASKS(ctx_.ped, true, false); }
    if (const Ref r = A::_GET_FIRST_ENTITY_PED_IS_CARRYING(ctx_.ped); Valid(r) && A::DOES_ENTITY_EXIST(r) && !Same(r, wear_)) A::DETACH_CARRIABLE_ENTITY(r, false, false);
    tool_.at = i;
    if (TkRow(i).kind != Tk::Fish) ToolRodAway();
    else {
        if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) HoldDelete(heldMine_);
        heldMine_ = Ref{}, holdBeast_ = false, holdId_ = 0, holdAgain_ = 0;
        ToolRodGive();
        return;
    }
    if (!ToolHold()) tool_ = ToolNow{}, WswSay(SvUp(TkRow(i).name) + ": TRY AGAIN IN A MOMENT");
}
void ToolFx(std::uint64_t now, const Vec3& at, const Vec3& f) {
    const ToolRow& k = TkRow(tool_.at);
    if (!k.fx) return;
    if (k.kind == Tk::Hit || k.kind == Tk::Sweep) return;
    if (!FxOwner() || !shvi::native_exists("_0x98DF1D7AC33CD18C")) return;
    if (tool_.anim && (k.kind == Tk::Water || k.kind == Tk::Jet)) return;
    const Vec3 rot = V(0, 0, std::atan2(f.y, f.x));
    if (k.kind == Tk::Clean && (now - tool_.from) % 750 > 300) {
        if (tool_.fx > 0) A::STOP_PARTICLE_FX_LOOPED(tool_.fx, false), tool_.fx = 0, tool_.tries = 0;
        return;
    }
    if (tool_.fx > 0) { A::SET_PARTICLE_FX_LOOPED_OFFSETS(tool_.fx, at, rot); return; }
    if (tool_.tries > 40) return;
    ++tool_.tries;
    A::REQUEST_NAMED_PTFX_ASSET(static_cast<std::int32_t>(kFxEnt));
    if (!(RawNative("HAS_NAMED_PTFX_ASSET_LOADED", {kFxEnt})[0] & 0xFF)) return;
    A::USE_PARTICLE_FX_ASSET(static_cast<std::int32_t>(kFxEnt));
    const int got = static_cast<int>(RawNative("_0x98DF1D7AC33CD18C", {vicat::Joaat(k.fx), PackXY(at), shvi_f2u(at.z), PackXY(rot), shvi_f2u(rot.z), W8f(k.kind == Tk::Blow ? 1.6f : 1.2f), 0, 0, 0, 0, 0})[0]);
    if (got > 0) { tool_.fx = got; if (k.kind != Tk::Clean) ToolLog("effect on"); }
    else if (tool_.tries == 40) ToolLog("the game shows no effect for it");
    (void)now;
}
bool ToolMayMove(const Ref& r) const { return Valid(r) && A::DOES_ENTITY_EXIST(r) && !Same(r, heldMine_) && !Same(r, wear_) && !Same(r, ctx_.ped) && !(RawNative("IS_ENTITY_ATTACHED", {r.lo, r.hi})[0] & 0xFF); }
float ToolFront(const Ref& r, const Vec3& me, const Vec3& f, float reach, float cone) const {
    const Vec3 p = A::GET_ENTITY_COORDS(r, false);
    const float x = p.x - me.x, y = p.y - me.y, d = std::sqrt(x * x + y * y);
    if (!std::isfinite(d) || d > reach || std::fabs(p.z - me.z) > 2.2f) return -1.0f;
    return d < 0.5f || (x * f.x + y * f.y) / d > cone ? d : -1.0f;
}
void ToolPush(const Ref& r, const Vec3& me, const Vec3& f, float speed, float up) {
    const Vec3 p = A::GET_ENTITY_COORDS(r, false);
    const Vec3 d = W8Norm(V(p.x - me.x + f.x, p.y - me.y + f.y, 0), f);
    A::SET_ENTITY_VELOCITY(r, V(d.x * speed, d.y * speed, up));
}
bool ToolSmall(const Ref& r) {
    if (oeNames_.empty()) OeName(ModelOf(r));
    const auto it = oeNames_.find(ModelOf(r));
    if (it == oeNames_.end()) return false;
    const std::string n = it->second;
    for (const char* no : {"machine", "stand", "crate", "pallet", "dispenser", "shelf", "table", "rack", "card_", "paint", "mission", "_gas", "fridge", "sign"}) if (n.find(no) != std::string::npos) return false;
    for (const char* yes : {"_rub_", "litter", "rubbish", "binbag", "trash", "_bottle", "_soda_", "_beer_", "_cup", "snack", "cigarette", "_can_", "wrapper", "newspaper", "drinkable", "bag_poop", "_ped_poo"})
        if (n.find(yes) != std::string::npos) return true;
    return false;
}
bool ToolFacing(const Vec3& me, const Vec3& f, float far_, Ref* r) {
    for (float side : {0.0f, 0.35f, -0.35f}) for (float low : {0.15f, 0.55f}) {
        const float x = me.x + f.y * side, y = me.y - f.x * side;
        if (PunchInWay(V(x, y, me.z + 0.1f), V(x + f.x * far_, y + f.y * far_, me.z - low), r) && A::IS_ENTITY_A_VEHICLE(*r)) return true;
    }
    return false;
}
void ToolHurt(const Ref& p, int much) { if (!A::IS_ENTITY_DEAD(p)) A::APPLY_DAMAGE_TO_PED(p, much, 0, ctx_.ped, false, 0x5595784Fu); }
void ToolTyre(const Ref& car, const Vec3& me) {
    const Vec3 c = A::GET_ENTITY_COORDS(car, false), f = A::GET_ENTITY_FORWARD_VECTOR(car);
    const float x = me.x - c.x, y = me.y - c.y, front = x * f.x + y * f.y, right = x * f.y - y * f.x;
    const int w = (front > 0.0f ? 0 : 4) + (right > 0.0f ? 1 : 0);
    if (A::IS_VEHICLE_TYRE_BURST(car, w, false)) return;
    A::SET_VEHICLE_TYRE_BURST(car, w, false, 1000.0f);
    ToolLog("burst tyre " + std::to_string(w));
}
void ToolHalt(const Ref& car) {
    if (Same(car, ctx_.veh) || !A::IS_ENTITY_A_VEHICLE(car)) return;
    const float s = A::GET_ENTITY_SPEED(car);
    if (!std::isfinite(s) || s < 0.3f) return;
    const Vec3 v = A::GET_ENTITY_FORWARD_VECTOR(car);
    const float to = s < 2.0f ? 0.0f : s * 0.6f;
    A::SET_ENTITY_VELOCITY(car, V(v.x * to, v.y * to, v.z * to - 0.3f));
}
void ToolRun(const char* id) { if (Feature* q = Find(id); q && q->run) ToolLog(std::string("does ") + id), q->run(ctx_, *q); else WswSay("NOT POSSIBLE ON THIS GAME VERSION"); }
Ref ToolNearest(const Vec3& me, const Vec3& f, float reach, bool people) {
    Ref best{}; float d = 1e9f;
    for (std::uint32_t kind : {SHVI_ENTITY_VEHICLE, SHVI_ENTITY_PED}) {
        if (kind == SHVI_ENTITY_PED && !people) continue;
        for (const Ref& r : Nearby(ctx_, kind, reach, true, 32)) if (ToolMayMove(r)) if (const float q = ToolFront(r, me, f, reach, 0.6f); q >= 0.0f && q < d) d = q, best = r;
    }
    return best;
}
bool ToolTip(const Vec3& me, const Vec3& f, Vec3* out) {
    if (tool_.at >= static_cast<int>(std::size(kToolLong))) return false;
    const ToolLong& l = kToolLong[tool_.at];
    if (l.lo == l.hi || !exists_("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS")) return false;
    const auto end = [&](float v) { return A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(heldMine_, V(l.axis == 0 ? v : 0.0f, l.axis == 1 ? v : 0.0f, l.axis == 2 ? v : 0.0f)); };
    const Vec3 a = end(l.lo), b = end(l.hi);
    const bool first = TkRow(tool_.at).up < -0.5f ? a.z < b.z : W8Dot(W8Sub(a, b), f) > 0.0f;
    *out = first ? a : b;
    return std::isfinite(out->x + out->y + out->z) && W8Len(W8Sub(*out, me)) < 2.6f;
}
void ToolWork(std::uint64_t now, const Vec3& me, const Vec3& f, const Vec3& at) {
    const ToolRow& k = TkRow(tool_.at);
    const Vec3 ground = V(me.x + f.x * 1.3f, me.y + f.y * 1.3f, me.z - 0.9f);
    if (now >= tool_.list && (k.kind == Tk::Blow || k.kind == Tk::Jet || k.kind == Tk::Sweep || k.kind == Tk::Cut || k.kind == Tk::Hit || k.kind == Tk::Break || k.kind == Tk::Stop)) {
        tool_.list = now + 300;
        if (k.kind == Tk::Stop) toolThings_ = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 24.0f, true, 32);
        else toolThings_ = Nearby(ctx_, SHVI_ENTITY_PED, 9.0f, true, 24);
        if (k.kind != Tk::Cut && k.kind != Tk::Break && k.kind != Tk::Stop) for (const Ref& r : Nearby(ctx_, SHVI_ENTITY_OBJECT, 8.0f, true, 32)) toolThings_.push_back(r);
    }
    if (now < tool_.act) return;
    const bool first = tool_.act == 0;
    switch (k.kind) {
    case Tk::Blow: case Tk::Jet: {
        tool_.act = now + 120;
        const bool jet = k.kind == Tk::Jet;
        for (const Ref& r : toolThings_) {
            if (!ToolMayMove(r)) continue;
            const float d = ToolFront(r, me, f, 7.5f, 0.78f);
            if (d < 0.0f) continue;
            const float s = 1.0f - d / 8.5f;
            if (!A::IS_ENTITY_A_PED(r)) { ToolPush(r, me, f, (jet ? 6.0f : 11.0f) * s, 2.2f * s); continue; }
            if (d < 4.5f && !A::IS_PED_A_PLAYER(r)) mny::Ragdoll(mny::Ptr(r), 900, 1800), ToolPush(r, me, f, 8.0f * s, 1.5f * s);
        }
        if (!jet) return;
        [[fallthrough]];
    }
    case Tk::Water: case Tk::Clean: {
        tool_.act = now + 150;
        if (k.kind != Tk::Clean) {
            for (float d : {1.5f, 3.5f}) A::STOP_FIRE_IN_RANGE(V(me.x + f.x * d, me.y + f.y * d, me.z - 0.5f), 1.8f);
            A::WASH_DECALS_IN_RANGE(ground, 1.8f, 0.25f);
        }
        Ref r{};
        if (!ToolFacing(me, f, k.kind == Tk::Clean ? 2.2f : 4.0f, &r) || !A::IS_ENTITY_A_VEHICLE(r)) { tool_.car = Ref{}; return; }
        if (!Same(r, tool_.car)) tool_.car = r, tool_.carAt = now;
        A::WASH_DECALS_FROM_VEHICLE(r, 0.2f);
        if (tool_.carAt && now > tool_.carAt + 2000) tool_.carAt = 0, A::SET_VEHICLE_DIRT_LEVEL(r, 0.0f), ToolLog("car washed"), WswSay("THE CAR IS CLEAN", 2000);
        return;
    }
    case Tk::Mop: tool_.act = now + 250; A::WASH_DECALS_IN_RANGE(ground, 1.3f, 0.35f); if (now > tool_.from + 1500) A::REMOVE_DECALS_IN_RANGE(ground, 1.0f); return;
    case Tk::Sweep:
        tool_.act = now + 750;
        W8Shoot(kFxEnt, k.fx, at, 1.0f);
        for (const Ref& r : toolThings_) if (ToolMayMove(r) && !A::IS_ENTITY_A_PED(r) && ToolFront(r, me, f, 2.4f, 0.3f) >= 0.0f) ToolPush(r, me, f, 3.2f, 0.5f);
        return;
    case Tk::Cut: {
        tool_.act = now + 250;
        for (const Ref& r : toolThings_) if (ToolMayMove(r) && !A::IS_PED_A_PLAYER(r) && ToolFront(r, me, f, 1.9f, 0.55f) >= 0.0f) ToolHurt(r, 14);
        if (k.dict && !std::strstr(k.dict, "drill")) return;
        Ref r{};
        if (!ToolFacing(me, f, 1.8f, &r) || !A::IS_ENTITY_A_VEHICLE(r)) { tool_.car = Ref{}; return; }
        if (!Same(r, tool_.car)) tool_.car = r, tool_.carAt = now;
        if (tool_.carAt && now > tool_.carAt + 1200) tool_.carAt = now, ToolTyre(r, me);
        return;
    }
    case Tk::Hit: {
        if (first) { tool_.act = now + 350; return; }
        tool_.act = now + 900;
        const bool big = k.way == 0x8A65B8F9u;
        W8Shoot(kFxEnt, k.fx, at, 1.0f);
        int hit = 0;
        for (const Ref& r : toolThings_) {
            if (!ToolMayMove(r) || ToolFront(r, me, f, 2.1f, 0.5f) < 0.0f) continue;
            ++hit;
            if (!A::IS_ENTITY_A_PED(r)) { ToolPush(r, me, f, big ? 12.0f : 6.0f, 2.5f); continue; }
            if (A::IS_PED_A_PLAYER(r)) continue;
            mny::Ragdoll(mny::Ptr(r), 1500, 2500), ToolPush(r, me, f, big ? 9.0f : 4.0f, big ? 3.0f : 1.0f), ToolHurt(r, big ? 90 : 40);
        }
        Ref r{};
        if (big && ToolFacing(me, f, 2.3f, &r) && A::IS_ENTITY_A_VEHICLE(r)) ++hit, A::SET_ENTITY_VELOCITY(r, V(f.x * 4.0f, f.y * 4.0f, 0.8f));
        if (hit) ToolLog("hit " + std::to_string(hit));
        return;
    }
    case Tk::Weld: {
        tool_.act = now + 200;
        Ref r{};
        if (!ToolFacing(me, f, 2.2f, &r) || !A::IS_ENTITY_A_VEHICLE(r)) { tool_.car = Ref{}; return; }
        if (!Same(r, tool_.car)) tool_.car = r, tool_.carAt = now, WswSay("KEEP HOLDING TO REPAIR IT", 2500);
        if (tool_.carAt && now > tool_.carAt + 4000) tool_.carAt = 0, A::SET_VEHICLE_FIXED(r), ToolLog("car repaired"), WswSay("THE CAR IS REPAIRED", 2500);
        return;
    }
    case Tk::Break: {
        tool_.act = now + 1400;
        for (const Ref& r : toolThings_) if (ToolMayMove(r) && !A::IS_PED_A_PLAYER(r) && ToolFront(r, me, f, 1.5f, 0.4f) >= 0.0f) mny::Ragdoll(mny::Ptr(r), 1500, 2500), ToolHurt(r, 30);
        if (first) return;
        Vec3 g{}, n{};
        if (!W8Floor(V(at.x, at.y, me.z), 0.6f, &g, &n) || std::fabs(g.z - me.z) > 2.0f) return;
        WorldNeeds();
        int here = 0;
        for (const Crack& c : crk_) if (W8Len(W8Sub(c.at, g)) < 0.5f) ++here;
        if (here < 2 && crk_.size() < 40) crk_.push_back({g, n, W8Norm(W8Sub(V(1, 0, 0), Mul(n, n.x)), V(1, 0, 0)), W8Rand(1.1f, 1.6f), 0.18f, 0.0f, 2 + (std::rand() & 1), 0, now, now + 60000, 0.5f});
        return;
    }
    case Tk::Stop:
        tool_.act = now + 150;
        for (const Ref& r : toolThings_) if (ToolMayMove(r) && ToolFront(r, me, f, 22.0f, 0.55f) >= 0.0f) ToolHalt(r);
        return;
    case Tk::Train:
        tool_.act = now + 500;
        if (tool_.carAt == 1 || now < tool_.from + 20000) { if (first) WswSay("KEEP HOLDING FOR 20 SECONDS", 2500); return; }
        tool_.carAt = 1;
        StatAsk(4, 5); ToolLog("strength full"); WswSay("YOUR STRENGTH IS FULL", 2500);
        return;
    case Tk::Fish: {
        tool_.act = now + 500;
        if (first) {
            bool water = false;
            for (float d : {3.0f, 6.0f, 10.0f}) {
                alignas(16) float w[4] = {};
                const Vec3 p = V(me.x + f.x * d, me.y + f.y * d, me.z + 1.0f);
                float g = -1000.0f;
                if (!A::GET_WATER_HEIGHT_NO_WAVES(p, reinterpret_cast<std::uint64_t>(w)) || !std::isfinite(w[0]) || w[0] < me.z - 12.0f || w[0] > me.z + 1.5f) continue;
                if (!VgGround(p.x, p.y, p.z, &g) || g < w[0] - 0.2f) water = true;
            }
            tool_.carAt = water ? now + 6000 + static_cast<std::uint64_t>(std::rand() % 9000) : 0;
            WswSay(water ? "KEEP HOLDING AND WAIT FOR A BITE" : "FACE THE WATER FIRST", 2500);
            return;
        }
        if (!tool_.carAt || now < tool_.carAt) return;
        tool_.carAt = now + 6000 + static_cast<std::uint64_t>(std::rand() % 9000);
        static constexpr const char* kCatch[] = {"Leonida Stone Crab", "Blue Land Crab", "Snapping Turtle", "Softshell Turtle"};
        const char* want = kCatch[std::rand() % 4];
        for (const auto& r : item_cat::kItems) if (r.cat == 12 && !std::strcmp(r.name, want)) {
            ToolLog(std::string("caught ") + want);
            WswSay("YOU CAUGHT: " + SvUp(want), 2500);
            ItGive(r.id, r.name, 1, true);
            break;
        }
        return;
    }
    default: return;
    }
}
struct ToolFly { Ref r; std::uint64_t till; bool heavy; };
std::vector<ToolFly> toolFly_;
std::vector<Ref> toolLeft_;
std::uint64_t toolFlyAt_ = 0;
bool ToolHeavy() const { const char* m = TkRow(tool_.at).model; for (const char* w : {"_tank", "_tyre", "_rim", "oven", "_tv_", "box", "crate", "case", "_pack_", "paint", "stereo", "dumbbell"}) if (std::strstr(m, w)) return true; return false; }
void ToolLetFly(std::uint64_t now, const Vec3& f) {
    const Ref r = heldMine_;
    Vec3 d = f;
    if (exists_("GET_FINAL_RENDERED_CAM_ROT")) {
        const Vec3 c = A::GET_FINAL_RENDERED_CAM_ROT(2);
        if (std::isfinite(c.x + c.z)) d = V(-std::sin(c.z) * std::cos(c.x), std::cos(c.z) * std::cos(c.x), std::sin(c.x));
    }
    const bool heavy = ToolHeavy();
    const float s = heavy ? 11.0f : 20.0f;
    A::DETACH_CARRIABLE_ENTITY(r, false, false);
    heldMine_ = Ref{};
    A::SET_ENTITY_VELOCITY(r, V(d.x * s, d.y * s, d.z * s + 3.0f));
    toolFly_.push_back({r, now + 2000, heavy});
    toolLeft_.push_back(r);
    if (toolLeft_.size() > 12) {
        const Ref o = toolLeft_.front();
        toolLeft_.erase(toolLeft_.begin());
        if (A::DOES_ENTITY_EXIST(o) && !(RawNative("IS_ENTITY_ATTACHED", {o.lo, o.hi})[0] & 0xFF)) HoldDelete(o);
    }
    ToolLog("thrown");
    ToolEnd();
}
unsigned ToolSwing() const { return ToolHeavy() ? vicat::Joaat("gameplay@combat@generic@normal@stand@thrown_projectile@aim@lf_rh_throw@item_small_1h@underhand") : vicat::Joaat("gameplay@combat@generic@normal@stand@thrown_projectile@aim@lf_rh_throw@item_small_1h@overhand"); }
void ToolThrow(std::uint64_t now, const Vec3&) { if (!tool_.wind) ToolRest(), tool_.wind = tool_.windAt = now; }
void ToolWind(std::uint64_t now) {
    const Vec3 f = W8Norm(V(A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped).x, A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped).y, 0), V(0, 1, 0));
    if (!tool_.windPlays) {
        const unsigned dict = ToolSwing();
        if (mny::ClipDictReady(dict) && mny::PlayAnim(mny::Ptr(ctx_.ped), dict, vicat::Joaat("aim_0"), false, true, false, 0.0f, 1.35f, 12.0f)) tool_.windPlays = true, tool_.wind = tool_.windAt = now, tool_.windWas = 0, tool_.windTop = tool_.windV = 0;
        else if (now > tool_.wind + 700) ToolLog("its throwing movement is not there"), ToolLetFly(now, f);
        return;
    }
    if (now < tool_.windAt + 12) return;
    const float ahead = W8Dot(W8Sub(A::GET_ENTITY_COORDS(heldMine_, false), A::GET_ENTITY_COORDS(ctx_.ped, true)), f), dt = static_cast<float>(now - tool_.windAt) / 1000.0f;
    if (tool_.windWas != 0) tool_.windV += ((ahead - tool_.windWas) / dt - tool_.windV) * 0.6f;
    tool_.windWas = ahead, tool_.windAt = now;
    if (now < tool_.wind + 200) return;
    tool_.windTop = std::max(tool_.windTop, tool_.windV);
    if ((tool_.windTop > 2.5f && tool_.windV < tool_.windTop * 0.8f) || now > tool_.wind + 1300) {
        char b[96]; std::snprintf(b, sizeof(b), "let go after %llu ms, the hand was %.1f m/s fast", static_cast<unsigned long long>(now - tool_.wind), tool_.windTop);
        ToolLog(b), ToolLetFly(now, f);
    }
}
void ToolFlyTick(std::uint64_t now) {
    if (toolFly_.empty() || now < toolFlyAt_ || !Valid(ctx_.ped)) return;
    toolFlyAt_ = now + 50;
    const std::vector<Ref> people = Nearby(ctx_, SHVI_ENTITY_PED, 40.0f, true, 48);
    std::erase_if(toolFly_, [&](const ToolFly& t) {
        if (now > t.till || !A::DOES_ENTITY_EXIST(t.r)) return true;
        const Vec3 p = A::GET_ENTITY_COORDS(t.r, false);
        for (const Ref& q : people) {
            if (Same(q, ctx_.ped) || A::IS_PED_A_PLAYER(q) || A::IS_ENTITY_DEAD(q)) continue;
            const Vec3 c = A::GET_ENTITY_COORDS(q, false);
            if (std::fabs(c.x - p.x) > 0.7f || std::fabs(c.y - p.y) > 0.7f || std::fabs(c.z - p.z) > 1.2f) continue;
            mny::Ragdoll(mny::Ptr(q), 1500, 2500);
            ToolHurt(q, t.heavy ? 40 : 5);
            Log(std::string("trainer: tool: the throw hit ") + (t.heavy ? "hard" : "someone"));
            return true;
        }
        return false;
    });
}
void ToolHealth(int much) {
    const int top = A::GET_ENTITY_MAX_HEALTH(ctx_.ped, false), is = static_cast<int>(A::GET_ENTITY_HEALTH(ctx_.ped));
    if (is > 0 && top > is) A::SET_ENTITY_HEALTH(ctx_.ped, std::min(top, is + much), Ref{}, false, false);
}
void ToolClick(std::uint64_t now, const Vec3& me, const Vec3& f) {
    const ToolRow& k = TkRow(tool_.at);
    if (k.kind == Tk::Toss) {
        ToolThrow(now, f);
        return;
    }
    tool_.ask = 0;
    switch (k.kind) {
    case Tk::Eat: ++tool_.picked, ToolHealth(25), ToolLog("a bite"); return;
    case Tk::Drink:
        if (tool_.picked >= 3) { ToolThrow(now, f); return; }
        if (++tool_.picked == 3) WswSay("EMPTY. CLICK AGAIN THROWS IT", 2500);
        ToolHealth(15), ToolLog("a sip");
        return;
    case Tk::Smoke: W8Shoot(kFxEnt, "ent_anm_smoking_cig_exhale_mth", V(me.x + f.x * 0.2f, me.y + f.y * 0.2f, me.z + 0.68f), 1.0f, static_cast<std::uint64_t>(k.ms > 1200 ? k.ms - 900 : 300)); ToolLog("a drag"); return;
    case Tk::Heal: ToolHealth(100000), ToolLog("healed"), WswSay("YOUR HEALTH IS FULL", 2000); return;
    case Tk::Lotion: A::STOP_ENTITY_FIRE(ctx_.ped, true, true), A::CLEAR_PED_BLOOD_DAMAGE(ctx_.ped), ToolLog("rubbed on"); return;
    case Tk::Rain: for (int i = 0; i < 3; ++i) W8Shoot(kFxEnt, "ent_anm_paper_cash_make_it_rain_v2", V(me.x + f.x * 0.6f, me.y + f.y * 0.6f, me.z + 0.6f), 1.2f, static_cast<std::uint64_t>(i * 350)); ToolLog("money rains"); return;
    case Tk::Fire: {
        const Ref r = ToolNearest(me, f, 3.5f, true);
        if (!Valid(r)) { WswSay("NOBODY AND NO CAR IN FRONT OF YOU", 1800); return; }
        A::START_ENTITY_FIRE(r, 1.0f, 0, 0), ToolLog("set on fire");
        return;
    }
    case Tk::Note: ToolRun("leo10.locsave"); return;
    case Tk::Map: ToolRun("tp.waypoint"); return;
    case Tk::Photo: ToolRun("leo.studio"); return;
    case Tk::Remote: {
        const Ref r = ToolNearest(me, f, 30.0f, false);
        if (!Valid(r)) { WswSay("NO CAR IN FRONT OF YOU", 1800); return; }
        A::SET_VEHICLE_ALARM(r, true);
        tool_.car = r, tool_.carAt = now + 3000;
        ToolLog("car hacked"); WswSay("HACKED: " + SvUp(SvCarName(ModelOf(r))), 2000);
        return;
    }
    case Tk::Info: {
        const Ref r = ToolNearest(me, f, 8.0f, true);
        if (!Valid(r)) { WswSay("NOBODY AND NO CAR IN FRONT OF YOU", 1800); return; }
        char b[160];
        if (A::IS_ENTITY_A_VEHICLE(r)) std::snprintf(b, sizeof(b), "%s: BODY %.0f%%, ENGINE %.0f%%", SvUp(SvCarName(ModelOf(r))).c_str(), A::GET_VEHICLE_BODY_HEALTH(r) / 10.0f, A::GET_VEHICLE_ENGINE_HEALTH(r) / 10.0f);
        else { const char* n = PedName(ModelOf(r)); std::snprintf(b, sizeof(b), "%s: HEALTH %d", SvUp(n ? n : "Person").c_str(), static_cast<int>(A::GET_ENTITY_HEALTH(r))); }
        WswSay(b, 4000);
        return;
    }
    default: break;
    }
    if (!FxOwner()) { tool_.ask = now + 30; return; }
    for (const Ref& r : Nearby(ctx_, SHVI_ENTITY_OBJECT, 3.0f, true, 32)) {
        if (!ToolMayMove(r) || ToolFront(r, me, f, 2.8f, 0.2f) < 0.0f || !ToolSmall(r)) continue;
        const std::string name = OeName(ModelOf(r));
        TakeIt(r, true, true);
        HoldDelete(r);
        ++tool_.picked;
        ToolLog("picked up " + name);
        WswSay("LITTER PICKED UP: " + std::to_string(tool_.picked), 1800);
        return;
    }
    WswSay("NO LITTER IN FRONT OF YOU", 1500);
}
void ToolTick(std::uint64_t now) {
    ToolFlyTick(now), GearTick(now);
    if (!tool_.stage) { toolDown_ = true; return; }
    if (!Valid(ctx_.ped) || ctx_.inVehicle || A::IS_ENTITY_DEAD(ctx_.ped)) { ToolLog("over"); ToolEnd(); return; }
    const ToolRow& k = TkRow(tool_.at);
    const mny::Pad pad = mny::ReadPad();
    const bool mine = !gcUp_ && !searching_ && !GcMenuUp(now) && mny::GameFocused() && !(hkMenu_ && hkMenu_->IsOpen()) && !A::IS_PED_RAGDOLL(ctx_.ped);
    bool down = mine && mny::FireHeld(pad);
    const bool click = down && !toolDown_;
    toolDown_ = mny::FireHeld(pad);
    static const std::uint32_t kHit[] = {HashName32("INPUT_ATTACK"), HashName32("INPUT_ATTACK2"), HashName32("INPUT_MELEE_ATTACK_ALTERNATE"), HashName32("INPUT_MELEE_ATTACK"), HashName32("INPUT_MELEE_ATTACK_LIGHT"), HashName32("INPUT_MELEE_ATTACK_HEAVY")};
    for (std::uint32_t h : kHit) A::DISABLE_CONTROL_ACTION(0, h, false);
    if (tool_.stage == 1) {
        if (hold_.stage) return;
        if (k.kind == Tk::Fish && !ToolRodOut() && now >= tool_.ask) {
            tool_.ask = now + 250;
            if (A::HAS_PED_GOT_WEAPON(ctx_.ped, kRod, 0, false)) A::SET_CURRENT_PED_WEAPON(ctx_.ped, kRod, true, 0, false, false, 4), heldWeapon_ = kRod;
        }
        if (!ToolHas()) {
            if (now > tool_.t + (k.kind == Tk::Fish ? 5000 : 1500)) ToolLog("did not get into the hands"), ToolEnd();
            return;
        }
        tool_.stage = 2, tool_.t = now, tool_.ask = 0;
        if (toolSaid_ < 4) ++toolSaid_, WswSay(TkClick(k.kind) ? "CLICK OR R2: USE IT.  HOLD F: PUT IT DOWN" : "HOLD CLICK OR R2: USE IT.  HOLD F: PUT IT DOWN", 3500);
        return;
    }
    if (tool_.wind) { if (ToolHas()) ToolWind(now); else ToolLog("fell before the throw"), ToolEnd(); return; }
    if (k.kind == Tk::Toss || k.kind == Tk::Drink || tool_.at >= static_cast<int>(std::size(kWorkTools))) mny::ClipDictReady(ToolSwing());
    if (k.dict) mny::ClipDictReady(vicat::Joaat(k.dict));
    if (ToolHas()) tool_.t = now;
    else if (now > tool_.t + 500) {
        const bool byAnim = tool_.on && k.kind != Tk::Fish && !mny::Key('F');
        const bool early = tool_.anim && now < tool_.animAt + 2500;
        ToolRest();
        if (byAnim && tool_.backs < 6) {
            if (++tool_.backs >= 3 || early) toolNoAnim_.push_back(tool_.at);
            ToolLog(ToolStill(tool_.at) ? "fell out of the hands, back without its movement" : "fell out of the hands, back");
            if (ToolHold()) return;
        }
        ToolLog("out of the hands"); ToolEnd();
        return;
    } else return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true), f = W8Norm(V(A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped).x, A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped).y, 0), V(0, 1, 0));
    if (k.ph) {
        if (!mny::Key('F')) tool_.dropAt = 0;
        else if (!tool_.dropAt) tool_.dropAt = now;
        else if (now > tool_.dropAt + 350) {
            const Ref r = heldMine_;
            ToolLog("put down"), ToolEnd(), heldMine_ = Ref{};
            A::DETACH_ENTITY(r, true, true), A::SET_ENTITY_COLLISION(r, true, true, false);
            return;
        }
    }
    if (k.kind == Tk::Remote && Valid(tool_.car) && now < tool_.carAt && A::DOES_ENTITY_EXIST(tool_.car)) ToolHalt(tool_.car);
    if (click && tool_.at >= static_cast<int>(std::size(kWorkTools)) && mny::AimHeld(pad)) { ToolThrow(now, f); return; }
    const bool slow = k.kind >= Tk::Eat;
    if (k.kind == Tk::Eat && tool_.picked >= 3 && now >= tool_.till) {
        const Ref r = heldMine_;
        ToolLog("eaten up");
        ToolEnd(), heldMine_ = Ref{}, HoldDelete(r);
        return;
    }
    if (TkClick(k.kind)) {
        if ((click && !(slow && now < tool_.till)) || (tool_.ask && now >= tool_.ask)) {
            if (click && k.kind != Tk::Map && k.kind != Tk::Photo) tool_.till = now + static_cast<std::uint64_t>(k.ms);
            ToolClick(now, me, f);
            if (!tool_.stage) return;
        }
        down = now < tool_.till;
    }
    if (k.ph && k.dict) {
        const unsigned dict = vicat::Joaat(k.dict), clip = vicat::Joaat(k.clip);
        const int want = down ? 2 : 1;
        if (tool_.pose && now > tool_.poseAt + 700 && !A::IS_ENTITY_PLAYING_ANIM(ctx_.ped, static_cast<std::int32_t>(dict), static_cast<std::int32_t>(clip), 3)) tool_.pose = 0;
        if (tool_.pose != want && (tool_.pose || now > tool_.poseAt + 700) && !A::IS_ENTITY_IN_AIR(ctx_.ped) && mny::ClipDictReady(dict) && mny::PlayAnim(mny::Ptr(ctx_.ped), dict, clip, true, true, false, k.phase, want == 2 ? k.rate : 0.001f, 30.0f)) tool_.pose = want, tool_.poseAt = now;
        tool_.anim = tool_.pose == 2;
    }
    if (!down) { ToolRest(); return; }
    if (!tool_.on) tool_.on = true, tool_.from = now, tool_.act = tool_.list = 0, tool_.tries = 0, toolThings_.clear(), ToolLog("working");
    if (!k.ph && !tool_.anim && k.dict && !ToolStill(tool_.at) && now < tool_.from + 3000) {
        const unsigned dict = vicat::Joaat(k.dict);
        if (mny::ClipDictReady(dict) && mny::PlayAnim(mny::Ptr(ctx_.ped), dict, vicat::Joaat(k.clip), true, true, false, k.phase, k.rate, 30.0f)) tool_.anim = true, tool_.animAt = now, ToolLog("moves");
    }
    Vec3 at = V(me.x + f.x * k.reach, me.y + f.y * k.reach, me.z + k.up);
    if (Vec3 tip{}; ToolTip(me, f, &tip)) at = tip;
    ToolWork(now, me, f, at);
    if (tool_.stage) ToolFx(now, at, f);
}
shvi::ui::Page *toolPage_ = nullptr, *thingPage_ = nullptr;
struct GearRow { const char* name; std::uint32_t hash; int ammo; const char* does; };
static constexpr GearRow kGear[] = {
    {"Sledgehammer", 0xE5A93A13u, 0, "Swing it"},
    {"Basketball", 0x2CB4FDBEu, 5, "Throw it"}, {"Football", 0x056AB8BDu, 5, "Throw it"}, {"Volleyball", 0xD5AC2328u, 5, "Throw it"}, {"Wheee Disc", 0x19B78236u, 5, "A frisbee to throw"},
    {"Golf club", 0x0B7318B4u, 0, "Swing it"}, {"Tennis racket", 0x359273ABu, 0, "Swing it"}, {"Binoculars", 0x39E0C0CDu, 0, "Aim to look far away"}, {"Camera, real one", 0xD0F2F2E7u, 0, "Aim to take photos"},
    {"Metal detector", 0x0A79C7CCu, 0, "Search the ground"}, {"Flashlight", 0xE7085172u, 0, "Aim to shine"}, {"Gas can", 0x018F98F8u, 9999, "Pour fuel"},
};
struct GearNow { int at = -1; std::uint64_t till = 0, next = 0; } gear_;
void GearGo(int i) {
    if (!Valid(ctx_.ped) || ctx_.inVehicle) { WswSay("GET OUT OF THE VEHICLE FIRST"); return; }
    if (Valid(heldMine_) && A::DOES_ENTITY_EXIST(heldMine_)) { A::DETACH_CARRIABLE_ENTITY(heldMine_, false, false); HoldDelete(heldMine_); }
    ToolEnd(), heldMine_ = Ref{}, holdBeast_ = false, holdId_ = 0, holdAgain_ = 0;
    unsigned long long size = 0;
    const std::uint64_t now = GetTickCount64();
    const bool has = A::HAS_PED_GOT_WEAPON(ctx_.ped, kGear[i].hash, 0, false);
    const int rc = has ? 1 : vicat::GiveWeapon(vicat::TitleBase(&size), kGear[i].hash, kGear[i].ammo);
    Log(std::string("trainer: gear: ") + kGear[i].name + (has ? ": there already" : ": given " + std::to_string(rc)));
    gear_ = {i, now + 5000, now + 100};
}
void GearTick(std::uint64_t now) {
    if (gear_.at < 0 || now < gear_.next) return;
    const GearRow& g = kGear[gear_.at];
    gear_.next = now + 250;
    std::uint32_t hand = 0;
    if (!Valid(ctx_.ped) || ctx_.inVehicle) { gear_ = GearNow{}; return; }
    A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&hand), 0, true);
    if (hand == g.hash) { Log(std::string("trainer: gear: ") + g.name + ": in the hands"); gear_ = GearNow{}; return; }
    if (now > gear_.till) { Log(std::string("trainer: gear: ") + g.name + ": the game did not give it"); WswSay(SvUp(g.name) + ": THE GAME DID NOT GIVE IT", 2500); gear_ = GearNow{}; return; }
    if (A::HAS_PED_GOT_WEAPON(ctx_.ped, g.hash, 0, false)) A::SET_CURRENT_PED_WEAPON(ctx_.ped, g.hash, true, 0, false, false, 4), heldWeapon_ = g.hash;
}
void GearRowAdd(shvi::ui::Page& p, int i) { p.Button(kGear[i].name, [this, i] { GearGo(i); }).Hint(std::string(kGear[i].does) + ". The game's own, it stays in your weapon wheel").Id(PkHex("gear:%llx", static_cast<unsigned long long>(i))); }
void ToolRowAdd(shvi::ui::Page& p, int i) {
    const ToolRow& k = TkRow(i);
    p.Button(k.name, [this, i] { ToolGo(i); }).Hint(std::string(k.does) + ". Enter takes it, then " + (TkClick(k.kind) ? "click" : "hold click") + " or R2. " + (i >= static_cast<int>(std::size(kWorkTools)) && k.kind != Tk::Toss ? "Right click and click throws it. " : "") + "Hold F to put it down").Id(PkHex("tool:%llx", static_cast<unsigned long long>(i)));
}
void ToolPage(shvi::ui::Menu& menu) {
    toolPage_ = &menu.AddPage("Tools you can use");
    toolPage_->shelf = true;
    toolPage_->Button("Remove Current Item", [this] { HoldRemove(); }).Hint("Takes away what you are holding").Id("row:tool.remove");
    toolPage_->Section("Tools");
    for (int i = 0; i < static_cast<int>(std::size(kWorkTools)); ++i) ToolRowAdd(*toolPage_, i);
    std::vector<shvi::ui::Page*> sub;
    for (const auto& g : kThingPages) {
        shvi::ui::Page& p = menu.AddPage(std::string("Hold: ") + g.name);
        p.shelf = true;
        p.Button("Remove Current Item", [this] { HoldRemove(); }).Hint("Takes away what you are holding").Id(std::string("row:thing.remove.") + g.name);
        for (int i = 0; i < g.n; ++i) ToolRowAdd(p, static_cast<int>(std::size(kWorkTools)) + g.first + i);
        sub.push_back(&p);
    }
    thingPage_ = &menu.AddPage("Everything you can hold");
    thingPage_->shelf = true;
    thingPage_->Button("Remove Current Item", [this] { HoldRemove(); }).Hint("Takes away what you are holding").Id("row:thing.remove");
    for (std::size_t i = 0; i < sub.size(); ++i) thingPage_->Submenu(kThingPages[i].name, *sub[i]).Tag(std::to_string(kThingPages[i].n), kTagCount).Hint("Click uses it, right click and click throws it");
    thingPage_->Section("Sports gear and gadgets");
    for (int i = 0; i < static_cast<int>(std::size(kGear)); ++i) GearRowAdd(*thingPage_, i);
}
