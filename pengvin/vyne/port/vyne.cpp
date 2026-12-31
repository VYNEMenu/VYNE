// SPDX-License-Identifier: GPL-3.0-or-later
// The ScriptHook VI host VYNE's menu runs on, over PengVIn's mod ABI. It follows
// ../../src/core/core_main.cpp: the same plugin table, the same online guard and the same
// ready gate. What Windows gave it (the window hook, the DLLs, the Direct3D overlay, the hook on
// script_call) PengVIn gives here.
#include <vyne_compat.h>
#include <main.h>
#include <vhshim.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/crossmap.h"
#include "core/denylist.h"
#include "core/engine_call.h"
#include "core/game_profile.h"
#include "core/log.h"
#include "core/overlay_drawlist.h"
#include "shvi/shvi.h"
#include "vyne.h"

extern "C" int shvi_plugin_load(const shvi_api *api);
namespace budget {  // trainer_budget.cpp
void Start();
}

void *g_titleBase = nullptr;
std::uint64_t g_titleSize = 0;

namespace {
constexpr std::uint32_t kBuild = 1794606036;
const pengvin_host_api_t *g_host = nullptr;
char g_coreModule, g_pluginModule;
}  // namespace

const pengvin_host_api_t *vyneHost() {
    return g_host;
}

HMODULE vyneCoreModule() {
    return &g_coreModule;
}

FARPROC vyneXinput(HMODULE, const char *name);

FARPROC vyneExport(HMODULE m, const char *name) {
    if (m != vyneCoreModule())
        return vyneXinput(m, name);
    static const struct {
        const char *name;
        void *fn;
    } exports[] = {
#define EXPORT(f) {#f, reinterpret_cast<void *>(&f)}
        EXPORT(shvi_title_base),
        EXPORT(shvi_want_steady_tick),
        EXPORT(shvi_steady_script),
        EXPORT(shvi_trace_begin),
        EXPORT(shvi_trace_end),
        EXPORT(shvi_weapons_anywhere),
        EXPORT(shvi_weapons_anywhere_events),
        EXPORT(shvi_weapons_anywhere_player),
        EXPORT(shvi_weapons_anywhere_allow_hide),
#undef EXPORT
    };
    for (const auto &e : exports)
        if (name && !std::strcmp(e.name, name))
            return reinterpret_cast<FARPROC>(e.fn);
    return nullptr;
}

namespace {
struct Copy {
    std::uintptr_t at;
    std::vector<std::uint8_t> bytes;
};
std::vector<Copy> g_copies;
}  // namespace

extern "C" const void *vyne_own_code(std::uintptr_t at, std::size_t size) {
    for (const Copy &c : g_copies)
        if (at >= c.at && at - c.at <= c.bytes.size() && size <= c.bytes.size() - (at - c.at))
            return c.bytes.data() + (at - c.at);
    const void *live = reinterpret_cast<const void *>(at);
    if (size < 4096)  // data: only the code has hooks
        return live;
    Copy c{at, std::vector<std::uint8_t>(size)};
    const auto &own = g_host->detours_more;
    if (!own.original_bytes(own.ctx, at, c.bytes.data(), size)) {
        logLine("the title's own code could not be read: scanning it as it is now");
        std::memcpy(c.bytes.data(), live, size);
    }
    g_copies.push_back(std::move(c));
    return g_copies.back().bytes.data();
}

extern "C" void vyne_own_code_done() {
    std::vector<Copy>().swap(g_copies);
}

extern "C" void *shvi_title_base(std::uint64_t *size) {
    if (size)
        *size = g_titleSize;
    return g_titleBase;
}

namespace shvi {
namespace log {
void Init(const std::wstring &) {}
void Write(const char *format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    // PengVIn writes one line a call.
    for (char *line = text; line;) {
        char *end = std::strchr(line, '\n');
        if (end)
            *end = 0;
        if (*line)
            logLine(line);
        line = end ? end + 1 : nullptr;
    }
}
}  // namespace log

void detail::HostNativeThunk(void *id, rage::NativeCallContext *c) {
    nativeInit(reinterpret_cast<std::uint64_t>(id));
    const auto *args = static_cast<const std::uint64_t *>(c->args);
    for (std::uint32_t i = 0; i < c->argCount; ++i)
        nativePush64(args[i]);
    std::memcpy(c->ret, nativeCall(), 4 * sizeof(std::uint64_t));
}

namespace {
struct Core {
    HostInfo host;
    std::unique_ptr<GameProfile> profile;
    std::unique_ptr<Invoker> invoker;
    OnlineGuard guard;
    Crossmap crossmap;
    Denylist denylist;
    ReadyGate ready;
    shvi_keyboard_fn key = nullptr;
    void *keyUser = nullptr;
    shvi_script_fn script = nullptr;
    void *scriptUser = nullptr;
    bool stopped = false;
};
Core *g = nullptr;
alignas(16) std::uint64_t g_zero[4] = {};
// Script waits since the start: a tick in which the script did not run keeps the last frame.
std::uint64_t g_waits = 0;

bool Refused(const char *what) {
    if (vhshim_in_script())
        return false;
    static std::atomic<bool> said{false};
    if (!said.exchange(true))
        SHVI_LOG("%s outside the script refused (it needs the game's script thread)", what);
    return true;
}

void ApiLog(const char *m) {
    SHVI_LOG("%s", m ? m : "(null)");
}
const char *ApiGameName() {
    return g->profile->Name();
}
std::uint32_t ApiGameBuild() {
    return g->profile->Build();
}
int ApiIsBlocked() {
    return g->guard.Latched() ? 1 : 0;
}

void RunScript() {
    PV_TRY {
        g->script(g->scriptUser);
    }
    PV_EXCEPT(1) {
        SHVI_LOG("VYNE's script stopped on a fault; the menu is off until the title restarts");
        overlay::FinishTickDrawList(false);
    }
}

int ApiScriptRegister(void *, shvi_script_fn fn, void *user) {
    if (!fn || g->script)
        return SHVI_E_INVALID_ARG;
    g->script = fn;
    g->scriptUser = user;
    scriptRegister(&g_pluginModule, &RunScript);
    return SHVI_OK;
}
void ApiModuleUnregister(void *) {}
void ApiScriptWait(std::uint32_t ms) {
    ++g_waits;
    scriptWait(ms);
}

struct TraceRec {
    std::uint64_t hash;
    std::uint32_t status;
    std::uint32_t argc;
    std::uint64_t args[6];
    std::uint64_t ret;
};
constexpr int kTraceMax = 256;
TraceRec g_trace[kTraceMax];
int g_traceN = 0;
bool g_traceOn = false;
TraceRec g_traceNow;

void ApiNativeInit(std::uint64_t hash) {
    if (g_traceOn)
        g_traceNow = {}, g_traceNow.hash = hash;
    g->invoker->Begin(hash);
}
void ApiNativePush64(std::uint64_t v) {
    if (g_traceOn) {
        if (g_traceNow.argc < 6)
            g_traceNow.args[g_traceNow.argc] = v;
        ++g_traceNow.argc;
    }
    g->invoker->Push64(v);
}
void Trace(std::uint32_t status, std::uint64_t ret) {
    g_traceNow.status = status, g_traceNow.ret = ret;
    if (g_traceN < kTraceMax)
        g_trace[g_traceN] = g_traceNow;
    ++g_traceN;
}
std::uint64_t *ApiNativeCall() {
    std::memset(g_zero, 0, sizeof g_zero);
    if (Refused("native_call")) {
        if (g_traceOn)
            Trace(4, 0);
        return g_zero;
    }
    const std::size_t faults = g->invoker->FaultCount(), unresolved = g->invoker->UnresolvedCount(),
                      denied = g->invoker->DeniedCount();
    std::uint64_t *r = g->invoker->Call();
    if (g_traceOn)
        Trace(g->invoker->UnresolvedCount() != unresolved ? 1
              : g->invoker->FaultCount() != faults        ? 2
              : g->invoker->DeniedCount() != denied       ? 3
              : g->invoker->LastCallFailed()              ? 5
                                                          : 0,
              r[0]);
    return r;
}
int ApiNativeExists(std::uint64_t hash) {
    if (!g->invoker->HasMapped(hash))
        return 0;
    const NativeTarget t = g->profile->FindTarget(hash);
    return t.thunk != &detail::HostNativeThunk || nativeExists(reinterpret_cast<std::uint64_t>(t.fn)) ? 1 : 0;
}
std::uint64_t *ApiGlobalPtr(std::int32_t index) {
    return g->guard.Latched() ? nullptr : g->profile->GlobalPtr(index);
}
int ApiKeyboardRegister(shvi_keyboard_fn fn, void *user) {
    if (!fn)
        return SHVI_E_INVALID_ARG;
    g->keyUser = user;
    g->key = fn;
    return SHVI_OK;
}
// VYNE's menu has one script and no callbacks of these kinds.
int ApiTickRegister(void *, shvi_tick_fn, void *) {
    return SHVI_E_UNSUPPORTED;
}
int ApiPresent(shvi_present_fn, void *) {
    return SHVI_E_UNSUPPORTED;
}
int ApiWorldGetAll(std::uint32_t kind, shvi_entity_ref *out, int max) {
    if (max < 0 || (max > 0 && !out))
        return SHVI_E_INVALID_ARG;
    if (g->guard.Latched())
        return SHVI_E_BLOCKED;
    if (Refused("world_get_all"))
        return SHVI_E_NOT_READY;
    static_assert(sizeof(shvi_entity_ref) == 2 * sizeof(std::uint64_t));
    return g->profile->WorldGetAll(kind, reinterpret_cast<std::uint64_t *>(out), max);
}
int ApiWorldFind(std::uint32_t kind, const float *at, float radius, std::uint64_t model, shvi_entity_info *out, int max) {
    if (max < 0 || (max > 0 && !out))
        return SHVI_E_INVALID_ARG;
    if (g->guard.Latched())
        return SHVI_E_BLOCKED;
    return Refused("world_find") ? SHVI_E_NOT_READY : g->profile->WorldFind(kind, at, radius, model, out, max);
}
int ApiWorldRef(std::uint32_t kind, const shvi_entity_info *entity, shvi_entity_ref *out) {
    if (!entity || !out)
        return SHVI_E_INVALID_ARG;
    if (g->guard.Latched())
        return SHVI_E_BLOCKED;
    if (Refused("world_ref"))
        return SHVI_E_NOT_READY;
    return g->profile->WorldRef(kind, *entity, reinterpret_cast<std::uint64_t *>(out)) ? 1 : 0;
}
void *ApiEntityPtr(const shvi_entity_ref *ref) {
    if (!ref || g->guard.Latched() || Refused("entity_ptr"))
        return nullptr;
    return g->profile->EntityPtr(reinterpret_cast<const std::uint64_t *>(ref));
}
void *ApiStaticPtr(std::uint32_t program, std::uint32_t module, std::uint32_t field) {
    if (g->guard.Latched() || Refused("static_ptr"))
        return nullptr;
    return g->profile->StaticPtr(program, module, field);
}
int ApiScriptFunctionCall(std::uint32_t program, std::uint32_t offset, const std::uint64_t *args, std::uint32_t argc,
                          std::uint64_t *ret, std::uint32_t retc) {
    if (g->guard.Latched())
        return SHVI_E_BLOCKED;
    if ((argc && !args) || (retc && !ret) || argc > 64 || retc > 64)
        return SHVI_E_INVALID_ARG;
    if (Refused("script_function_call"))
        return SHVI_E_NOT_READY;
    return g->profile->CallScriptFunction(program, offset, args, argc, ret, retc);
}
int ApiScriptObjectPin(std::uint64_t object, std::uint64_t *pin) {
    if (g->guard.Latched())
        return SHVI_E_BLOCKED;
    if (!object || !pin)
        return SHVI_E_INVALID_ARG;
    return Refused("script_object_pin") ? SHVI_E_NOT_READY : g->profile->PinScriptObject(object, pin);
}
int ApiScriptObjectUnpin(std::uint64_t pin) {
    if (!pin)
        return SHVI_E_INVALID_ARG;
    return Refused("script_object_unpin") ? SHVI_E_NOT_READY : g->profile->UnpinScriptObject(pin);
}

// A function added at the end of VYNE's API would be null here: give it one, then name it below.
static_assert(sizeof(shvi_api) == offsetof(shvi_api, world_ref) + sizeof(void *));
const shvi_api g_api = {
    sizeof(shvi_api),      SHVI_ABI_MAJOR,     SHVI_ABI_MINOR,       ApiLog,
    ApiGameName,           ApiGameBuild,       ApiIsBlocked,         ApiScriptRegister,
    ApiModuleUnregister,   ApiScriptWait,      ApiNativeInit,        ApiNativePush64,
    ApiNativeCall,         ApiGlobalPtr,       ApiKeyboardRegister,  ApiTickRegister,
    ApiWorldGetAll,        ApiEntityPtr,       ApiStaticPtr,         ApiPresent,
    ApiPresent,            ApiNativeExists,    ApiScriptFunctionCall, ApiScriptObjectPin,
    ApiScriptObjectUnpin,  ApiWorldFind,       ApiWorldRef,
};

std::wstring Wide(const char *s) {
    const int n = int(std::strlen(s));
    std::wstring w(std::size_t(n), L'\0');
    const int got = n ? vhshim_utf8_to_wide(s, n, w.data(), n) : 0;
    w.resize(got > 0 ? std::size_t(got) : 0);
    return w;
}

int Load(void *) {
    auto core = std::make_unique<Core>();
    HostInfo &host = core->host;
    host.exe = g_titleBase;
    host.imageSize = g_titleSize;
    host.exeName = L"game_scarlett_master.exe";
    host.dataDir = Wide(vhshim_data_dir());
    for (auto &p : CreateGta6Profiles())
        if (!core->profile && p->Matches(host))
            core->profile = std::move(p);
    auto exe = pe::Module::FromLoaded(host.exe);
    if (!core->profile || !exe) {
        logLine("the title's image could not be read; VYNE stays off");
        return 0;
    }
    std::string scan;
    const ResolveResult rr = core->profile->Resolve(host, *exe, &scan);
    vyne_own_code_done();
    for (std::size_t at = 0; at < scan.size();) {
        const std::size_t end = std::min(scan.find('\n', at), scan.size());
        logLine(scan.substr(at, end - at).c_str());
        at = end + 1;
    }
    if (rr != ResolveResult::Ok) {
        logLine("signatures VYNE needs are missing; VYNE stays off");
        return 0;
    }
    GameProfile *profile = core->profile.get();
    core->invoker = std::make_unique<Invoker>([profile](std::uint64_t h) { return profile->FindTarget(h); },
                                              profile->VectorFixup());
    Core *raw = core.get();
    core->invoker->SetGate([raw] { return raw->guard.Allowed(); });
    core->invoker->SetMainLock([profile] { return profile->MainLockDepth(); },
                               [profile](int depth) { return profile->ReleaseMainLock(depth); });
    std::size_t bad = 0;
    if (core->denylist.LoadFile(host.dataDir + L"/denylist.txt", &bad)) {
        core->invoker->SetDenylist(&core->denylist);
        SHVI_LOG("denylist: %zu natives denied (%zu bad lines)", core->denylist.size(), bad);
    }
    if (!profile->InstallTick(+[] {})) {
        logLine("the game mode could not be read; VYNE stays off");
        return 0;
    }
    g = core.release();
    if (const int rc = shvi_plugin_load(&g_api); rc != SHVI_OK) {
        SHVI_LOG("VYNE's menu refused to load (%d)", rc);
        vyStop();
        return 0;
    }
    // On Windows it starts with the library, before any check.
    budget::Start();
    vyne_world_start();
    SHVI_LOG("ready: the menu starts after %d offline ticks", OnlineGuard::kArmTicks);
    return 1;
}

void Unload(void *) {
    if (g)
        g->profile->RemoveTick();
    vyne_world_stop();
    vyStop(true);
}
}  // namespace
}  // namespace shvi

extern "C" void shvi_trace_begin(const char *label) {
    shvi::g_traceN = 0;
    shvi::g_traceOn = true;
    SHVI_LOG("trace: %s", label ? label : "(feature)");
}
extern "C" int shvi_trace_end(void *out, int max) {
    using namespace shvi;
    g_traceOn = false;
    const int n = g_traceN < kTraceMax ? g_traceN : kTraceMax;
    if (out && max > 0)
        std::memcpy(out, g_trace, sizeof(TraceRec) * std::size_t(n < max ? n : max));
    return g_traceN;
}

// Whether VYNE's script may run in this tick. An online or changing session stops it for good.
static std::uint64_t g_waitsBefore = 0;
// How deep this thread held the title's main lock when the tick began: a native that faulted may
// have left it held, and the title would then stop.
static int g_lockBefore = 0;
// Online: again in each frame until no thread is left inside code VYNE changed.
static bool StopOnline() {
    vyne_world_stop();
    if (!vyStop())
        return false;
    SHVI_LOG("online: VYNE's hooks are off and its code patches are done with, until a restart");
    return true;
}
extern "C" bool vyne_tick_begin(bool player, bool extra) {
    using namespace shvi;
    static bool undone = false;
    if (g && g->stopped && !undone && !extra)
        undone = StopOnline();
    if (!g || g->stopped)
        return false;
    if (!extra) {
        g->guard.Report(g->profile->QueryMode(*g->invoker));
        if (g->guard.Latched()) {
            g->stopped = true;
            scriptUnregister(&g_pluginModule);
            overlay::FinishTickDrawList(false);
            shvi_weapons_anywhere(0, nullptr, 0);
            SHVI_LOG("online: VYNE stops");
            undone = StopOnline();
            return false;
        }
        const bool open = g->ready.Update(g->profile->GameReady(), g->guard.Allowed()) && player;
        if (g->ready.Changed()) {
            SHVI_LOG("game-ready gate %s", g->ready.Open() ? "open: VYNE runs" : "closed: VYNE waits");
            if (!open)
                overlay::FinishTickDrawList(false);
        }
        if (!open)
            return false;
    } else if (!g->ready.Open() || !player) {
        return false;
    }
    auto *thread = reinterpret_cast<void *>(g_host->natives.script_thread());
    if (!thread || !TickBegin(thread, extra))
        return false;
    g_waitsBefore = g_waits;
    g_lockBefore = g->profile->MainLockDepth();
    return true;
}
extern "C" void vyne_tick_end() {
    static int said = 0;
    if (const int freed = shvi::g->profile->ReleaseMainLock(g_lockBefore); freed > 0 && said++ < 20)
        SHVI_LOG("tick: the game's main lock was still held, gave back %d", freed);
    shvi::TickEnd();
    if (shvi::g_waits != g_waitsBefore)
        shvi::overlay::FinishTickDrawList(true);
}
extern "C" bool vyne_wants_extra_ticks() {
    return shvi::g && !shvi::g->stopped && shvi::WantsExtraTicks();
}

// Windows sends a window the plain Shift, Ctrl and Alt keys.
extern "C" void vyne_key(std::uint32_t vk, bool down) {
    using shvi::g;
    if (!g || !g->key || g->stopped)
        return;
    if (vk >= 0xA0 && vk <= 0xA5)
        vk = 0x10 + (vk - 0xA0) / 2;
    PV_TRY {
        g->key(vk, down ? 1 : 0, g->keyUser);
    }
    PV_EXCEPT(1) {}
}

// Called from pengvin_mod_entry.
extern "C" bool vyne_start(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION)
        return false;
    // ABI v1.6 has every table VYNE uses.
    if (host->size < offsetof(pengvin_host_api_t, phone)) {
        static const char why[] = "VYNE needs a PengVIn with mod ABI 1.6 or newer";
        host->log(host->ctx, PENGVIN_LOG_ERROR, {reinterpret_cast<const uint8_t *>(why), sizeof why - 1});
        return false;
    }
    g_host = host;
    g_titleBase = reinterpret_cast<void *>(host->title_base);
    g_titleSize = host->title_image_size;
    if (vhshim_start(host, callbacks, kBuild, &g_pluginModule, &shvi::Load, &shvi::Unload))
        return true;
    g_titleBase = nullptr;
    g_titleSize = 0;
    return false;
}
