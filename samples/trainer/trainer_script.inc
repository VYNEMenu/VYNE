struct ScRow { int kind = 0; std::string label, hint; vylua::Value fn; bool on = false; float f = 0; int i = 0; float mn = 0, mx = 1, st = 1; bool whole = false, call = false; std::vector<std::string> opts; int page = 0, to = 0; };
struct ScJob { vylua::Value fn; double every = 0, next = 0; bool once = false, dead = false; };
struct Script {
    std::string file, name;
    std::filesystem::file_time_type time{};
    vylua::Interp in;
    std::vector<std::shared_ptr<ScRow>> rows;
    std::vector<std::string> pages{""}, into{""}, places;
    std::vector<ScJob> jobs, add;
    std::map<std::string, std::string> kept;
    std::map<int, bool> keys;
    int page = 0, base = 0, errors = 0;
    bool on = true, dirty = false;
    std::string err;
};
std::vector<std::shared_ptr<Script>> scripts_;
std::vector<std::string> scOff_;
std::uint64_t scLook_ = 0, scSave_ = 0;
bool scStart_ = false;
static std::string ScDir() { static const std::string d = Home263() + "scripts\\"; return d; }
static std::uint64_t ScBits(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }
static float ScFloat(std::uint64_t c) { float f; std::memcpy(&f, &c, 4); return f; }
static vylua::Value ScVec(const Vec3& v) { auto t = std::make_shared<vylua::Table>(); t->Set("x", v.x), t->Set("y", v.y), t->Set("z", v.z); return t; }
static vylua::Value ScEnt(const Ref& r) { if (!Valid(r)) return {}; auto t = std::make_shared<vylua::Table>(); t->Set("lo", static_cast<std::int64_t>(r.lo)), t->Set("hi", static_cast<std::int64_t>(r.hi)); return t; }
static Ref ScRef(const vylua::List& a, std::size_t i, const char* who) {
    const vylua::Table& t = vylua::Interp::Tb(a, i, who);
    const vylua::Value lo = t.Get("lo"), hi = t.Get("hi");
    if (lo.t != vylua::Value::Int || hi.t != vylua::Value::Int) throw vylua::Error(std::string(who) + " needs a person, vehicle or object");
    const Ref r{static_cast<std::uint64_t>(lo.i), static_cast<std::uint64_t>(hi.i)};
    if (!Valid(r) || !A::DOES_ENTITY_EXIST(r)) throw vylua::Error(std::string(who) + ": that one is gone");
    return r;
}
static Vec3 ScPos(const vylua::List& a, std::size_t* i, const char* who) {
    using I = vylua::Interp;
    float o[3];
    if (I::Arg(a, *i).t == vylua::Value::Tab) { const vylua::Table& t = *a[(*i)++].tab; const vylua::List l{t.Get("x"), t.Get("y"), t.Get("z")}; for (std::size_t k = 0; k < 3; ++k) o[k] = static_cast<float>(I::Num(l, k, who)); }
    else for (float& x : o) x = static_cast<float>(I::Num(a, (*i)++, who));
    if (!std::isfinite(o[0] + o[1] + o[2]) || std::fabs(o[0]) > 50000 || std::fabs(o[1]) > 50000 || std::fabs(o[2]) > 10000) throw vylua::Error(std::string(who) + ": that place is outside the map");
    return V(o[0], o[1], o[2]);
}
static int ScKey(const std::string& name) {
    std::string k = Lower(name);
    if (k.size() == 1 && std::isalnum(static_cast<unsigned char>(k[0]))) return std::toupper(static_cast<unsigned char>(k[0]));
    if (k.size() > 1 && k[0] == 'f' && std::isdigit(static_cast<unsigned char>(k[1]))) { const int n = std::atoi(k.c_str() + 1); if (n >= 1 && n <= 24) return VK_F1 + n - 1; }
    static const std::pair<const char*, int> kk[] = {{"space", VK_SPACE}, {"shift", VK_SHIFT}, {"ctrl", VK_CONTROL}, {"alt", VK_MENU}, {"tab", VK_TAB}, {"enter", VK_RETURN}, {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT},
                                                  {"mouse1", VK_LBUTTON}, {"mouse2", VK_RBUTTON}, {"mouse3", VK_MBUTTON}, {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"home", VK_HOME}, {"end", VK_END}, {"pageup", VK_PRIOR}, {"pagedown", VK_NEXT}, {"backspace", VK_BACK}};
    for (const auto& [n, v] : kk) if (k == n) return v;
    throw vylua::Error("there is no key called " + name);
}
void ScFail(Script& s, const std::string& what) {
    s.err = what;
    Log("trainer: script " + s.file + ": " + what);
    if (++s.errors >= 3) { s.on = false; s.jobs.clear(); if (std::find(scOff_.begin(), scOff_.end(), s.file) == scOff_.end()) scOff_.push_back(s.file); ScOffWrite(); MenuNow(); }
    WswSay("SCRIPT " + SvUp(s.name) + (s.on ? ": " : " IS SWITCHED OFF: ") + what, 7000);
}
bool ScCall(Script& s, const vylua::Value& fn, vylua::List args, long long steps = 200000) {
    if (fn.t != vylua::Value::Fn) return true;
    try { vylua::List out; s.in.steps = steps, s.in.depth = 0; s.in.Call(fn, args, out); return true; }
    catch (const vylua::Error& e) { ScFail(s, e.what()); }
    catch (const std::exception& e) { ScFail(s, e.what()); }
    return false;
}
void ScOffWrite() const { std::ofstream o(ScDir() + "_off.txt", std::ios::trunc); for (const std::string& f : scOff_) o << f << '\n'; }
void ScKeep(Script& s) {
    s.dirty = false;
    std::error_code ec;
    std::filesystem::create_directories(ScDir() + "_saved", ec);
    std::ofstream o(ScDir() + "_saved\\" + s.file + ".txt", std::ios::trunc);
    for (const auto& [k, v] : s.kept) o << k << '\t' << v << '\n';
}
static std::string ScLine(std::string t) { for (char& c : t) if (c == '\n' || c == '\r' || c == '\t') c = ' '; return t; }
bool ScCommand(const std::string& line) {
    const std::string all = Lower(line);
    const std::size_t sp = all.find(' ');
    const std::string w = all.substr(0, sp), rest = sp == std::string::npos ? std::string() : all.substr(sp + 1);
    for (int c = 0; c < static_cast<int>(std::size(kQuick)); ++c) {
        if (!QuickIs(c, w)) continue;
        if (kQuick[c].run[0] == '!') { QuickRun(c, rest); return true; }
        if (c == 0 && vehicleCount_ == 0) LoadGameVehicles(true);
        if ((c == 1 || c == 2) && pedModels_.empty()) LoadGamePeds(true), EnsurePedNames();
        Feature *l = Find(kQuick[c].list), *g = Find(kQuick[c].run);
        if (!l || !g) return false;
        int best = 0, at = -1;
        const std::vector<std::string> words = QWords(rest);
        for (std::size_t i = 0; i < l->options.size(); ++i) if (const int n = QScore(Lower(l->options[i]), rest, words); n > best) best = n, at = static_cast<int>(i);
        if (at < 0) return false;
        l->i = at;
        return Activate(*g);
    }
    return false;
}
void ScLib(Script& s) {
    using vylua::Value; using vylua::List; using I = vylua::Interp;
    Script* sp = &s;
    I& in = s.in;
    in.Base();
    const auto put = [](std::shared_ptr<vylua::Table>& t, const char* n, vylua::Native f) { t->Set(Value(n), I::Make(std::move(f))); };
    const auto need = [this] { if (!Valid(ctx_.ped)) throw vylua::Error("you are not in the game yet"); };
    const auto say = [this, sp](I&, List& a, List&) { std::string t; for (const Value& v : a) t += (t.empty() ? "" : "  ") + vylua::Text(v); Log("script " + sp->file + ": " + t.substr(0, 400)); };
    in.Give("print", say), in.Give("log", say);
    in.Give("notify", [this](I&, List& a, List&) { WswSay(I::Txt(a, 0, "notify").substr(0, 200), static_cast<int>(std::clamp(I::Num(a, 1, "notify", 3), 0.5, 20.0) * 1000)); });
    const auto row = [sp](int kind, const std::string& label) -> std::shared_ptr<ScRow> {
        if (sp->rows.size() >= 600) throw vylua::Error("too many rows");
        auto r = std::make_shared<ScRow>();
        r->kind = kind, r->label = label.substr(0, 90), r->page = sp->page;
        sp->rows.push_back(r);
        return r;
    };
    const auto kept = [sp](const std::string& label) -> const std::string* { const auto it = sp->kept.find("row " + ScLine(label)); return it == sp->kept.end() ? nullptr : &it->second; };
    in.Give("section", [row](I&, List& a, List&) { row(5, I::Txt(a, 0, "section")); });
    in.Give("text", [row](I&, List& a, List&) { row(4, I::Txt(a, 0, "text")); });
    in.Give("button", [row](I&, List& a, List&) { auto r = row(0, I::Txt(a, 0, "button")); r->fn = I::Arg(a, 1); if (a.size() > 2) r->hint = I::Txt(a, 2, "button"); });
    in.Give("toggle", [row, kept](I&, List& a, List& o) {
        auto r = row(1, I::Txt(a, 0, "toggle"));
        r->on = I::Arg(a, 1).True(), r->fn = I::Arg(a, 2);
        if (a.size() > 3) r->hint = I::Txt(a, 3, "toggle");
        if (const std::string* k = kept(r->label)) r->on = *k == "1";
        r->call = r->on;
        o.push_back(I::Make([r](I&, List& x, List& y) { if (!x.empty()) r->on = x[0].True(); y.push_back(Value(r->on)); }));
    });
    in.Give("slider", [row, kept](I&, List& a, List& o) {
        auto r = row(2, I::Txt(a, 0, "slider"));
        r->mn = static_cast<float>(I::Num(a, 1, "slider")), r->mx = static_cast<float>(I::Num(a, 2, "slider")), r->f = static_cast<float>(I::Num(a, 3, "slider", r->mn));
        r->whole = I::Arg(a, 1).t == Value::Int && I::Arg(a, 2).t == Value::Int && I::Arg(a, 3).t != Value::Num && I::Arg(a, 4).t != Value::Num;
        r->st = static_cast<float>(I::Num(a, 4, "slider", r->whole ? 1 : (r->mx - r->mn) / 20)), r->fn = I::Arg(a, 5);
        if (a.size() > 6) r->hint = I::Txt(a, 6, "slider");
        if (!(r->mx > r->mn) || !(r->st > 0)) throw vylua::Error("slider: the most must be above the least, and the step above 0");
        if (const std::string* k = kept(r->label)) { const float f = static_cast<float>(std::atof(k->c_str())); r->call = f != r->f, r->f = f; }
        r->f = std::clamp(r->f, r->mn, r->mx), r->i = static_cast<int>(std::lround(r->f));
        o.push_back(I::Make([r](I&, List& x, List& y) { if (!x.empty()) r->f = std::clamp(static_cast<float>(I::Num(x, 0, "slider")), r->mn, r->mx), r->i = static_cast<int>(std::lround(r->f)); y.push_back(r->whole ? Value(r->i) : Value(r->f)); }));
    });
    in.Give("choice", [row, kept](I&, List& a, List& o) {
        auto r = row(3, I::Txt(a, 0, "choice"));
        for (const Value& v : I::Tb(a, 1, "choice").arr) r->opts.push_back(vylua::Text(v).substr(0, 90));
        if (r->opts.empty()) throw vylua::Error("choice: the list is empty");
        r->i = static_cast<int>(I::Num(a, 2, "choice", 1)) - 1, r->fn = I::Arg(a, 3);
        if (a.size() > 4) r->hint = I::Txt(a, 4, "choice");
        if (const std::string* k = kept(r->label)) for (std::size_t n = 0; n < r->opts.size(); ++n) if (r->opts[n] == *k) r->call = r->i != static_cast<int>(n), r->i = static_cast<int>(n);
        r->i = std::clamp(r->i, 0, static_cast<int>(r->opts.size()) - 1);
        o.push_back(I::Make([r](I&, List& x, List& y) { if (!x.empty()) r->i = std::clamp(static_cast<int>(I::Num(x, 0, "choice")) - 1, 0, static_cast<int>(r->opts.size()) - 1); y = {Value(r->i + 1), Value(r->opts[static_cast<std::size_t>(r->i)])}; }));
    });
    in.Give("page", [row, sp](I&, List& a, List&) {
        sp->page = sp->base;
        if (a.empty()) return;
        if (sp->pages.size() >= 60) throw vylua::Error("too many pages");
        auto r = row(6, I::Txt(a, 0, "page"));
        sp->pages.push_back(r->label), sp->into.push_back(""), r->to = sp->page = static_cast<int>(sp->pages.size()) - 1;
    });
    in.Give("name", [sp](I&, List& a, List&) { sp->name = I::Txt(a, 0, "name").substr(0, 60); });
    in.Give("place", [sp](I&, List& a, List&) { if (sp->places.size() >= 10) throw vylua::Error("too many places"); sp->places.push_back(I::Txt(a, 0, "place").substr(0, 200)); });
    in.Give("into", [sp](I&, List& a, List&) {
        sp->page = sp->base = 0;
        if (a.empty()) return;
        if (sp->pages.size() >= 60) throw vylua::Error("too many pages");
        sp->pages.push_back(""), sp->into.push_back(I::Txt(a, 0, "into").substr(0, 200)), sp->page = sp->base = static_cast<int>(sp->pages.size()) - 1;
    });
    const auto job = [sp](const Value& f, double every, bool once) { if (f.t != Value::Fn) throw vylua::Error("a function is needed here"); if (sp->jobs.size() + sp->add.size() > 100) throw vylua::Error("too many jobs at once"); ScJob j; j.fn = f, j.every = every, j.next = AvNow() + (once ? every : 0), j.once = once; sp->add.push_back(j); };
    in.Give("onTick", [job](I&, List& a, List&) { job(I::Arg(a, 0), 0, false); });
    in.Give("every", [job](I&, List& a, List&) { job(I::Arg(a, 1), std::max(0.0, I::Num(a, 0, "every")), false); });
    in.Give("after", [job](I&, List& a, List&) { job(I::Arg(a, 1), std::max(0.0, I::Num(a, 0, "after")), true); });
    in.Give("clock", [](I&, List&, List& o) { o.push_back(Value(AvNow())); });
    in.Give("keyDown", [](I&, List& a, List& o) { const int k = ScKey(I::Txt(a, 0, "keyDown")); o.push_back(Value(!mny::typing.load() && mny::GameFocused() && mny::Key(k))); });
    in.Give("keyPressed", [sp](I&, List& a, List& o) { const int k = ScKey(I::Txt(a, 0, "keyPressed")); const bool d = !mny::typing.load() && mny::GameFocused() && mny::Key(k); bool& was = sp->keys[k]; o.push_back(Value(d && !was)); was = d; });
    in.Give("vec", [](I&, List& a, List& o) { o.push_back(ScVec(V(static_cast<float>(I::Num(a, 0, "vec")), static_cast<float>(I::Num(a, 1, "vec")), static_cast<float>(I::Num(a, 2, "vec"))))); });
    in.Give("dist", [](I&, List& a, List& o) { std::size_t i = 0; const Vec3 p = ScPos(a, &i, "dist"), q = ScPos(a, &i, "dist"); o.push_back(Value(std::sqrt(Dist2(p, q)))); });
    in.Give("save", [sp](I&, List& a, List&) {
        const Value& v = I::Arg(a, 1); const std::string k = "own " + ScLine(I::Txt(a, 0, "save"));
        if (v.t == Value::Nil) sp->kept.erase(k);
        else if (v.t == Value::Tab || v.t == Value::Fn) throw vylua::Error("save keeps numbers, texts and true or false only");
        else { if (sp->kept.size() > 500) throw vylua::Error("save: too many"); sp->kept[k] = (v.t == Value::Bool ? "b" : v.t == Value::Int ? "i" : v.t == Value::Num ? "n" : "s") + ScLine(vylua::Text(v)).substr(0, 2000); }
        sp->dirty = true;
    });
    in.Give("load", [sp](I&, List& a, List& o) {
        const auto it = sp->kept.find("own " + ScLine(I::Txt(a, 0, "load")));
        if (it == sp->kept.end() || it->second.empty()) { o.push_back(I::Arg(a, 1)); return; }
        const std::string v = it->second.substr(1);
        o.push_back(it->second[0] == 'b' ? Value(v == "true") : it->second[0] == 'i' ? Value(static_cast<std::int64_t>(std::strtoll(v.c_str(), nullptr, 10))) : it->second[0] == 'n' ? Value(std::strtod(v.c_str(), nullptr)) : Value(v));
    });
    in.Give("command", [this, need](I&, List& a, List& o) { need(); o.push_back(Value(ScCommand(I::Txt(a, 0, "command")))); });
    in.Give("run", [this, need](I&, List& a, List& o) { need(); Feature* f = Find(I::Txt(a, 0, "run")); if (!f) throw vylua::Error("run: the menu has nothing called " + vylua::Text(a[0])); if (f->kind == Kind::Toggle) f->on = !f->on; o.push_back(Value(Activate(*f))); });
    in.Give("set", [this, need](I&, List& a, List& o) {
        need();
        Feature* f = Find(I::Txt(a, 0, "set"));
        if (!f) throw vylua::Error("set: the menu has nothing called " + vylua::Text(a[0]));
        const Value& v = I::Arg(a, 1);
        if (f->kind == Kind::Toggle) f->on = v.True();
        else if (f->kind == Kind::Int) f->i = std::clamp(static_cast<int>(I::Num(a, 1, "set")), f->imin, f->imax);
        else if (f->kind == Kind::Float) f->f = std::clamp(static_cast<float>(I::Num(a, 1, "set")), f->fmin, f->fmax);
        else if (f->kind == Kind::Choice) {
            int at = v.Number() ? static_cast<int>(v.D()) - 1 : -1;
            if (v.t == Value::Str) for (std::size_t i = 0; i < f->options.size(); ++i) if (Lower(f->options[i]) == Lower(*v.s)) at = static_cast<int>(i);
            if (at < 0 || at >= static_cast<int>(f->options.size())) throw vylua::Error("set: that is not in the list");
            f->i = at;
        }
        o.push_back(Value(Activate(*f)));
    });
    in.Give("get", [this](I&, List& a, List& o) { Feature* f = Find(I::Txt(a, 0, "get")); if (!f) o.push_back(Value()); else o.push_back(f->kind == Kind::Toggle ? Value(f->on) : f->kind == Kind::Float ? Value(f->f) : f->kind == Kind::Choice ? Value(f->i + 1) : Value(f->i)); });
    auto pl = std::make_shared<vylua::Table>();
    put(pl, "ped", [this](I&, List&, List& o) { o.push_back(ScEnt(ctx_.ped)); });
    put(pl, "pos", [this, need](I&, List&, List& o) { need(); o.push_back(ScVec(A::GET_ENTITY_COORDS(ctx_.ped, true))); });
    put(pl, "heading", [this, need](I&, List& a, List& o) { need(); if (!a.empty()) A::SET_ENTITY_HEADING(ctx_.Target(), static_cast<float>(I::Num(a, 0, "player.heading"))); o.push_back(Value(A::GET_ENTITY_HEADING(ctx_.Target()))); });
    put(pl, "teleport", [this, need](I&, List& a, List&) { need(); std::size_t i = 0; const Vec3 p = ScPos(a, &i, "player.teleport"); LoadedMoveTo(ctx_, "a script's place", p); });
    put(pl, "health", [this, need](I&, List& a, List& o) { need(); if (!a.empty()) A::SET_ENTITY_HEALTH(ctx_.ped, static_cast<int>(std::clamp(I::Num(a, 0, "player.health"), 0.0, 10000.0)), Ref{}, false, false); o.push_back(Value(static_cast<int>(A::GET_ENTITY_HEALTH(ctx_.ped)))); });
    put(pl, "inVehicle", [this](I&, List&, List& o) { o.push_back(Value(ctx_.inVehicle)); });
    put(pl, "vehicle", [this](I&, List&, List& o) { o.push_back(ctx_.inVehicle ? ScEnt(ctx_.veh) : Value()); });
    put(pl, "shooting", [this, need](I&, List&, List& o) { need(); o.push_back(Value(A::IS_PED_SHOOTING(ctx_.ped))); });
    put(pl, "aimPos", [this, need](I&, List&, List& o) { need(); Vec3 h{}; if (AimHit(A::GET_GAMEPLAY_CAM_COORD(), AimDir(), &h)) o.push_back(ScVec(h)); else o.push_back(Value()); });
    in.globals[in.Id("player")] = Value(pl);
    auto en = std::make_shared<vylua::Table>();
    put(en, "exists", [](I&, List& a, List& o) { bool y = false; if (I::Arg(a, 0).t == Value::Tab) { try { ScRef(a, 0, "entity.exists"), y = true; } catch (const vylua::Error&) {} } o.push_back(Value(y)); });
    put(en, "pos", [](I&, List& a, List& o) { o.push_back(ScVec(A::GET_ENTITY_COORDS(ScRef(a, 0, "entity.pos"), true))); });
    put(en, "health", [](I&, List& a, List& o) { o.push_back(Value(static_cast<int>(A::GET_ENTITY_HEALTH(ScRef(a, 0, "entity.health"))))); });
    put(en, "speed", [](I&, List& a, List& o) { o.push_back(Value(A::GET_ENTITY_SPEED(ScRef(a, 0, "entity.speed")))); });
    put(en, "velocity", [](I&, List& a, List& o) { const Ref r = ScRef(a, 0, "entity.velocity"); if (a.size() > 1) { std::size_t i = 1; const Vec3 v = ScPos(a, &i, "entity.velocity"); A::SET_ENTITY_VELOCITY(r, v); } o.push_back(ScVec(A::VI_GET_ENTITY_BONE_POSITION_PACKED(r, 0))); });
    put(en, "nearby", [this, need](I& i, List& a, List& o) {
        need();
        const std::string k = Lower(I::Txt(a, 0, "entity.nearby"));
        if (k != "people" && k != "vehicles") throw vylua::Error("entity.nearby: \"people\" or \"vehicles\"");
        i.Pay(3000, 0);
        auto t = std::make_shared<vylua::Table>();
        for (const Ref& r : Nearby(ctx_, k == "people" ? SHVI_ENTITY_PED : SHVI_ENTITY_VEHICLE, static_cast<float>(std::clamp(I::Num(a, 1, "entity.nearby", 30), 1.0, 300.0)), true, 64)) t->arr.push_back(ScEnt(r));
        o.push_back(Value(t));
    });
    in.globals[in.Id("entity")] = Value(en);
    auto ve = std::make_shared<vylua::Table>();
    const auto car = [this] { if (!ctx_.inVehicle || !Valid(ctx_.veh)) throw vylua::Error("you are not in a vehicle"); return ctx_.veh; };
    put(ve, "speed", [car](I&, List&, List& o) { o.push_back(Value(A::GET_ENTITY_SPEED(car()) * 3.6f)); });
    put(ve, "repair", [this, car](I&, List&, List&) { car(); Activate("veh.repair"); });
    put(ve, "spawn", [this, need](I&, List& a, List& o) { need(); o.push_back(Value(ScCommand("spawnveh " + I::Txt(a, 0, "vehicle.spawn")))); });
    put(ve, "push", [car](I&, List& a, List&) {
        const Ref v = car();
        const float f = static_cast<float>(std::clamp(I::Num(a, 0, "vehicle.push"), -150.0, 150.0)), u = static_cast<float>(std::clamp(I::Num(a, 1, "vehicle.push", 0), -100.0, 100.0));
        const Vec3 w = A::GET_ENTITY_FORWARD_VECTOR(v), n = A::VI_GET_ENTITY_BONE_POSITION_PACKED(v, 0);
        A::SET_ENTITY_VELOCITY(v, V(n.x + w.x * f, n.y + w.y * f, n.z + w.z * f + u));
    });
    in.globals[in.Id("vehicle")] = Value(ve);
    auto wo = std::make_shared<vylua::Table>();
    put(wo, "explode", [need](I& i, List& a, List&) { need(); i.Pay(500, 0); std::size_t k = 0; const Vec3 p = ScPos(a, &k, "world.explode"); const int kind = static_cast<int>(I::Num(a, k, "world.explode", 0)); if (kind < 0 || kind > 67) throw vylua::Error("world.explode: the kind goes from 0 to 67"); A::ADD_EXPLOSION_WITH_USER_VFX(p, kind, 0, static_cast<float>(std::clamp(I::Num(a, k + 1, "world.explode", 1), 0.0, 10.0)), true, false, 0.3f); });
    put(wo, "hour", [](I&, List&, List& o) { o = {Value(static_cast<int>(A::GET_CLOCK_HOURS())), Value(static_cast<int>(A::GET_CLOCK_MINUTES()))}; });
    put(wo, "street", [this](I&, List&, List& o) { o = {Value(stNext_[0]), Value(stNext_[1])}; });
    in.globals[in.Id("world")] = Value(wo);
    in.Give("native", [this, need](I& i, List& a, List& o) {
        need();
        i.Pay(10, 0);
        const std::string name = I::Txt(a, 0, "native"), back = Lower(I::Txt(a, 1, "native"));
        if (!exists_(name.c_str())) throw vylua::Error("the game has no function called " + name);
        std::vector<std::uint64_t> c;
        for (std::size_t k = 2; k < a.size(); ++k) {
            const Value& v = a[k];
            switch (v.t) {
            case Value::Bool: c.push_back(v.b ? 1 : 0); break;
            case Value::Int: c.push_back(static_cast<std::uint64_t>(v.i)); break;
            case Value::Num: c.push_back(ScBits(static_cast<float>(v.n))); break;
            case Value::Str: c.push_back(reinterpret_cast<std::uint64_t>(v.s->c_str())); break;
            case Value::Tab:
                if (v.tab->Get("lo").t == Value::Int) { const Ref r = ScRef(a, k, "native"); c.push_back(r.lo), c.push_back(r.hi); }
                else { std::size_t n = k; const Vec3 p = ScPos(a, &n, "native"); c.push_back(ScBits(p.x) | ScBits(p.y) << 32), c.push_back(ScBits(p.z)); }
                break;
            default: throw vylua::Error("native: place " + std::to_string(k + 1) + " is " + v.Name());
            }
        }
        if (c.size() > 24) throw vylua::Error("native: too many values");
        const shvi_api* api = shvi::api();
        api->native_init(shvi::sdk::EngineHash(name.c_str()));
        for (const std::uint64_t x : c) api->native_push64(x);
        const std::uint64_t* r = api->native_call();
        if (back == "none" || !r) return;
        if (back == "int") o.push_back(Value(static_cast<std::int64_t>(static_cast<std::int32_t>(r[0]))));
        else if (back == "bool") o.push_back(Value((r[0] & 0xFF) != 0));
        else if (back == "float") o.push_back(Value(ScFloat(r[0])));
        else if (back == "vec") o.push_back(ScVec(V(ScFloat(r[0]), ScFloat(r[0] >> 32), ScFloat(r[1]))));
        else if (back == "entity") o.push_back(ScEnt(Ref{r[0], r[1]}));
        else throw vylua::Error("native: what comes back is none, int, bool, float, vec or entity");
    });
}
void ScStart(const std::shared_ptr<Script>& s) {
    std::ifstream f(ScDir() + s->file, std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (src.size() > 1000000) { s->err = "the file is too big", s->on = false; return; }
    std::ifstream k(ScDir() + "_saved\\" + s->file + ".txt");
    for (std::string l; std::getline(k, l);) if (const std::size_t t = l.find('\t'); t != std::string::npos) s->kept[l.substr(0, t)] = l.substr(t + 1);
    ScLib(*s);
    try { s->in.steps = 100000000; const vylua::Value fn = s->in.Load(src); if (ScCall(*s, fn, {}, 400000)) for (const auto& r : s->rows) if (r->call && s->on) ScChanged(*s, *r, false); Log("trainer: script " + s->file + ": " + std::to_string(s->rows.size()) + " rows"); }
    catch (const std::exception& e) { ScFail(*s, e.what()); }
}
void ScChanged(Script& s, ScRow& r, bool keep = true) {
    if (keep && r.kind >= 1 && r.kind <= 3) {
        char b[40];
        if (r.kind == 2 && !r.whole) std::snprintf(b, sizeof(b), "%g", static_cast<double>(r.f)); else std::snprintf(b, sizeof(b), "%d", r.i);
        s.kept["row " + ScLine(r.label)] = r.kind == 1 ? (r.on ? "1" : "0") : r.kind == 3 ? r.opts[static_cast<std::size_t>(r.i)] : b;
        s.dirty = true;
    }
    vylua::List a;
    if (r.kind == 1) a = {vylua::Value(r.on)}; else if (r.kind == 2) a = {r.whole ? vylua::Value(r.i) : vylua::Value(r.f)}; else if (r.kind == 3) a = {vylua::Value(r.i + 1), vylua::Value(r.opts[static_cast<std::size_t>(r.i)])};
    ScCall(s, r.fn, std::move(a));
}
void ScFirst() {
    std::error_code ec;
    const std::string d = ScDir();
    std::filesystem::create_directories(d, ec);
    std::ofstream(d + "HOW TO WRITE SCRIPTS.txt") << kScGuide;
    std::string had;
    { std::ifstream in(d + "_examples.txt"); std::getline(in, had); }
    if (had == "2") return;
    for (const auto& [f, text] : {std::pair{"example.lua", kScExample}, std::pair{"example menu.lua", kScMenuExample}})
        if (!std::filesystem::exists(d + f, ec)) { std::ofstream(d + f) << text; scOff_.push_back(f); }
    ScOffWrite();
    std::ofstream(d + "_examples.txt") << "2";
}
void ScLook() {
    std::error_code ec;
    if (!scStart_) { scStart_ = true; { std::ifstream in(ScDir() + "_off.txt"); for (std::string l; std::getline(in, l);) if (!l.empty()) scOff_.push_back(l); } ScFirst(); }
    std::vector<std::shared_ptr<Script>> next;
    bool changed = false;
    for (std::filesystem::directory_iterator it(ScDir(), ec), end; !ec && it != end && next.size() < 100; it.increment(ec)) {
        if (Lower(it->path().extension().string()) != ".lua") continue;
        std::error_code e2;
        const std::string file = it->path().filename().string();
        const auto time = it->last_write_time(e2);
        const auto old = std::find_if(scripts_.begin(), scripts_.end(), [&](const auto& s) { return s->file == file; });
        if (old != scripts_.end() && (*old)->time == time) { next.push_back(*old); continue; }
        if (old != scripts_.end() && (*old)->dirty) ScKeep(**old);
        auto s = std::make_shared<Script>();
        s->file = file, s->name = file.substr(0, file.size() - 4), s->time = time;
        s->on = std::find(scOff_.begin(), scOff_.end(), file) == scOff_.end();
        next.push_back(s), changed = true;
        if (s->on) ScStart(s);
    }
    changed |= next.size() != scripts_.size();
    std::sort(next.begin(), next.end(), [](const auto& a, const auto& b) { return Lower(a->file) < Lower(b->file); });
    scripts_ = std::move(next);
    if (changed) MenuNow();
}
void ScriptTick() {
    const std::uint64_t now = GetTickCount64();
    if (!Valid(ctx_.ped)) return;
    if (now >= scLook_) scLook_ = now + 2000, ScLook();
    const double t = AvNow();
    for (std::size_t n = 0; n < scripts_.size(); ++n) {
        const std::shared_ptr<Script> s = scripts_[n];
        if (!s->on) continue;
        for (ScJob& j : s->add) s->jobs.push_back(std::move(j));
        s->add.clear();
        for (std::size_t i = 0; i < s->jobs.size(); ++i) {
            ScJob& j = s->jobs[i];
            if (j.dead || t < j.next) continue;
            j.next = t + j.every;
            if (j.once) j.dead = true;
            if (!ScCall(*s, vylua::Value(j.fn), {}, 60000)) { if (!s->on || s->jobs.empty()) break; s->jobs[i].dead = true; }
        }
        s->jobs.erase(std::remove_if(s->jobs.begin(), s->jobs.end(), [](const ScJob& j) { return j.dead; }), s->jobs.end());
    }
    if (now >= scSave_) { scSave_ = now + 2000; for (const auto& s : scripts_) if (s->dirty) ScKeep(*s); }
}
void ScSwitch(const std::string& file, bool on) {
    scOff_.erase(std::remove(scOff_.begin(), scOff_.end(), file), scOff_.end());
    if (!on) scOff_.push_back(file);
    ScOffWrite();
    for (auto& s : scripts_) if (s->file == file) { if (s->dirty) ScKeep(*s); s->time = {}; }
    scLook_ = 0;
}
using ScPages = std::vector<shvi::ui::Page*>;
std::vector<std::pair<shvi::ui::Page*, std::function<void(shvi::ui::Page&)>>> scHere_;
void ScAgain(shvi::ui::Page* p) { if (p) for (const auto& [at, add] : scHere_) if (at == p) add(*p); }
shvi::ui::Page* ScFind(shvi::ui::Menu& menu, const std::string& path) {
    const auto trim = [](std::string t) { while (!t.empty() && t.back() == ' ') t.pop_back(); return t.substr(std::min(t.find_first_not_of(' '), t.size())); };
    shvi::ui::Page* at = nullptr;
    std::size_t from = 0;
    for (;;) {
        const std::size_t to = path.find('>', from);
        const std::string want = Lower(trim(path.substr(from, to == std::string::npos ? to : to - from)));
        shvi::ui::Page* next = nullptr;
        if (!at) {
            if (want == "home") next = &menu.Root();
            else for (const RootEntry& e : rootEntries_) if (Lower(e.title) == want) { next = e.page; break; }
        } else if (at == &menu.Root()) return nullptr;
        else for (const shvi::ui::Item& it : at->Items()) if (it.kind == shvi::ui::Item::Submenu && it.page && Lower(it.label) == want) { next = it.page; break; }
        if (!next || to == std::string::npos) return next;
        at = next, from = to + 1;
    }
}
void ScRowAdd(shvi::ui::Page& p, const std::shared_ptr<Script>& s, const std::shared_ptr<ScRow>& r, const ScPages& pg) {
    const auto go = [this, s, r] { ScChanged(*s, *r); };
    switch (r->kind) {
    case 0: p.Button(r->label, go); break;
    case 1: p.Toggle(r->label, &r->on, go); break;
    case 2: if (r->whole) p.Int(r->label, &r->i, static_cast<int>(r->mn), static_cast<int>(r->mx), std::max(1, static_cast<int>(r->st)), go); else p.Float(r->label, &r->f, r->mn, r->mx, r->st, 2, go); break;
    case 3: p.Choice(r->label, &r->i, r->opts, go); break;
    case 4: p.Button(r->label, [] {}).Dim(true); break;
    case 5: p.Section(r->label); break;
    case 6: if (pg[static_cast<std::size_t>(r->to)]) p.Submenu(r->label, *pg[static_cast<std::size_t>(r->to)]); break;
    }
    if (!r->hint.empty() && r->kind != 5) p.Hint(r->hint);
}
struct ScBuilt { std::shared_ptr<Script> s; ScPages pg; };
std::vector<ScBuilt> scBuilt_;
void ScPlace(shvi::ui::Menu& menu) {
    scHere_.clear();
    const auto put = [this](shvi::ui::Page* p, std::function<void(shvi::ui::Page&)> add) { scHere_.push_back({p, std::move(add)}); };
    const auto none = [this](Script& s, const std::string& path) {
        const std::string e = "the menu has no page called " + path;
        if (s.err != e) s.err = e, Log("trainer: script " + s.file + ": " + e), WswSay("SCRIPT " + SvUp(s.name) + ": " + e, 7000);
    };
    std::vector<std::pair<shvi::ui::Page*, std::size_t>> now;
    for (const ScBuilt& b : scBuilt_) {
        for (const auto& path : b.s->places) {
            if (shvi::ui::Page* p = ScFind(menu, path)) put(p, [b](shvi::ui::Page& to) { to.Submenu(b.s->name, *b.pg[0]).Hint("From the script " + b.s->file); });
            else none(*b.s, path);
        }
        for (std::size_t i = 1; i < b.s->pages.size(); ++i) {
            if (b.s->into[i].empty()) continue;
            shvi::ui::Page* p = ScFind(menu, b.s->into[i]);
            if (!p) { none(*b.s, b.s->into[i]); continue; }
            put(p, [this, b, i](shvi::ui::Page& to) { for (const auto& r : b.s->rows) if (r->page == static_cast<int>(i)) ScRowAdd(to, b.s, r, b.pg); });
        }
    }
    std::vector<shvi::ui::Page*> done;
    for (const auto& [p, add] : scHere_) { (void)add; if (p != &menu.Root() && std::find(done.begin(), done.end(), p) == done.end()) done.push_back(p); }
    for (shvi::ui::Page* p : done) ScAgain(p);
    if (done.size() || !scHere_.empty()) RebuildRoot(menu);
}
void ScPage(shvi::ui::Menu& menu, shvi::ui::Page& to) {
    scBuilt_.clear();
    to.Section("Scripts");
    for (const auto& s : scripts_) {
        ScPages pg;
        for (std::size_t i = 0; i < s->pages.size(); ++i) {
            pg.push_back(s->into[i].empty() ? &menu.AddPage(i ? s->pages[i] : s->name) : nullptr);
            if (pg.back()) pg.back()->live = true;
        }
        auto sw = std::make_shared<bool>(s->on);
        const std::string file = s->file;
        shvi::ui::Page& own = menu.AddPage(s->name);
        to.Submenu(s->name, own).Tag(s->on ? s->err.empty() ? "ON" : "ERROR" : "OFF", s->on && s->err.empty() ? kTagCount : s->on ? kTagBlocked : kTagNa).Hint(s->err.empty() ? file + " in the scripts folder" : s->err);
        own.Toggle("Script switched on", sw.get(), [this, sw, file] { ScSwitch(file, *sw); }).Hint(s->err.empty() ? file + " in the scripts folder" : s->err);
        if (!s->err.empty()) own.Button("Last error: " + s->err, [] {}).Dim(true);
        if (!s->on) continue;
        for (const auto& r : s->rows) if (shvi::ui::Page* p = pg[static_cast<std::size_t>(r->page)]) { ScRowAdd(*p, s, r, pg); if (!r->page) ScRowAdd(own, s, r, pg); }
        scBuilt_.push_back({s, std::move(pg)});
    }
    to.Button("Open the scripts folder", [] { std::thread([] { const std::wstring d = vyaddons::Home() + L"\\scripts"; ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }).detach(); })
        .Hint("Put .lua files in here. HOW TO WRITE SCRIPTS.txt explains them, the examples are there to start from");
    to.Button("Read all scripts again", [this] { for (auto& s : scripts_) { if (s->dirty) ScKeep(*s); s->time = {}; } scLook_ = 0; WswSay("SCRIPTS READ AGAIN", 2000); }).Hint("Not needed after saving a file: a changed script is read again by itself");
}
static constexpr const char* kScMenuExample = R"LUA(-- An example of a menu of your own on the home page, and of rows inside pages VYNE already has.
-- Switch it on in Misc > Addons > Scripts.

name("My menu")
place("Home")                          -- a page of its own on the home page

section("Fun")
button("Launch my car", function()
    if player.inVehicle() then vehicle.push(10, 25) else notify("Get in a car first") end
end)
page("More")                           -- a page inside it
button("Say hello", function() notify("Hello!") end)
page()

into("Vehicle > Driving")              -- from here on the rows go to that page of VYNE
section("From my script")
local up = slider("Jump height", 5, 40, 15)
button("Jump", function() vehicle.push(0, up()) end)

into("Home")                           -- straight on the home page
button("Heal me", function() run("player.heal") end)
into()                                 -- back to your own page
)LUA";
static constexpr const char* kScExample = R"LUA(-- An example. Switch it on in Misc > Addons > Scripts, then change it as you like:
-- the menu reads the file again as soon as you save it.

name("Example script")

section("Me")

button("Where am I?", function()
    local p = player.pos()
    notify(string.format("You are at %.0f, %.0f, %.0f", p.x, p.y, p.z), 4)
end, "Shows your place on the map")

button("Heal me", function()
    run("player.heal")
    notify("Healed")
end)

local home = nil
button("Remember this place", function()
    local p = player.pos()
    save("x", p.x) save("y", p.y) save("z", p.z)
    notify("Kept, also for next time")
end)
button("Go back to it", function()
    local x = load("x")
    if x == nil then notify("No place kept yet") return end
    player.teleport(x, load("y"), load("z"))
end)

section("Driving")

local power = slider("Boost power", 5, 60, 20, 5)
local boost = toggle("Boost while B is held", false)

onTick(function()
    if boost() and player.inVehicle() and keyDown("B") then
        vehicle.push(power() * 0.02)
    end
end)

page("Quick cars")
for i, car in ipairs({"Vitello", "Banshee", "Comet S2"}) do
    button("Spawn " .. car, function() vehicle.spawn(car) end)
end
page()
)LUA";
static constexpr const char* kScGuide = R"TXT(SCRIPTS FOR VYNE

Put a text file that ends in .lua in this folder. It shows up in Misc > Addons > Scripts.
Save the file and the menu reads it again by itself, also while the game runs.
The language is written like Lua. It is VYNE's own small reader: no require, io, os, coroutines or metatables,
and string.find looks for plain text.

A script that fails is reported with its line number. After three failures it is switched off.

ROWS
  name("My script")                                     the name in the menu
  place("Home")                                         put your page on the home page of the menu
  place("Vehicle")  place("Vehicle > Driving")          or on any other page; more than once is fine
  into("Vehicle > Driving")                             rows after this go straight onto that page of VYNE,
                                                        into("Home") onto the home page, into() back to your own.
                                                        Write the names as the menu shows them, > between them
  section("Heading")
  text("Just a line")
  button("Label", function() ... end, "hint")
  local on  = toggle("Label", false, function(on) ... end, "hint")          on()  tells you what it is now
  local n   = slider("Label", least, most, start, step, function(v) end)    n()   the number now
  local c   = choice("Label", {"A", "B"}, 1, function(nr, text) end)        c()   the number, then the text
  page("Name")  rows after this go on a page of their own     page()  back to the first page
  Switches, sliders and choices are kept for the next start.

TIME AND KEYS
  onTick(function() ... end)              every picture
  every(5, function() ... end)            every 5 seconds
  after(2, function() ... end)            once, in 2 seconds
  clock()                                 seconds, for measuring
  keyDown("B")  keyPressed("F9")          also "space", "shift", "ctrl", "up", "mouse1", "insert" ...

YOU
  player.pos()                 a place: p.x p.y p.z
  player.teleport(x, y, z)     or player.teleport(p)
  player.heading()  player.heading(90)
  player.health()   player.health(200)
  player.inVehicle()  player.shooting()  player.aimPos()
  player.ped()  player.vehicle()          for entity... and native()

VEHICLES AND PEOPLE
  vehicle.speed()                         km/h
  vehicle.repair()  vehicle.spawn("Banshee")
  vehicle.push(forward, up)               metres a second on top of what it does now
  entity.nearby("people", 30)             a list; also "vehicles"
  entity.pos(e)  entity.health(e)  entity.speed(e)  entity.exists(e)
  entity.velocity(e)  entity.velocity(e, vec(0, 0, 10))
  vec(x, y, z)  dist(p, q)

WORLD AND THE MENU
  world.explode(p, kind, size)  world.hour()  world.street()
  notify("text", seconds)  print("to shvi.log")
  command("fuel")                         anything you can type in the quick bar (F5)
  run("veh.repair")                       a feature of the menu by its id
  set("player.god", true)  get("player.god")
  save("key", value)  load("key", other)  keeps numbers, texts, true and false

ANY FUNCTION OF THE GAME
  native("NAME", "what comes back", ...)
  What comes back: none, int, bool, float, vec, entity.
  Write 1.0 for a number with decimals and 1 for a whole one: the game takes them differently.
  Example: local hurt = native("IS_ENTITY_DEAD", "bool", player.ped())
  A wrong value here can close the game. That is the one part of a script VYNE cannot catch.
)TXT";
