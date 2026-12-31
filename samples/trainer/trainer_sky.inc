struct SkyRow { const char* id; const char* label; int own, max, step; const char* hint; };
static const SkyRow* SkyRows(int part, int& n) {
    static const SkyRow rain[] = {
        {"sky.rain", "Rain", -5, 100, 5, "0 = no rain at all, 100 = pouring, in any weather"},
        {"sky.hail", "Hail", -5, 100, 5, "Falling ice, in any weather"},
        {"sky.wet", "Wet ground", -5, 100, 5, "0 = dry, 100 = soaked"},
        {"sky.puddle", "Puddles", -5, 100, 5, "0 = none, 100 = everywhere"},
        {"sky.thunder", "Thunder", -5, 100, 5, "How often it thunders"},
        {"sky.lightning", "Lightning", -5, 100, 5, "How often lightning strikes"},
    };
    static const SkyRow fog[] = {
        {"sky.fog", "Fog", -5, 100, 5, "0 = clear, 40 = foggy, 75 = very thick, 100 = you see almost nothing"},
        {"sky.fogheight", "Fog height", 0, 1500, 25, "How far up the fog reaches, in metres"},
        {"sky.mist", "Ground mist", -5, 100, 5, "Low mist that lies on the ground"},
        {"sky.seafog", "Sea fog", -5, 100, 5, "The low bank of fog that comes in from the sea"},
    };
    static const SkyRow clouds[] = {
        {"sky.cirrus", "High thin clouds", -5, 100, 5, "The thin clouds high up"},
        {"sky.cloudshadow", "Cloud shadows", -5, 100, 5, "How dark the shadows of the clouds are"},
    };
    static const SkyRow wind[] = {
        {"sky.wind", "Wind speed", -5, 200, 5, "In km/h. 120 and more is a hurricane"},
        {"sky.gust", "Wind gusts", -5, 200, 5, "In km/h"},
        {"sky.temp", "Temperature", -15, 50, 1, "In degrees Celsius"},
        {"sky.shimmer", "Heat shimmer", -5, 100, 5, "The air that flickers above hot roads"},
    };
    switch (part) {
        case 0: n = static_cast<int>(std::size(rain)); return rain;
        case 1: n = static_cast<int>(std::size(fog)); return fog;
        case 2: n = static_cast<int>(std::size(clouds)); return clouds;
        default: n = static_cast<int>(std::size(wind)); return wind;
    }
}
struct SkyMult { const char* id; const char* label; float max, step; const char* hint; };
static const SkyMult* SkyMults(int& n) {
    static const SkyMult t[] = {
        {"sky.haze", "Haze", 10, 0.25f, "How hazy the air is far away"},
        {"sky.cloudthick", "Cloud thickness", 5, 0.1f, "How deep the clouds are"},
        {"sky.cloudspeed", "Cloud speed", 50, 0.5f, "How fast the clouds move"},
        {"sky.drops", "Size of the drops", 5, 0.1f, "Rain and hail"},
        {"sky.sun", "Sunlight", 5, 0.1f, "How bright the sun shines"},
        {"sky.moon", "Moonlight", 20, 0.5f, "How bright the moon shines"},
        {"sky.moonsize", "Moon size", 20, 0.5f, "How big the moon is"},
        {"sky.stars", "Stars", 20, 0.5f, "How bright the stars are"},
    };
    n = static_cast<int>(std::size(t));
    return t;
}
static const SkyRow* SkyRowOf(const std::string& id) {
    for (int p = 0; p < 4; ++p) { int n = 0; const SkyRow* r = SkyRows(p, n); for (int i = 0; i < n; ++i) if (id == r[i].id) return &r[i]; }
    return nullptr;
}
static const char* SkyHint(const std::string& id) {
    if (id.rfind("sky.", 0) != 0) return nullptr;
    if (const SkyRow* r = SkyRowOf(id)) return r->hint;
    int n = 0; const SkyMult* m = SkyMults(n);
    for (int i = 0; i < n; ++i) if (id == m[i].id) return m[i].hint;
    return nullptr;
}
static const char* SkyHead(const std::string& id) {
    static const char* const t[][2] = {{"weather.type", "Weather"}, {"sky.rain", "Rain and storm"}, {"sky.fog", "Fog"}, {"sky.cirrus", "Clouds and sky"},
                                       {"sky.wind", "Wind and heat"}, {"mny.seastate", "Sea"}, {"mny.winddir", "Wind direction"},
                                       {"sky.wsea", "Water colours"}, {"sky.csky", "Sky and sun colours"}};
    for (const auto& h : t) if (id == h[0]) return h[1];
    return nullptr;
}
void SkyInts(int part) {
    int n = 0;
    const SkyRow* r = SkyRows(part, n);
    for (int i = 0; i < n; ++i) Int(Category::Weather, r[i].id, r[i].label, {}, r[i].own, r[i].own, r[i].max, r[i].step, [this](Ctx&, Feature&) { SkyAsk(); });
}
void SkyFloats(std::initializer_list<const char*> ids) {
    int n = 0;
    const SkyMult* m = SkyMults(n);
    for (const char* id : ids) for (int i = 0; i < n; ++i)
        if (!std::strcmp(id, m[i].id)) Float(Category::Weather, m[i].id, m[i].label, {}, 1.0f, 0.0f, m[i].max, m[i].step, [this](Ctx&, Feature&) { SkyAsk(); });
}
void SkyAsk() {
    if (skyhook::ready.load()) return;
    flash_ = "WEATHER SLIDERS: NOT POSSIBLE ON THIS BUILD (see shvi.log)", flashUntil_ = GetTickCount64() + 3500;
}
std::uint32_t skyGame_ = 0;
std::uint64_t skyHoldFrom_ = 0;
void SkySet(std::uint32_t h, int seconds) {
    if (!h) return;
    if (!skyGame_) skyGame_ = A::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (seconds > 0) {
        A::SET_WEATHER_TYPE(h, true, true, true, static_cast<float>(seconds), false, false);
        skyHoldFrom_ = GetTickCount64() + static_cast<std::uint64_t>(seconds) * 1000 + 500;
        return;
    }
    skyHoldFrom_ = 0;
    A::CLEAR_OVERRIDE_WEATHER();
    RawNative("SET_WEATHER_TYPE", {h, 1, 1, 0, 0, 2, 1});
}
void SkyGive() {
    A::CLEAR_OVERRIDE_WEATHER();
    A::CLEAR_WEATHER_TYPE_PERSIST();
    if (skyGame_) A::SET_WEATHER_TYPE(skyGame_, true, false, false, 0.0f, false, false);
    skyGame_ = 0, skyHoldFrom_ = 0;
}
void SkyWeatherRows() {
    using C = Category;
    Int(C::Weather, "sky.blend", "Weather change takes (seconds)", {}, 0, 0, 120, 5, [](Ctx&, Feature&) {});
    Toggle(C::Weather, "sky.freeze", "Stop the weather from changing", {"_SET_WEATHER_TYPE_FROZEN"}, Hold::None, [](Ctx&, Feature& f) { A::_SET_WEATHER_TYPE_FROZEN(f.on); });
    Action(C::Weather, "sky.normal", "All weather back to the game's own", {"CLEAR_OVERRIDE_WEATHER", "CLEAR_WEATHER_TYPE_PERSIST"}, [this](Ctx& c, Feature&) {
        for (Feature& f : features_) {
            if (f.id.rfind("sky.", 0) != 0) continue;
            if (f.kind == Kind::Int) f.i = f.imin;
            if (f.kind == Kind::Float) f.f = 1.0f;
        }
        if (Feature* f = Find("sky.cloudheight")) f->i = 0;
        W8SkyNormal();
        for (const char* id : {"weather.hold", "sky.freeze"}) if (Feature* f = Find(id); f && f->on) { f->on = false; if (f->run) f->run(c, *f); }
        if (Feature* f = Find("mny.weatherint")) f->f = 1.0f, mny::WeatherIntensity(1.0f);
        if (Feature* f = Find("mny.seastate")) f->i = -1, mny::SeaState(-1);
        mny::WindDirection(0, false);
        A::SET_WIND_SPEED(-1.0f);
        SkyGive();
        flash_ = "THE WEATHER IS THE GAME'S OWN AGAIN", flashUntil_ = GetTickCount64() + 2500;
    });
}
void SkyRainRows() {
    using C = Category;
    SkyInts(0);
    SkyFloats({"sky.drops"});
    Action(C::Weather, "sky.flash", "Lightning flash now", {"FORCE_LIGHTNING_FLASH"}, [](Ctx&, Feature&) { A::FORCE_LIGHTNING_FLASH(); });
    Action(C::Weather, "sky.strike", "Lightning strike in front of you", {"_FORCE_LIGHTNING_FLASH_AT_COORDS", "GET_ENTITY_FORWARD_VECTOR"}, [](Ctx& c, Feature&) {
        const Vec3 at = A::GET_ENTITY_COORDS(c.ped, true), to = A::GET_ENTITY_FORWARD_VECTOR(c.ped);
        A::_FORCE_LIGHTNING_FLASH_AT_COORDS(V(at.x + to.x * 40.0f, at.y + to.y * 40.0f, at.z));
    });
}
void SkyMoreRows() {
    using C = Category;
    SkyInts(1);
    SkyFloats({"sky.haze"});
    SkyInts(2);
    Int(C::Weather, "sky.cloudheight", "Cloud height (metres up or down)", {}, 0, -400, 3000, 50, [this](Ctx&, Feature&) { SkyAsk(); });
    SkyFloats({"sky.cloudthick", "sky.cloudspeed", "sky.sun", "sky.moon", "sky.moonsize", "sky.stars"});
    SkyInts(3);
    Find("sky.wind")->run = [this](Ctx&, Feature& f) { SkyAsk(); A::SET_WIND_SPEED(f.i < 0 ? -1.0f : std::min(12.0f, static_cast<float>(f.i) / 3.6f)); };
}
void SkyTick() {
    if (!skyhook::ready.load(std::memory_order_relaxed)) return;
    std::uint64_t w[std::size(skyhook::kVar)] = {};
    bool any = false;
    const auto put = [&](int var, std::uint64_t op, float x) {
        for (std::size_t i = 0; i < std::size(skyhook::kVar); ++i)
            if (skyhook::kVar[i] == var) { std::uint32_t bits; std::memcpy(&bits, &x, 4); w[i] = op << 32 | bits; any = true; return; }
    };
    const auto num = [&](const char* id, float& part) {
        const Feature* f = Find(id);
        if (!f || f->i <= f->imin || f->i < 0) return false;
        part = static_cast<float>(f->i) / 100.0f;
        return true;
    };
    const auto times = [&](const char* id, std::initializer_list<int> vars) {
        const Feature* f = Find(id);
        if (f && std::fabs(f->f - 1.0f) > 0.001f) for (const int v : vars) put(v, skyhook::kTimes, f->f);
    };
    using skyhook::kSet;
    float p = 0;
    if (num("sky.fog", p)) {
        put(486, kSet, p <= 0 ? 0.0f : 0.02f * std::pow(p, 2.5f));
        if (p <= 0) put(489, kSet, 0.0f);
        else put(487, kSet, 0.0f), put(488, skyhook::kLeast, 100.0f);
    }
    if (const Feature* f = Find("sky.fogheight"); f && f->i > 0) put(488, kSet, static_cast<float>(f->i)), put(491, kSet, static_cast<float>(f->i));
    if (num("sky.seafog", p)) put(489, kSet, 0.07f * p * p), put(490, kSet, 0.0f), put(491, skyhook::kLeast, 150.0f);
    if (num("sky.mist", p)) {
        const float up = p > 0 ? 1.0f : 0.0f;
        put(513, kSet, up), put(515, kSet, up), put(523, kSet, up);
        put(514, kSet, 0.26f * p), put(516, kSet, 2.0f * p), put(524, kSet, p);
    }
    times("sky.haze", {398});
    float rain = -1.0f, hail = -1.0f;
    if (num("sky.rain", p)) rain = p;
    if (num("sky.hail", p)) hail = p;
    if (rain == 0 && hail <= 0) put(500, kSet, 0.0f), put(1207, kSet, 1.0f), put(1208, kSet, 1.0f);
    const float falls = std::max(rain, hail);
    if (falls > 0) {
        put(1207, kSet, 0.0f), put(1208, kSet, 0.0f);
        put(1217, kSet, std::min(1.0f, 0.15f + falls));
        put(1218, kSet, falls);
        if (rain > 0) put(500, kSet, std::min(1.0f, 0.2f + rain)), put(501, kSet, 0.5f * rain), put(504, kSet, 0.1f * rain);
    }
    if (hail >= 0) put(1221, kSet, rain > 0 && hail > 0 ? hail / (hail + rain) : hail > 0 ? 1.0f : 0.0f);
    else if (rain > 0) put(1221, kSet, 0.0f);
    times("sky.drops", {1211, 1212});
    if (num("sky.thunder", p)) put(1148, kSet, p);
    if (num("sky.lightning", p)) put(1147, kSet, p);
    if (num("sky.cirrus", p)) put(535, kSet, p), put(536, kSet, p);
    if (num("sky.cloudshadow", p)) put(604, kSet, p), put(605, kSet, p);
    times("sky.cloudspeed", {572, 573, 574});
    times("sky.sun", {4});
    times("sky.moon", {5, 471});
    times("sky.moonsize", {470});
    times("sky.stars", {473, 475, 476, 477});
    if (const Feature* f = Find("sky.wind"); f && f->i >= 0) for (const int v : {1118, 1119, 1120, 1121}) put(v, kSet, static_cast<float>(f->i));
    if (const Feature* f = Find("sky.gust"); f && f->i >= 0) put(1107, kSet, static_cast<float>(f->i) * 0.6f), put(1108, kSet, static_cast<float>(f->i));
    if (const Feature* f = Find("sky.temp"); f && f->i > f->imin) put(1136, kSet, static_cast<float>(f->i));
    if (num("sky.shimmer", p)) put(1200, kSet, p);
    W8Sky(put);
    const Feature* up = Find("sky.cloudheight");
    const Feature* thick = Find("sky.cloudthick");
    const float upBy = up ? static_cast<float>(up->i) : 0.0f, deep = thick ? std::max(0.1f, thick->f) : 1.0f;
    if (upBy != 0 || std::fabs(deep - 1.0f) > 0.001f) any = true;
    for (std::size_t i = 0; i < std::size(skyhook::kVar); ++i) skyhook::want[i].store(w[i], std::memory_order_relaxed);
    skyhook::cloudUp.store(upBy), skyhook::cloudThick.store(std::fabs(deep - 1.0f) > 0.001f ? deep : 1.0f);
    float level[3] = {-1.0f, -1.0f, -1.0f};
    if (num("sky.wet", p)) level[1] = p;
    if (num("sky.puddle", p)) level[2] = p;
    for (int i = 0; i < 3; ++i) { if (level[i] >= 0) any = true; skyhook::level[i].store(level[i]); }
    if (any != skyhook::any.load()) Log(any ? "trainer: weather sliders: on" : "trainer: weather sliders: all on the game's own");
    skyhook::any.store(any, std::memory_order_release);
}
