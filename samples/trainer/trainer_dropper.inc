public:
struct DrItem { int state = 0; std::uint64_t since = 0, used = 0, ask = 0; std::shared_ptr<const pedmesh::ObjMesh> mesh; std::vector<unsigned char> px; };
private:
static constexpr int kDrPic = 160, kDrBig = 320;
static constexpr float kDrTop = 0.640f;
std::map<ModelKey, DrItem> drItems_;
std::vector<ModelKey> drWant_;
std::size_t drSeen_ = 0;
int drMade_ = 0, drNone_ = 0; std::uint64_t drSayAt_ = 0;
std::vector<int> drShown_; bool drStale_ = true, drType_ = false, drPad_ = false, drDirty_ = true;
std::string drFilter_;
int drCat_ = -1, drOpen_ = -1, drTab_ = 0, drScroll_ = 0, drCatScroll_ = 0, drCols_ = 10, drPick_ = -1, drDrag_ = 0;
int drDragItem_ = -1; float drDragX_ = 0, drDragY_ = 0; std::uint64_t drClickAt_ = 0, drKeyAt_ = 0, drAtlasAt_ = 0, drSpinAt_ = 0; int drClick_ = -1, drKey_ = 0;
bool drLmb_ = false, drSlide_ = false, drBig_ = false, drSpinAsk_ = false; float drSpin_ = 0.6f; ModelKey drBigKey_ = 0;
std::vector<unsigned char> drAtlas_; std::vector<int> drTiles_; int drAtlasW_ = 0, drAtlasH_ = 0;
struct DrCatRow { std::string name; int first, count; };
std::vector<DrCatRow> drCats_; std::vector<int> drCatOf_;
std::map<ModelKey, std::pair<std::shared_ptr<const pedmesh::ObjMesh>, std::uint64_t>> drMesh_;
public:
bool DropOn() { return OeOn(); }
bool DropTyping() { return drType_ && OeOn(); }
bool DropMenuKey() { if (!OeWanted()) return false; DropLeave(); return true; }
private:
void DropOpen() { drSayAt_ = GetTickCount64() + 12000, drMade_ = drNone_ = 0; drStale_ = drDirty_ = true, drType_ = false, drLmb_ = true, oeEnter_ = true; }
void DropShut() {
    drType_ = false, drDrag_ = 0, wardhook::dropOn.store(false), wardhook::dropLook.store(false);
    for (auto& [k, it] : drItems_) if (it.state == 1) DrRelease(k), it.state = 0;
}
void DropLeave() {
    OeLeave(), DropShut();
    if (Feature* f = Find("obj.editor")) f->on = false;
    if (Feature* f = Find("leo.freecam"); f && f->on) f->on = false;
    fcEscAt_ = GetTickCount64() + 500, FcEnd();
}
void DropStep(int by) {
    if (drShown_.empty() || !by) return;
    const auto at = std::find(drShown_.begin(), drShown_.end(), drPick_);
    const int n = at == drShown_.end() ? drScroll_ * drCols_ : std::clamp(static_cast<int>(at - drShown_.begin()) + by, 0, static_cast<int>(drShown_.size()) - 1), row = n / drCols_;
    drTab_ = 0, drPick_ = drShown_[static_cast<std::size_t>(std::min<std::size_t>(static_cast<std::size_t>(n), drShown_.size() - 1))];
    if (row < drScroll_) drScroll_ = row; else if (row > drScroll_ + 1) drScroll_ = row - 1;
}
void DropType(bool on) { drType_ = on, drKey_ = 0; }
bool DropOver(float x, float y) const { return y >= kDrTop || (y >= kDrTop - 0.046f && y < kDrTop && x > 0.335f && x < 0.665f); }
void DrRelease(ModelKey k) { if (k != oe_.want && k != propWait_ && !(retry_.active && retry_.model == k)) shvi::invoke<void>(shvi::sdk::EngineHash("SET_MODEL_AS_NO_LONGER_NEEDED"), k); }
ModelKey DrKey(int i) { return PedKey(kPropsAll[i].name); }
std::shared_ptr<const pedmesh::ObjMesh> DrMeshOf(ModelKey k, std::uint64_t now) {
    auto& m = drMesh_[k];
    if (!m.first && now >= m.second) { m.second = now + 120; if (const auto d = DrModelShape(k)) { std::shared_ptr<const pedmesh::ObjMesh> o; if (pedmesh::ObjAsk(d, o) == 1) m.first = o; } }
    const auto got = m.first;
    if (drMesh_.size() > 40) drMesh_.clear();
    return got;
}
void DrFilter() {
    drStale_ = false, drShown_.clear(), drScroll_ = 0, drDirty_ = true;
    if (drCats_.empty()) {
        drCatOf_.resize(std::size(kPropGroups));
        for (int i = 0; i < static_cast<int>(std::size(kPropGroups)); ++i) {
            const std::string g = kPropGroups[i], head = g.substr(0, g.find(':'));
            if (drCats_.empty() || drCats_.back().name != DrPretty(head)) drCats_.push_back({DrPretty(head), i, 0});
            ++drCats_.back().count, drCatOf_[static_cast<std::size_t>(i)] = static_cast<int>(drCats_.size()) - 1;
        }
    }
    const std::vector<std::string> words = QWords(drFilter_);
    for (int i = 0; i < static_cast<int>(std::size(kPropsAll)); ++i) {
        const int g = kPropsAll[i].group;
        if (words.empty() && drCat_ >= 0 && g != drCat_) continue;
        if (words.empty() && drCat_ < 0 && drOpen_ >= 0 && drCatOf_[static_cast<std::size_t>(g)] != drOpen_) continue;
        bool ok = true;
        for (const std::string& w : words) ok = ok && ((w == "scripts" && hashNs_ >= 0 && PuFind(DrKey(i))) || std::strstr(kPropsAll[i].name, w.c_str()) || std::strstr(kPropGroups[g], w.c_str()));
        if (ok) drShown_.push_back(i);
    }
}
void BrowseTick(std::uint64_t now) {
    unsigned long long key = 0; std::vector<unsigned char> px;
    for (int n = 0; n < 12 && pedmesh::ObjPictureTake(key, px); ++n) {
        if (key == 1) { drSpinAsk_ = false; if (px.size() == std::size_t(kDrBig) * kDrBig * 4 && OeOn()) drBig_ = true, shvi::invoke<void>(shvi::sdk::EngineHash("UI_IMAGE_SET"), 5, kDrBig, kDrBig, reinterpret_cast<std::uint64_t>(px.data())); continue; }
        const auto it = drItems_.find(static_cast<ModelKey>(key));
        if (it == drItems_.end()) continue;
        (px.empty() ? drNone_ : drMade_)++, it->second.state = px.empty() ? -1 : 4, it->second.px = std::move(px), drDirty_ = true;
    }
    if (OeWanted() && !fc_.on) { const Feature* cam = Find("leo.freecam"); if (!cam || !cam->on) if (Feature* f = Find("obj.editor")) f->on = false; }
    if (!OeOn()) { if (!drItems_.empty() && !OeWanted()) { DropShut(); drItems_.clear(), drMesh_.clear(), drWant_.clear(); } return; }
    EnsurePedNames();
    pedmesh::SetReader(&OlRead);
    static const bool skins = [] {
        const HMODULE m = GetModuleHandleW(L"warp_game.dll"); FARPROC f = m ? GetProcAddress(m, "vyne_texture") : nullptr; if (!f) f = EngineExport("vyne_texture");
        if (f && mny::Base()) pedmesh::SetSkins(reinterpret_cast<std::uint64_t>(mny::Base()) + 0x9C3E108, reinterpret_cast<pedmesh::SkinFn>(f));
        Log(std::string("trainer: object browser: pictures ") + (f ? "with the objects' textures" : "without textures, this engine has no vyne_texture"));
        return f != nullptr;
    }(); (void)skins;
    if (hashNs_ < 0) return;
    if (drSayAt_ && now > drSayAt_) drSayAt_ = 0, Log("trainer: object browser: " + std::to_string(drMade_) + " pictures made, " + std::to_string(drNone_) + " without one");
    int busy = 0;
    for (auto& [k, it] : drItems_) {
        if (it.state != 1) continue;
        if (std::find(drWant_.begin(), drWant_.end(), k) == drWant_.end()) { DrRelease(k), it.state = 0; continue; }
        ++busy;
        if (const auto d = DrModelShape(k)) {
            const int r = pedmesh::ObjAsk(d, it.mesh, true);
            if (r) { DrRelease(k), --busy; if (r == 1) it.state = 3, pedmesh::ObjPicture(k, it.mesh, 0.6f, kDrPic); else it.state = -1, ++drNone_, drDirty_ = true; continue; }
        }
        if (now > it.since + 9000) { DrRelease(k), --busy, ++drNone_, it.state = -1, drDirty_ = true; continue; }
        if (now > it.ask + 600) it.ask = now, shvi::invoke<void>(shvi::sdk::EngineHash("REQUEST_MODEL"), k, false);
    }
    for (std::size_t n = 0; n < drWant_.size(); ++n) {
        const ModelKey k = drWant_[n];
        DrItem& it = drItems_[k]; it.used = now;
        if (it.state || busy >= (n < drSeen_ ? 8 : 4)) continue;
        if (!k || !ModelQuery("IS_MODEL_VALID", k)) { it.state = -1, drDirty_ = true; continue; }
        it.state = 1, it.since = it.ask = now, ++busy;
        shvi::invoke<void>(shvi::sdk::EngineHash("REQUEST_MODEL"), k, false);
    }
    if (drItems_.size() > 500) std::erase_if(drItems_, [&](const auto& i) { return i.second.state != 1 && i.second.state != 3 && now > i.second.used + 20000; });
    int meshes = 0; for (auto& [k, it] : drItems_) if (it.mesh && ++meshes > 90 && now > it.used + 3000) it.mesh.reset();
}
void DrKeys(std::uint64_t now) {
    int vk = 0; char c = 0;
    for (int k = 'A'; k <= 'Z' && !vk; ++k) if (OeKey(k)) vk = k, c = static_cast<char>(k - 'A' + 'a');
    for (int k = '0'; k <= '9' && !vk; ++k) if (OeKey(k)) vk = k, c = static_cast<char>(k);
    for (const auto& [k, ch] : {std::pair{VK_SPACE, ' '}, std::pair{VK_OEM_MINUS, '_'}, std::pair{VK_BACK, '\b'}, std::pair{VK_RETURN, '\r'}, std::pair{VK_ESCAPE, '\x1b'}}) if (!vk && OeKey(k)) vk = k, c = ch;
    if (!vk) { drKey_ = 0; return; }
    const bool first = vk != drKey_;
    if (!first && now < drKeyAt_) return;
    drKeyAt_ = now + (first ? 380 : 45), drKey_ = vk;
    if (c == '\r' || c == '\x1b') { if (first) DropType(false), drKey_ = vk; return; }
    if (c == '\b') { if (!drFilter_.empty()) drFilter_.pop_back(); } else if (drFilter_.size() < 40) drFilter_ += c == '_' ? ' ' : c;
    drStale_ = true;
}
struct DrCorner { float x, y; std::uint32_t c; float w; }; struct DrLine { float x0, y0, x1, y1; std::uint32_t c; float thick, w0, w1; };
std::vector<DrCorner> drTri_; std::vector<DrLine> drLine_;
static std::uint32_t DrCol(unsigned rgb, float a) { return rgb << 8 | static_cast<std::uint32_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f); }
struct DrPiece { float a[3], thick, b[3]; std::uint32_t colour; float c[3], unused; }; static_assert(sizeof(DrPiece) == 48);
std::vector<DrPiece> drPieces_; bool drWireOn_ = false, drWireSaid_ = false;
using DrWireFn = std::uint32_t (*)(const DrPiece*, std::uint32_t, const float*);
static DrWireFn DrWireCall() {
    static const DrWireFn fn = [] { const HMODULE m = GetModuleHandleW(L"warp_game.dll"); FARPROC f = m ? GetProcAddress(m, "vyne_wire") : nullptr; return reinterpret_cast<DrWireFn>(f ? f : EngineExport("vyne_wire")); }();
    return fn;
}
bool drEngine_ = false;
void DrBack(float x, float y, float w, float* to) const { const Vec3 p = Add(oeCam_, Mul(Add(woCam_.ahead, Add(Mul(woCam_.right, (x * 2 - 1) / woCam_.sx), Mul(woCam_.up, (1 - y * 2) / woCam_.sy))), w)); to[0] = p.x, to[1] = p.y, to[2] = p.z; }
void DrWireSend() {
    const DrWireFn fn = DrWireCall();
    if (!fn) {
        using OwnFn = std::uint32_t(__cdecl*)(const DrPiece*, std::uint32_t);
        static const OwnFn own = [] { const HMODULE m = GetModuleHandleW(L"shvi_core.dll"); return reinterpret_cast<OwnFn>(m ? GetProcAddress(m, "shvi_wire") : nullptr); }();
        drWireOn_ = !drPieces_.empty();
        drEngine_ = own && own(drPieces_.data(), static_cast<std::uint32_t>(drPieces_.size())) != 0;
        if (!drWireSaid_ && drWireOn_) drWireSaid_ = true, Log(std::string("trainer: object editor: the lines follow the picture: ") + (drEngine_ ? "yes" : "no"));
        drPieces_.clear();
        return;
    }
    const float at[3] = {oeCam_.x, oeCam_.y, oeCam_.z};
    if (drPieces_.empty()) { if (!drWireOn_) { drEngine_ = true; return; } drWireOn_ = false; }
    else drWireOn_ = true;
    drEngine_ = fn(drPieces_.data(), static_cast<std::uint32_t>(std::min<std::size_t>(drPieces_.size(), 40000)), at) != 0;
    if (!drWireSaid_ && !drPieces_.empty()) drWireSaid_ = true, Log(std::string("trainer: object editor: the lines are drawn ") + (drEngine_ ? "into the world by the engine" : "by the menu"));
    drPieces_.clear();
}
void DrFlush() {
    if (drEngine_) {
        for (std::size_t i = 0; i + 2 < drTri_.size(); i += 3) { DrPiece p{}; DrBack(drTri_[i].x, drTri_[i].y, drTri_[i].w, p.a), DrBack(drTri_[i + 1].x, drTri_[i + 1].y, drTri_[i + 1].w, p.b), DrBack(drTri_[i + 2].x, drTri_[i + 2].y, drTri_[i + 2].w, p.c); p.colour = drTri_[i].c, drPieces_.push_back(p); }
        for (const DrLine& l : drLine_) { DrPiece p{}; DrBack(l.x0, l.y0, l.w0, p.a), DrBack(l.x1, l.y1, l.w1, p.b); p.colour = l.c, p.thick = l.thick, drPieces_.push_back(p); }
        drTri_.clear(), drLine_.clear();
        return;
    }
    struct C { float x, y; std::uint32_t c; }; struct L { float x0, y0, x1, y1; std::uint32_t c; float thick; };
    static std::vector<C> tri; static std::vector<L> line; tri.clear(), line.clear();
    for (const DrCorner& q : drTri_) tri.push_back({q.x, q.y, q.c});
    for (const DrLine& l : drLine_) line.push_back({l.x0, l.y0, l.x1, l.y1, l.c, l.thick});
    if (!tri.empty() || !line.empty()) shvi::invoke<void>(shvi::sdk::EngineHash("UI_DRAW_MESH"), reinterpret_cast<std::uint64_t>(tri.data()), static_cast<std::int32_t>(tri.size()), reinterpret_cast<std::uint64_t>(line.data()), static_cast<std::int32_t>(line.size()));
    drTri_.clear(), drLine_.clear();
}
void DrWire(const Ref& r, const pedmesh::ObjMesh& m, float fill, float line) {
    Vec3 at{}, ax[3]; const OeThing* t = OeKnown(r); const float k[3] = {t ? t->wide : 1.0f, t ? t->wide : 1.0f, t ? t->high : 1.0f};
    if (Same(r, oe_.sel)) { at = oe_.at; for (int i = 0; i < 3; ++i) ax[i] = oe_.ax[i]; } else if (!OeAxes(r, &at, ax)) return;
    static std::vector<Vec3> w; static std::vector<std::array<float, 3>> s; static std::vector<char> front;
    const std::size_t n = m.wp.size() / 3; w.resize(n), s.resize(n), front.assign(m.wt.size() / 3, 1);
    for (std::size_t i = 0; i < n; ++i) { const float* q = &m.wp[i * 3]; w[i] = Add(at, Add(Add(Mul(ax[0], q[0] * k[0]), Mul(ax[1], q[1] * k[1])), Mul(ax[2], q[2] * k[2]))); s[i][2] = OeSpot(w[i], &s[i][0], &s[i][1]) ? OeDeep(w[i]) : 0.0f; }
    for (std::size_t f = 0; f < front.size(); ++f) {
        const unsigned *v = &m.wt[f * 3]; const float* q = &m.wn[f * 3];
        if (m.closed) front[f] = W8Dot(Add(Add(Mul(ax[0], q[0] / k[0]), Mul(ax[1], q[1] / k[1])), Mul(ax[2], q[2] / k[2])), W8Sub(w[v[0]], oeCam_)) < 0;
        if (front[f] && fill > 0 && s[v[0]][2] > 0 && s[v[1]][2] > 0 && s[v[2]][2] > 0) for (int c = 0; c < 3; ++c) drTri_.push_back({s[v[c]][0], s[v[c]][1], DrCol(0xFF9A3C, fill), s[v[c]][2]});
    }
    for (const auto& e : m.we) if ((front[static_cast<std::size_t>(e.f)] || (e.g >= 0 && front[static_cast<std::size_t>(e.g)])) && s[e.a][2] > 0 && s[e.b][2] > 0) drLine_.push_back({s[e.a][0], s[e.a][1], s[e.b][0], s[e.b][1], DrCol(0xFF8A1E, line), 1.25f, s[e.a][2], s[e.b][2]});
    DrFlush();
}
void DrBox(const Ref& r) {
    if (!Same(r, oe_.sel)) return;
    float c[8][3]; for (int i = 0; i < 8; ++i) c[i][2] = OeSpot(Add(oe_.at, OeCorner(i)), &c[i][0], &c[i][1]) ? OeDeep(Add(oe_.at, OeCorner(i))) : 0.0f;
    for (int i = 0; i < 8; ++i) for (int b = 1; b < 8; b <<= 1) if (!(i & b) && c[i][2] > 0 && c[i | b][2] > 0) drLine_.push_back({c[i][0], c[i][1], c[i | b][0], c[i | b][1], DrCol(0xFF8A1E, 0.9f), 1.8f, c[i][2], c[i | b][2]});
    DrFlush();
}
void DrHandles() {
    const Vec3 c = OeCentre(); const float R = OeReach(), asp = oeAspect_; float cx = 0, cy = 0, x = 0, y = 0, bx = 0, by = 0;
    if (!OeSpot(c, &cx, &cy)) return;
    static constexpr unsigned kCol[3] = {0xF2504B, 0x7FD34A, 0x4A84F5};
    const int on = oe_.pull != OH_NONE ? oe_.pull : oe_.hot;
    const auto col = [&](int part, int a) { return part == on ? 0xFFE04Au : kCol[a]; };
    const auto dim = [&](int part) { return oe_.pull != OH_NONE && oe_.pull != part ? 0.22f : 1.0f; };
    for (int a = 0; a < 3; ++a) if (OeHas(OH_TURN + a)) for (int i = 0; i < 72; ++i) {
        const Vec3 p = OeRingAt(a, i * 0.0872665f, R * 0.8f), q = OeRingAt(a, (i + 1) * 0.0872665f, R * 0.8f);
        const bool far = W8Dot(W8Sub(p, c), W8Sub(c, oeCam_)) > 0;
        if (OeSpot(p, &x, &y) && OeSpot(q, &bx, &by)) drLine_.push_back({x, y, bx, by, DrCol(col(OH_TURN + a, a), (far ? 0.28f : 0.95f) * dim(OH_TURN + a)), OH_TURN + a == on ? 4.0f : 2.4f, OeDeep(p), OeDeep(q)});
    }
    DrFlush();
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(W8Dot(oe_.ax[a], W8Norm(W8Sub(c, oeCam_), woCam_.ahead))) > 0.985f) continue;
        const float w0 = OeDeep(Add(c, Mul(oe_.ax[a], R * 0.12f))), w1 = OeDeep(Add(c, Mul(oe_.ax[a], R * 1.16f)));
        if (OeHas(OH_MOVE + a) && OeSpot(Add(c, Mul(oe_.ax[a], R * 0.12f)), &bx, &by) && OeSpot(Add(c, Mul(oe_.ax[a], R * 1.16f)), &x, &y)) {
            const std::uint32_t k = DrCol(col(OH_MOVE + a, a), dim(OH_MOVE + a)); const float dx = (x - bx) * asp, dy = y - by, l = std::hypot(dx, dy);
            if (l > 0.004f) {
                const float ux = dx / l, uy = dy / l, back = std::min(0.024f, l * 0.5f), half = back * 0.36f, mx = x - ux * back / asp, my = y - uy * back;
                drLine_.push_back({bx, by, mx, my, k, OH_MOVE + a == on ? 5.0f : 3.4f, w0, w1});
                const DrCorner p[3] = {{x, y, k, w1}, {mx - uy * half / asp, my + ux * half, k, w1}, {mx + uy * half / asp, my - ux * half, k, w1}};
                drTri_.insert(drTri_.end(), p, p + 3); for (int i = 0; i < 3; ++i) drLine_.push_back({p[i].x, p[i].y, p[(i + 1) % 3].x, p[(i + 1) % 3].y, k, 1.4f, w1, w1});
            }
        }
        if (OeHas(OH_SIZE + a)) DrCube(Add(c, Mul(oe_.ax[a], R * 1.34f)), R * (OH_SIZE + a == on ? 0.062f : 0.048f), col(OH_SIZE + a, a), dim(OH_SIZE + a));
    }
    if (OeHas(OH_ALL)) DrCube(c, R * (on == OH_ALL ? 0.066f : 0.052f), on == OH_ALL ? 0xFFE04Au : 0xF4F4F6u, dim(OH_ALL));
    DrFlush();
}
void DrCube(const Vec3& at, float h, unsigned rgb, float a) {
    float s[8][2]; Vec3 w[8];
    for (int i = 0; i < 8; ++i) { w[i] = Add(at, Add(Add(Mul(oe_.ax[0], i & 1 ? h : -h), Mul(oe_.ax[1], i & 2 ? h : -h)), Mul(oe_.ax[2], i & 4 ? h : -h))); if (!OeSpot(w[i], &s[i][0], &s[i][1])) return; }
    static constexpr int kFace[6][4] = {{1, 3, 7, 5}, {0, 2, 6, 4}, {2, 3, 7, 6}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 1, 3, 2}}; static constexpr float kLight[6] = {0.86f, 0.80f, 0.74f, 0.90f, 1.0f, 0.60f};
    for (int f = 0; f < 6; ++f) {
        const Vec3 n = Mul(oe_.ax[f / 2], f % 2 ? -1.0f : 1.0f);
        if (W8Dot(n, W8Sub(Add(at, Mul(n, h)), oeCam_)) >= 0) continue;
        unsigned c = 0; for (int b = 16; b >= 0; b -= 8) c |= static_cast<unsigned>(static_cast<float>(rgb >> b & 255) * kLight[f]) << b;
        const std::uint32_t k = DrCol(c, a); const int* q = kFace[f];
        for (int i : {0, 1, 2, 0, 2, 3}) drTri_.push_back({s[q[i]][0], s[q[i]][1], k, OeDeep(w[q[i]])});
        for (int i = 0; i < 4; ++i) drLine_.push_back({s[q[i]][0], s[q[i]][1], s[q[(i + 1) % 4]][0], s[q[(i + 1) % 4]][1], k, 1.2f, OeDeep(w[q[i]]), OeDeep(w[q[(i + 1) % 4]])});
    }
}
public:
void DropDraw(shvi::ui::Backend& be, const shvi::ui::Style& st) {
    if (!OeOn()) { if (drWireOn_) drPieces_.clear(), DrWireSend(); return; }
    using shvi::ui::Color; using shvi::ui::DrawCmd; namespace sh = shvi::ui::shape;
    const std::uint64_t now = GetTickCount64();
    const float asp = oeAspect_ = st.aspect;
    if (OeLeft(oe_.hover) && !Same(oe_.hover, oe_.sel)) if (const auto m = DrMeshOf(ModelOf(oe_.hover), now)) DrWire(oe_.hover, *m, 0.0f, 0.32f);
    if (OeLeft(oe_.sel)) {
        if (const auto m = DrMeshOf(ModelOf(oe_.sel), now)) DrWire(oe_.sel, *m, oe_.pull != OH_NONE ? 0.10f : 0.20f, 0.75f); else DrBox(oe_.sel);
        DrHandles();
    }
    DrWireSend();
    shvi::ui::DrawList L;
    const Color kPanel{15, 16, 21, 244}, kDark{10, 11, 15, 250}, kBox{27, 29, 37, 255}, kOn{st.accent.r, st.accent.g, st.accent.b, 255}, kText{232, 234, 240, 255}, kDim{146, 151, 165, 255}, kLine{255, 255, 255, 20};
    const float px = op_.x, py = op_.y; const bool mouse = op_.in && !drPad_ && !oe_.look;
    const bool l = mouse && !Searching() && mny::GameFocused() && OeKey(VK_LBUTTON), press = l && !drLmb_, let = !l && drLmb_;
    drLmb_ = l;
    const auto in = [&](float x, float y, float w, float h) { return mouse && oe_.pull == OH_NONE && px >= x && px < x + w && py >= y && py < y + h; };
    const auto text = [&](const std::string& s, float x, float y, float sc, Color c, bool bold = false, shvi::ui::Align al = shvi::ui::Align::Left) { DrawCmd d; d.kind = DrawCmd::Text, d.text = s, d.x = x, d.y = y, d.scale = sc, d.color = c, d.align = al, d.font = bold ? st.boldFont : st.font; L.push_back(std::move(d)); };
    const auto fit = [&](const std::string& s, float w, float sc, bool bold = false) { return shvi::ui::FitText(s, w, sc, bold ? st.boldFont : st.font, st); };
    const auto box = [&](float x, float y, float w, float h, float r, Color c) { sh::Round(L, x, y, w, h, r, c, c, asp, 6, 1); };
    const auto high = [&](float sc) { return sc * st.textHeight; };
    {
        static const char* const kMode[4] = {"All", "Move", "Turn", "Size"};
        const float w = 0.040f, x0 = 0.5f - w * 2.0f - 0.003f, y0 = kDrTop - 0.040f, h = 0.031f;
        box(x0 - 0.003f, y0 - 0.0035f, w * 4 + 0.006f, h + 0.007f, 0.010f, Color{15, 16, 21, 225});
        for (int i = 0; i < 4; ++i) {
            const bool hot = in(x0 + w * i, y0, w, h); if (hot && press) oe_.mode = i;
            if (oe_.mode == i) box(x0 + w * i, y0, w, h, 0.008f, kOn); else if (hot) box(x0 + w * i, y0, w, h, 0.008f, Color{255, 255, 255, 22});
            text(kMode[i], x0 + w * (i + 0.5f), y0 + (h - high(0.21f)) * 0.5f, 0.21f, oe_.mode == i ? st.textSelected : kText, oe_.mode == i, shvi::ui::Align::Center);
        }
    }
    const float T = kDrTop, tab = 0.036f;
    sh::Rect(L, 0, T, 1, 1 - T, kPanel), sh::Rect(L, 0, T, 1, tab, kDark), sh::Rect(L, 0, T, 1, 0.0018f, kOn);
    {
        static const char* const kTab[2] = {"Objects", "Options"}; float x = 0.012f;
        for (int i = 0; i < 2; ++i) {
            const float w = 0.062f; const bool hot = in(x, T, w, tab); if (hot && press) drTab_ = i, drType_ = false;
            if (drTab_ == i) box(x, T + 0.005f, w, tab - 0.008f, 0.007f, Color{kOn.r, kOn.g, kOn.b, 60}); else if (hot) box(x, T + 0.005f, w, tab - 0.008f, 0.007f, Color{255, 255, 255, 18});
            text(kTab[i], x + w * 0.5f, T + (tab - high(0.23f)) * 0.5f + 0.001f, 0.23f, drTab_ == i ? kText : kDim, drTab_ == i, shvi::ui::Align::Center), x += w + 0.004f;
        }
        const std::string help = drPad_ ? "D-pad: pick   A: place   RT: grab   Sticks: fly and look   X: remove   Y: copy   B: leave" : oe_.look ? "Right click: pointer for the list   W A S D: fly   Click: grab   Enter: place the chosen object   C: copy   Del: remove   G: to the ground   Z: undo   Esc: leave" : "Right click: look round   W A S D: fly   Ctrl while pulling: in steps   C: copy   Del: remove   G: to the ground   Z: undo   Esc: leave";
        text(help, 0.960f - shvi::ui::TextWidth(help, 0.185f, st.font, st), T + (tab - high(0.185f)) * 0.5f + 0.001f, 0.185f, kDim);
        const bool hot = in(0.968f, T + 0.005f, 0.024f, tab - 0.008f); if (hot) box(0.968f, T + 0.005f, 0.024f, tab - 0.008f, 0.007f, Color{230, 70, 70, 200});
        text("X", 0.980f, T + (tab - high(0.22f)) * 0.5f + 0.001f, 0.22f, kText, true, shvi::ui::Align::Center);
        if (hot && press) { shvi::ui::Submit(be, L); DropLeave(); return; }
    }
    const long turned = fcWheel_.exchange(0); drWheel_ += turned; const int notch = static_cast<int>(drWheel_ / 120); drWheel_ -= notch * 120L;
    const float y0 = T + tab + 0.008f, yEnd = 0.992f;
    drWant_.clear();
    std::vector<std::array<float, 2>> marks;
    bool grid = false; float gx = 0, gy = 0, gw = 0, gh = 0;
    if (notch && (mouse || oe_.look) && !DropOver(px, py)) { if (oe_.pull == OH_NONE) FcPace(notch), oe_.note = "Camera speed " + std::to_string(static_cast<int>(FcVal("leo.freespeed", 15.0f))) + " m/s", oe_.out = now + 900; }
    if (drTab_ == 0) {
        if (drStale_) DrFilter();
        if (drType_) DrKeys(now);
        const float cx = 0.010f, cw = 0.170f, rh = 0.0262f; const int rows = static_cast<int>((yEnd - y0) / rh);
        struct Row { int kind, i; }; std::vector<Row> list{{0, 0}, {3, 0}};
        for (int i = 0; i < static_cast<int>(drCats_.size()); ++i) { list.push_back({1, i}); if (drOpen_ == i) for (int g = drCats_[static_cast<std::size_t>(i)].first; g < drCats_[static_cast<std::size_t>(i)].first + drCats_[static_cast<std::size_t>(i)].count; ++g) list.push_back({2, g}); }
        const int most = std::max(0, static_cast<int>(list.size()) - rows);
        if (notch && in(0, T, cx + cw + 0.008f, 1 - T)) drCatScroll_ -= notch * 2;
        drCatScroll_ = std::clamp(drCatScroll_, 0, most);
        for (int r = 0; r < rows && r + drCatScroll_ < static_cast<int>(list.size()); ++r) {
            const Row q = list[static_cast<std::size_t>(r + drCatScroll_)]; const float y = y0 + rh * static_cast<float>(r), ix = cx + (q.kind == 2 ? 0.018f : 0.006f);
            const bool hot = in(cx, y, cw, rh), on = q.kind == 3 ? drFilter_ == "scripts" : q.kind == 0 ? drCat_ < 0 && drOpen_ < 0 && drFilter_ != "scripts" : q.kind == 1 ? drOpen_ == q.i && drCat_ < 0 : drCat_ == q.i;
            if (on) box(cx, y + 0.001f, cw, rh - 0.002f, 0.006f, Color{kOn.r, kOn.g, kOn.b, 70}); else if (hot) box(cx, y + 0.001f, cw, rh - 0.002f, 0.006f, Color{255, 255, 255, 16});
            std::string name = q.kind == 3 ? "With scripts" : q.kind == 0 ? "All objects" : q.kind == 1 ? drCats_[static_cast<std::size_t>(q.i)].name : std::string(kPropGroups[q.i]);
            if (q.kind == 2) { if (const auto c = name.find(':'); c != std::string::npos) name = name.substr(std::min(c + 2, name.size())); if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))); }
            text(fit(name, cw - 0.030f, 0.205f, q.kind != 2), ix, y + (rh - high(0.205f)) * 0.5f, 0.205f, on ? kText : q.kind == 2 ? kDim : kText, q.kind != 2);
            if (q.kind == 1) text(drOpen_ == q.i ? "-" : "+", cx + cw - 0.010f, y + (rh - high(0.22f)) * 0.5f, 0.22f, kDim, true, shvi::ui::Align::Center);
            if (hot && press) {
                drFilter_.clear(), drType_ = false, drStale_ = true;
                if (q.kind == 0) drCat_ = drOpen_ = -1; else if (q.kind == 3) drCat_ = drOpen_ = -1, drFilter_ = "scripts"; else if (q.kind == 1) { if (drOpen_ == q.i && drCat_ < 0) drOpen_ = -1; else drOpen_ = q.i; drCat_ = -1; } else drCat_ = drCat_ == q.i ? -1 : q.i;
            }
        }
        if (most > 0) { const float h = yEnd - y0, k = h * static_cast<float>(rows) / static_cast<float>(list.size()); box(cx + cw + 0.002f, y0 + (h - k) * static_cast<float>(drCatScroll_) / static_cast<float>(most), 0.0022f, k, 0.002f, Color{255, 255, 255, 46}); }
        gx = 0.196f, gw = 0.592f; const float sy = y0 - 0.002f, shh = 0.034f;
        sh::Rect(L, 0.1885f, T + tab, 0.0008f, 1 - T - tab, kLine), sh::Rect(L, 0.7965f, T + tab, 0.0008f, 1 - T - tab, kLine);
        const float sw = 0.330f; const bool hotS = in(gx, sy, sw, shh);
        box(gx, sy, sw, shh, 0.008f, kBox); if (drType_ || hotS) sh::Ring(L, gx, sy, sw, shh, 0.008f, 0.0016f, drType_ ? kOn : Color{255, 255, 255, 60}, drType_ ? kOn : Color{255, 255, 255, 60}, asp, 6);
        if (hotS && press) drType_ = true, drKey_ = 0; else if (press && drType_) drType_ = false;
        text(drFilter_.empty() && !drType_ ? "Search " + std::to_string(std::size(kPropsAll)) + " objects..." : fit(drFilter_, sw - 0.03f, 0.225f) + (drType_ && now / 500 % 2 ? "|" : ""), gx + 0.008f, sy + (shh - high(0.225f)) * 0.5f, 0.225f, drFilter_.empty() ? kDim : kText);
        if (!drFilter_.empty()) { const bool hotX = in(gx + sw - 0.020f, sy, 0.020f, shh); text("x", gx + sw - 0.010f, sy + (shh - high(0.22f)) * 0.5f - 0.001f, 0.22f, hotX ? kText : kDim, true, shvi::ui::Align::Center); if (hotX && press) drFilter_.clear(), drStale_ = true; }
        text(std::to_string(drShown_.size()) + (drShown_.size() == 1 ? " object" : " objects"), gx + sw + 0.012f, sy + (shh - high(0.20f)) * 0.5f, 0.20f, kDim);
        const float side = 0.0935f, name = 0.0225f, ph = side + name + 0.0065f; gy = sy + shh + 0.008f;
        drCols_ = std::clamp(static_cast<int>(gw * asp / (side + 0.010f)), 3, 16); const float pw = gw / static_cast<float>(drCols_); const int vis = std::max(1, static_cast<int>((yEnd - gy + 0.004f) / ph)); gh = ph * static_cast<float>(vis);
        const int all = (static_cast<int>(drShown_.size()) + drCols_ - 1) / drCols_, far = std::max(0, all - vis);
        if (notch && in(0.1885f, T, 0.608f, 1 - T)) drScroll_ -= notch;
        if (far > 0) {
            const float bx = gx + gw + 0.0015f, k = std::max(0.03f, gh * static_cast<float>(vis) / static_cast<float>(all)), at = gy + (gh - k) * static_cast<float>(drScroll_) / static_cast<float>(far);
            if (in(bx - 0.003f, gy, 0.010f, gh) && press) drSlide_ = true; if (!l) drSlide_ = false;
            if (drSlide_) drScroll_ = static_cast<int>(std::lround((py - gy - k * 0.5f) / std::max(0.001f, gh - k) * static_cast<float>(far)));
            box(bx, at, 0.0035f, k, 0.003f, Color{255, 255, 255, static_cast<unsigned char>(drSlide_ ? 120 : 60)});
        }
        drScroll_ = std::clamp(drScroll_, 0, far);
        std::vector<int> tiles(static_cast<std::size_t>(vis * drCols_), -1);
        for (int i = 0; i < vis * drCols_; ++i) {
            const int at = drScroll_ * drCols_ + i; if (at >= static_cast<int>(drShown_.size())) break;
            const int it = tiles[static_cast<std::size_t>(i)] = drShown_[static_cast<std::size_t>(at)]; if (hashNs_ >= 0) drWant_.push_back(DrKey(it));
            const float x = gx + pw * static_cast<float>(i % drCols_), y = gy + ph * static_cast<float>(i / drCols_), sidew = side / asp, x1 = x + (pw - sidew) * 0.5f;
            const bool hot = in(x1, y, sidew, side + name) && !drSlide_;
            box(x1, y, sidew, side, 0.008f, hot || drPick_ == it ? Color{44, 47, 60, 255} : kBox);
            if (drPick_ == it) sh::Ring(L, x1, y, sidew, side, 0.008f, 0.0018f, kOn, kOn, asp, 6);
            if (hashNs_ >= 0) if (const auto f = drItems_.find(DrKey(it)); f == drItems_.end() || f->second.px.empty()) text(f != drItems_.end() && f->second.state == -1 ? "No picture" : "Loading", x1 + sidew * 0.5f, y + side * 0.5f - high(0.17f) * 0.5f, 0.17f, Color{110, 115, 130, 255}, false, shvi::ui::Align::Center);
            text(fit(DrPretty(kPropsAll[it].name), pw - 0.004f, 0.172f), x + pw * 0.5f, y + side + 0.003f, 0.172f, hot || drPick_ == it ? kText : kDim, false, shvi::ui::Align::Center);
            if (hashNs_ >= 0 && PuFind(DrKey(it))) marks.push_back({x1 + sidew - 0.003f, y + 0.004f});
            if (hot && press) {
                if (drClick_ == it && now < drClickAt_ + 350) { DrDropAt(it, 0.5f, 0.34f); drClick_ = -1; } else drClick_ = it, drClickAt_ = now;
                drPick_ = it, drDrag_ = 1, drDragItem_ = it, drDragX_ = px, drDragY_ = py, drType_ = false;
            }
        }
        if (drShown_.empty()) text("No object is called that", gx + gw * 0.5f, gy + 0.09f, 0.24f, kDim, false, shvi::ui::Align::Center);
        drSeen_ = drWant_.size();
        if (hashNs_ >= 0) for (const int row : {vis, vis + 1, -1, vis + 2, vis + 3, -2}) for (int i = 0; i < drCols_; ++i) {
            const int at = (drScroll_ + row) * drCols_ + i; if (at >= 0 && at < static_cast<int>(drShown_.size())) drWant_.push_back(DrKey(drShown_[static_cast<std::size_t>(at)]));
        }
        grid = true;
        if (tiles != drTiles_) drTiles_ = tiles, drDirty_ = true;
        if (drDirty_ && now >= drAtlasAt_) DrAtlas(vis, pw, ph, side, now);
        const float bx = 0.806f, bw = 0.184f, bh = 0.212f;
        const int show = drPick_ >= 0 ? drPick_ : tiles[0];
        box(bx, y0, bw, bh, 0.010f, kBox);
        if (show >= 0 && hashNs_ >= 0) {
            const ModelKey k = DrKey(show); DrItem& it = drItems_[k];
            if (std::find(drWant_.begin(), drWant_.end(), k) == drWant_.end()) drWant_.insert(drWant_.begin(), k), ++drSeen_;
            if (k != drBigKey_) drBigKey_ = k, drBig_ = false;
            if (!it.mesh && it.state == 4) it.state = 0;
            if (it.mesh && !drSpinAsk_ && now >= drSpinAt_) { drSpin_ += std::min<std::uint64_t>(now - drSpinAt_ + 33, 100) * 0.0007f, drSpinAt_ = now + 33, drSpinAsk_ = true; pedmesh::ObjPicture(1, it.mesh, drSpin_, kDrBig); }
            text(fit(DrPretty(kPropsAll[show].name), bw, 0.25f, true), bx, y0 + bh + 0.007f, 0.25f, kText, true);
            std::string info = kPropGroups[kPropsAll[show].group];
            if (it.mesh) { char b[90]; std::snprintf(b, sizeof(b), "%.2f x %.2f x %.2f m", it.mesh->mx[0] - it.mesh->mn[0], it.mesh->mx[1] - it.mesh->mn[1], it.mesh->mx[2] - it.mesh->mn[2]); info = b; }
            text(fit(info, bw, 0.19f), bx, y0 + bh + 0.026f, 0.19f, kDim);
            text(fit("Drag it into the world, or double click", bw, 0.19f), bx, y0 + bh + 0.041f, 0.19f, kDim);
            if (const PropUse* u = PuFind(k)) text(fit(PuText(*u), bw, 0.20f, true), bx, y0 + bh + 0.057f, 0.20f, kOn, true);
            if (!drBig_) text(it.state == -1 ? "No picture" : "Loading", bx + bw * 0.5f, y0 + bh * 0.5f - 0.007f, 0.20f, kDim, false, shvi::ui::Align::Center);
        }
    } else {
        drType_ = false;
        const OeThing* t = OeLeft(oe_.sel) ? OeKnown(oe_.sel) : nullptr;
        text(t ? fit(t->car ? "Chosen: a vehicle" : "Chosen: " + OeName(ModelOf(oe_.sel)), 0.5f, 0.25f, true) : std::string("Nothing chosen. These are for the next objects you place"), 0.016f, y0 + 0.002f, 0.25f, kText, true);
        struct Sw { const char *id, *name, *what; }; static constexpr Sw kSw[2] = {{"obj.loose", "Physics", "It can fall, roll and be pushed"}, {"obj.solid", "No collision", "You and cars go through it"}};
        float x = 0.016f; const float y1 = y0 + 0.032f, w = 0.235f, h = 0.062f;
        for (const Sw& s : kSw) {
            Feature* f = Find(s.id); if (!f) continue; const bool hot = in(x, y1, w, h);
            box(x, y1, w, h, 0.010f, hot ? Color{38, 41, 52, 255} : kBox), text(s.name, x + 0.012f, y1 + 0.010f, 0.24f, kText, true), text(fit(s.what, w - 0.060f, 0.19f), x + 0.012f, y1 + 0.034f, 0.19f, kDim);
            const float tw = 0.026f, th = 0.022f, tx = x + w - tw - 0.010f, ty = y1 + (h - th) * 0.5f, kn = th - 0.006f;
            box(tx, ty, tw, th, th * 0.5f, f->on ? kOn : Color{70, 74, 88, 255}), box(f->on ? tx + tw - (kn + 0.003f) / asp : tx + 0.003f / asp, ty + 0.003f, kn / asp, kn, kn * 0.5f, Color{255, 255, 255, 255});
            if (hot && press) f->on = !f->on, OeApply();
            x += w + 0.010f;
        }
        if (Feature* f = Find("obj.alpha")) {
            const float ww = 0.300f, bx = x + 0.012f, bw = ww - 0.024f, by = y1 + 0.041f, k = static_cast<float>(f->i - 30) / 225.0f;
            box(x, y1, ww, h, 0.010f, kBox), text("See-through", x + 0.012f, y1 + 0.010f, 0.24f, kText, true);
            const std::string v = f->i >= 255 ? "Solid" : std::to_string(f->i * 100 / 255) + " %"; text(v, x + ww - 0.012f, y1 + 0.011f, 0.21f, kDim, false, shvi::ui::Align::Right);
            box(bx, by, bw, 0.006f, 0.003f, Color{70, 74, 88, 255}), box(bx, by, std::max(bw * k, 0.001f), 0.006f, 0.003f, kOn), box(bx + bw * k - 0.008f / asp, by - 0.005f, 0.016f / asp, 0.016f, 0.008f, Color{255, 255, 255, 255});
            if (in(x, y1 + 0.028f, ww, h - 0.028f) && press) drSlide_ = true; if (!l) drSlide_ = false;
            if (drSlide_) { const int to = 30 + static_cast<int>(std::lround(std::clamp((px - bx) / bw, 0.0f, 1.0f) * 225.0f)); if (to != f->i) f->i = to, OeApply(); }
        }
        x = 0.016f; const float y2 = y1 + h + 0.012f;
        struct Bt { const char* name; bool need; int what; }; static constexpr Bt kBt[] = {{"Put on the ground", true, 0}, {"Copy", true, 1}, {"Straight, normal size", true, 2}, {"Undo", true, 3}, {"Remove", true, 4}, {"Remove all I placed", false, 5}};
        for (const Bt& q : kBt) {
            const float bw = shvi::ui::TextWidth(q.name, 0.225f, st.boldFont, st) + 0.024f, bh = 0.038f; const bool can = !q.need || t, hot = can && in(x, y2, bw, bh);
            box(x, y2, bw, bh, 0.009f, hot ? kOn : kBox), text(q.name, x + bw * 0.5f, y2 + (bh - high(0.225f)) * 0.5f, 0.225f, !can ? Color{95, 99, 112, 255} : hot ? st.textSelected : kText, true, shvi::ui::Align::Center);
            if (hot && press) { if (q.what == 0) OeGround(); else if (q.what == 1) OeCopy(); else if (q.what == 2) OeStraight(); else if (q.what == 3) OeBack(); else if (q.what == 4) OeRemove(oe_.sel); else OeClear(); t = OeLeft(oe_.sel) ? OeKnown(oe_.sel) : nullptr; }
            x += bw + 0.008f;
        }
        text("Arrows move it, rings turn it, cubes change its size, the white cube changes the whole size. Or just drag the object itself.", 0.016f, y2 + 0.056f, 0.20f, kDim);
        if (drDirty_ && now >= drAtlasAt_) drDirty_ = false;
    }
    shvi::ui::Submit(be, L), L.clear();
    const auto image = [](int slot, float x, float y, float w, float h, std::uint32_t c) { shvi::invoke<void>(shvi::sdk::EngineHash("UI_DRAW_IMAGE"), slot, x, y, x + w, y, x + w, y + h, x, y + h, c); };
    if (grid && drAtlasW_) image(4, gx, gy, gw, gh, 0xFFFFFFFFu);
    if (grid && drBig_) { const float h = 0.204f, w = h / asp; image(5, 0.806f + (0.184f - w) * 0.5f, y0 + 0.004f, w, h, 0xFFFFFFFFu); }
    for (const auto& m : marks) { const float bw = shvi::ui::TextWidth("Scripts", 0.150f, st.boldFont, st) + 0.008f, bh = 0.0165f; box(m[0] - bw, m[1], bw, bh, 0.005f, kOn), text("Scripts", m[0] - bw * 0.5f, m[1] + (bh - high(0.150f)) * 0.5f, 0.150f, st.textSelected, true, shvi::ui::Align::Center); }
    if (!marks.empty()) shvi::ui::Submit(be, L), L.clear();
    if (drDrag_) {
        if (drDrag_ == 1 && std::hypot((px - drDragX_) * asp, py - drDragY_) > 0.012f) drDrag_ = 2;
        if (drDrag_ == 2) {
            const std::string s = DrPretty(kPropsAll[drDragItem_].name); const float w = shvi::ui::TextWidth(s, 0.21f, st.boldFont, st) + 0.016f;
            box(px + 0.010f, py + 0.010f, w, 0.028f, 0.008f, kOn), text(s, px + 0.018f, py + 0.010f + (0.028f - high(0.21f)) * 0.5f, 0.21f, st.textSelected, true);
        }
        if (let || !l) { if (drDrag_ == 2 && mouse && !DropOver(px, py)) DrDropAt(drDragItem_, px, py); drDrag_ = 0; }
    }
    std::string note = now < oe_.out ? oe_.note : oe_.want ? "Loading " + OeName(oe_.want) : std::string();
    if (!note.empty()) {
        const bool by = oe_.pull != OH_NONE; const float w = shvi::ui::TextWidth(note, 0.24f, st.boldFont, st) + 0.020f, h = 0.032f, x = by ? std::min(px + 0.014f, 0.99f - w) : 0.5f - w * 0.5f, y = by ? std::max(0.01f, py - 0.045f) : kDrTop - 0.088f;
        box(x, y, w, h, 0.010f, Color{15, 16, 21, 235}), text(note, x + w * 0.5f, y + (h - high(0.24f)) * 0.5f, 0.24f, kText, true, shvi::ui::Align::Center);
    }
    if (op_.in) { const float h = 0.012f, w = h / asp; box(op_.x - w * 0.5f, op_.y - h * 0.5f, w, h, h * 0.5f, Color{255, 255, 255, 235}); sh::Ring(L, op_.x - w * 0.5f, op_.y - h * 0.5f, w, h, h * 0.5f, 0.002f, st.accent, st.accent2, asp); }
    shvi::ui::Submit(be, L);
}
private:
long drWheel_ = 0;
void DrDropAt(int i, float x, float y) {
    if (hashNs_ < 0 || i < 0) return;
    if (OeBusy()) { oe_.note = "Wait for the last one", oe_.out = GetTickCount64() + 1500; return; }
    Vec3 at{}, n{}; Ref what{}; const Vec3 d = OeRay(x, y);
    if (!OeTrace(oeCam_, d, 120.0f, Ref{}, &at, &n, &what)) at = Add(oeCam_, Mul(d, 8.0f)), n = V(0, 0, 0);
    OeDrop(DrKey(i), at, n, false);
}
void DrAtlas(int rows, float pw, float ph, float side, std::uint64_t now) {
    const float pitch = pw * oeAspect_; const int cw = static_cast<int>(std::lround(pitch / side * kDrPic)), ch = static_cast<int>(std::lround(ph / side * kDrPic)), w = cw * drCols_, h = ch * rows;
    drDirty_ = false, drAtlasAt_ = now + 100;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) { drAtlasW_ = 0; return; }
    drAtlas_.assign(std::size_t(w) * h * 4, 0);
    for (std::size_t i = 0; i < drTiles_.size(); ++i) {
        if (drTiles_[i] < 0 || hashNs_ < 0) continue;
        const auto f = drItems_.find(DrKey(drTiles_[i])); if (f == drItems_.end() || f->second.px.size() != std::size_t(kDrPic) * kDrPic * 4) continue;
        const int x = static_cast<int>(i) % drCols_ * cw + (cw - kDrPic) / 2, y = static_cast<int>(i) / drCols_ * ch;
        for (int r = 0; r < kDrPic; ++r) if (x >= 0 && y + r < h) std::memcpy(&drAtlas_[(std::size_t(y + r) * w + x) * 4], &f->second.px[std::size_t(r) * kDrPic * 4], std::size_t(kDrPic) * 4);
    }
    drAtlasW_ = w, drAtlasH_ = h;
    shvi::invoke<void>(shvi::sdk::EngineHash("UI_IMAGE_SET"), 4, w, h, reinterpret_cast<std::uint64_t>(drAtlas_.data()));
}
