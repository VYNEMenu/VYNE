struct Indoor { Vec3 at{}; std::int32_t in = 0; bool must = false; int puts = 0; unsigned long long from = 0, next = 0; } ind_;
bool IndoorFloor(const Vec3& p, std::int32_t in, float* z) {
    float g[4] = {}, n[4] = {};
    if (!A::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(V(p.x, p.y, p.z + 1.3f), reinterpret_cast<std::uint64_t>(g), reinterpret_cast<std::uint64_t>(n))) return false;
    if (!(g[0] > p.z - 2.2f && g[0] < p.z + 1.3f) || n[2] < 0.7f) return false;
    if (A::GET_INTERIOR_AT_COORDS(V(p.x, p.y, g[0] + 0.5f)) != in || A::GET_INTERIOR_AT_COORDS(V(p.x, p.y, g[0] + 1.7f)) != in) return false;
    *z = g[0];
    return true;
}
std::int32_t IndoorAt(const Vec3& p) {
    for (const float up : {0.6f, 1.4f, 0.0f}) if (const std::int32_t in = A::GET_INTERIOR_AT_COORDS(V(p.x, p.y, p.z + up))) return in;
    if (!ind_.must) return 0;
    for (const float r : {1.5f, 3.0f, 5.0f, 8.0f, 12.0f}) for (int k = 0; k < 8; ++k)
        if (const std::int32_t in = A::GET_INTERIOR_AT_COORDS(V(p.x + r * std::cos(k * 0.7853982f), p.y + r * std::sin(k * 0.7853982f), p.z + 1.0f))) return in;
    return 0;
}
void IndoorStart(const std::string& name, const Vec3& to, bool must) { ind_ = Indoor{}; ind_.at = to, ind_.must = must, ind_.from = GetTickCount64(); (void)name; }
int IndoorLand() {
    const unsigned long long now = GetTickCount64();
    if (!ind_.from || ctx_.inVehicle) return 0;
    if (now < ind_.next) return 1;
    ind_.next = now + 150;
    if (!ind_.in) {
        ind_.in = IndoorAt(ind_.at);
        if (!ind_.in) {
            if (!ind_.must || now > ind_.from + 9000) { if (ind_.must) Log("trainer: indoor: no interior found there"); return 0; }
            MoveTo(ctx_, V(ind_.at.x, ind_.at.y, ind_.at.z + 1.0f));
            return 1;
        }
        A::PIN_INTERIOR_IN_MEMORY(ind_.in);
        ind_.from = now;
    }
    if (exists_("IS_INTERIOR_READY") && !A::IS_INTERIOR_READY(ind_.in) && now < ind_.from + 8000) {
        MoveTo(ctx_, V(ind_.at.x, ind_.at.y, ind_.at.z + 1.0f));
        return 1;
    }
    Vec3 best{};
    bool found = false;
    float z = 0;
    for (const float r : {0.0f, 0.8f, 1.6f, 2.5f, 3.5f, 5.0f, 7.0f, 9.0f, 12.0f}) {
        for (int k = 0; k < (r > 0.0f ? 12 : 1) && !found; ++k) {
            const Vec3 p = V(ind_.at.x + r * std::cos(k * 0.5235988f), ind_.at.y + r * std::sin(k * 0.5235988f), ind_.at.z);
            if (IndoorFloor(p, ind_.in, &z)) best = V(p.x, p.y, z + 1.0f), found = true;
        }
        if (found) break;
    }
    char b[220];
    if (!found) {
        if (now < ind_.from + 9000) { MoveTo(ctx_, V(ind_.at.x, ind_.at.y, ind_.at.z + 1.0f)); return 1; }
        best = V(ind_.at.x, ind_.at.y, ind_.at.z + 1.0f);
    }
    MoveTo(ctx_, best);
    ++ind_.puts, ind_.at.z = best.z - 1.0f;
    std::snprintf(b, sizeof(b), "trainer: indoor: interior %08X, put at %.1f %.1f %.1f (%s)", static_cast<unsigned>(ind_.in), best.x, best.y, best.z, found ? "on its floor" : "no floor found, exact spot");
    Log(b);
    ind_.at = V(best.x, best.y, best.z - 1.0f), ind_.next = now + 1000;
    return 2;
}
void IndoorCheck() {
    const unsigned long long now = GetTickCount64();
    if (!ind_.from || !ind_.in || now < ind_.next) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const bool near2 = (me.x - ind_.at.x) * (me.x - ind_.at.x) + (me.y - ind_.at.y) * (me.y - ind_.at.y) < 36.0f;
    if (near2 && std::fabs(me.z - (ind_.at.z + 1.0f)) > 2.5f && ind_.puts < 4) {
        ++ind_.puts, ind_.next = now + 800;
        MoveTo(ctx_, V(ind_.at.x, ind_.at.y, ind_.at.z + 1.1f));
        Log("trainer: indoor: you were moved off the floor, put back inside");
        return;
    }
    ind_.from = 0;
}
