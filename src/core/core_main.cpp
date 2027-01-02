#include "callbacks.h"
#include "crossmap.h"
#include "denylist.h"
#include "fiber_scheduler.h"
#include "game_profile.h"
#include "host_info.h"
#include "invoker.h"
#include "log.h"
#include "online_guard.h"
#include "overlay_d3d12.h"
#include "worldfx.h"
#include "overlay_drawlist.h"
#include "shvi/shvi.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <array>
#include <unordered_set>
#include <thread>
#include <vector>

namespace shvi {
namespace {

struct Core {
    HostInfo host;
    std::unique_ptr<GameProfile> profile;
    std::unique_ptr<Invoker> invoker;
    FiberScheduler scheduler;
    OnlineGuard guard;
    Crossmap crossmap;
    Denylist denylist;
    CallbackList<> tickCallbacks;
    ReadyGate ready;
    CallbackList<std::uint32_t, int> keys;
    std::atomic<HWND> window{nullptr};
    std::atomic<LONG_PTR> origWndProc{0};
    bool windowAnsi = false;
    std::vector<std::wstring_view> antiCheat;
    std::vector<HMODULE> plugins;
    std::uint64_t waitHash = 0;
    std::string gameName;
    bool pendingWait = false;
    std::uint32_t pendingWaitMs = 0;
    int pushes = 0;
    std::uint32_t ticks = 0;
    std::atomic<bool> warnedOffThread{false};
};
Core* g = nullptr;
alignas(16) std::uint64_t g_zero[4] = {};
thread_local bool t_inTickCallback = false;

LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    auto orig = reinterpret_cast<WNDPROC>(g->origWndProc.load());
    if (auto ev = TranslateKeyMessage(msg, w, l); ev && !g->guard.Latched())
        g->keys.Run(ev->vk, ev->down ? 1 : 0);
    return g->windowAnsi ? CallWindowProcA(orig, hwnd, msg, w, l) : CallWindowProcW(orig, hwnd, msg, w, l);
}

BOOL CALLBACK FindMainWindow(HWND hwnd, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    *reinterpret_cast<HWND*>(out) = hwnd;
    return FALSE;
}

void TryInstallKeyboardHook() {
    if (g->window.load() || g->keys.Size() == 0) return;
    HWND hwnd = nullptr;
    EnumWindows(FindMainWindow, reinterpret_cast<LPARAM>(&hwnd));
    if (!hwnd) return;
    g->windowAnsi = !IsWindowUnicode(hwnd);
    LONG_PTR orig = g->windowAnsi ? GetWindowLongPtrA(hwnd, GWLP_WNDPROC) : GetWindowLongPtrW(hwnd, GWLP_WNDPROC);
    if (!orig) return;
    g->origWndProc = orig;
    auto hook = reinterpret_cast<LONG_PTR>(&HookedWndProc);
    LONG_PTR prev = g->windowAnsi ? SetWindowLongPtrA(hwnd, GWLP_WNDPROC, hook)
                                  : SetWindowLongPtrW(hwnd, GWLP_WNDPROC, hook);
    if (prev != orig) {
        if (prev) {
            if (g->windowAnsi) SetWindowLongPtrA(hwnd, GWLP_WNDPROC, prev);
            else SetWindowLongPtrW(hwnd, GWLP_WNDPROC, prev);
        }
        return;
    }
    g->window = hwnd;
    SHVI_LOG("keyboard: subclassed window %p (%s)", static_cast<void*>(hwnd), g->windowAnsi ? "ANSI" : "Unicode");
}

void LogOverlayStatusIfChanged() {
    static overlay::Status last{};
    static bool logged = false;
    overlay::Status s = overlay::GetStatus();
    if (logged && s.attached == last.attached && s.source == last.source && s.width == last.width &&
        s.height == last.height && s.format == last.format && s.disabled == last.disabled)
        return;
    logged = true;
    last = s;
    const char* src = s.source == overlay::QueueSource::Creation          ? "creation hook"
                      : s.source == overlay::QueueSource::ExecuteFallback ? "ExecuteCommandLists"
                                                                          : "none";
    SHVI_LOG("overlay status: %s, queue via %s, %ux%u format %u, %llu frames drawn%s",
             s.attached ? "attached" : "not attached", src, s.width, s.height, s.format,
             static_cast<unsigned long long>(s.frames), s.disabled ? ", DISABLED" : "");
}

void OverlayOffForLatch() {
    overlay::FinishTickDrawList(false);
    overlay::SetEnabled(false);
}

void OnTick() {
    if (!g || g->guard.Latched()) return;
    struct LockCheck {
        int depth = g->profile->MainLockDepth();
        ~LockCheck() {
            const int freed = g ? g->profile->ReleaseMainLock(depth) : 0;
            static int said = 0;
            if (freed > 0 && said++ < 20) SHVI_LOG("tick: the game's main lock was still held, gave back %d", freed);
        }
    } lockCheck;

    if (g->ticks % 60 == 0) TryInstallKeyboardHook();
    if (++g->ticks % 300 == 0) {
        for (auto m : g->antiCheat)
            if (GetModuleHandleW(std::wstring(m).c_str()))
                g->guard.Latch("anti-cheat client module appeared at runtime");
        LogOverlayStatusIfChanged();
    }
    if (!g->guard.Latched()) g->guard.Report(g->profile->QueryMode(*g->invoker));
    if (g->guard.Latched()) {
        g->scheduler.KillAll();
        g->scheduler.Tick();
        OverlayOffForLatch();
        return;
    }
    bool open = g->ready.Update(g->profile->GameReady(), g->guard.Allowed());
    if (g->ready.Changed())
        SHVI_LOG("game-ready gate %s", open ? "open: plugins run" : "closed: plugins paused");
    if (!open) {
        if (g->ready.Changed()) overlay::FinishTickDrawList(false);
        return;
    }
    t_inTickCallback = true;
    g->tickCallbacks.Run();
    t_inTickCallback = false;
    if (g->guard.Latched()) {
        OverlayOffForLatch();
        return;
    }
    g->scheduler.Tick();
    if (g->guard.Latched()) OverlayOffForLatch();
    else overlay::FinishTickDrawList(true);
}

void RemovePresentOwner(HMODULE owner);
HMODULE ModuleOf(const void* address);
void* OwnerOf(void* module) {
    HMODULE m = module ? ModuleOf(module) : nullptr;
    return m ? static_cast<void*>(m) : module;
}
void ApiLog(const char* m) { SHVI_LOG("[plugin] %s", m ? m : "(null)"); }
const char* ApiGameName() { return g ? g->gameName.c_str() : ""; }
std::uint32_t ApiGameBuild() { return g && g->profile ? g->profile->Build() : 0; }
int ApiIsBlocked() { return g && g->guard.Latched() ? 1 : 0; }

int ApiScriptRegister(void* module, shvi_script_fn fn, void* user) {
    if (!g || !fn) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    g->scheduler.Add(OwnerOf(module), fn, user);
    return SHVI_OK;
}
void ApiModuleUnregister(void* module) {
    if (!g) return;
    module = OwnerOf(module);
    g->scheduler.RemoveOwner(module);
    g->tickCallbacks.RemoveOwner(module);
    g->keys.RemoveOwner(module);
    RemovePresentOwner(static_cast<HMODULE>(module));
}
void ApiScriptWait(std::uint32_t ms) { FiberScheduler::Wait(ms); }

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
std::uint64_t g_traceHash = 0;
std::uint64_t g_traceArgs[6];
std::uint32_t g_traceArgc = 0;
void TraceRecord(std::uint32_t status, std::uint64_t ret) {
    if (g_traceN < kTraceMax) {
        TraceRec& r = g_trace[g_traceN];
        r.hash = g_traceHash, r.status = status, r.argc = g_traceArgc, r.ret = ret;
        std::memcpy(r.args, g_traceArgs, sizeof(r.args));
    }
    ++g_traceN;
}

void ApiNativeInit(std::uint64_t hash) {
    if (!g || !g->invoker) return;
    if (g_traceOn) g_traceHash = hash, g_traceArgc = 0, std::memset(g_traceArgs, 0, sizeof(g_traceArgs));
    g->pendingWait = g->waitHash && hash == g->waitHash;
    g->pendingWaitMs = 0;
    g->pushes = 0;
    g->invoker->Begin(hash);
}
void ApiNativePush64(std::uint64_t v) {
    if (!g || !g->invoker) return;
    if (g->pendingWait && g->pushes == 0) g->pendingWaitMs = static_cast<std::uint32_t>(v);
    if (g_traceOn) {
        if (g_traceArgc < 6) g_traceArgs[g_traceArgc] = v;
        ++g_traceArgc;
    }
    ++g->pushes;
    g->invoker->Push64(v);
}
std::uint64_t* ApiNativeCall() {
    std::memset(g_zero, 0, sizeof(g_zero));
    if (!g || !g->invoker) return g_zero;
    if (!FiberScheduler::InScript() && !t_inTickCallback) {
        if (!g->warnedOffThread.exchange(true))
            SHVI_LOG("native_call outside a script callback refused (natives need the game's script thread)");
        if (g_traceOn) TraceRecord(4, 0);
        return g_zero;
    }
    if (g->pendingWait) {
        g->pendingWait = false;
        if (FiberScheduler::InScript()) FiberScheduler::Wait(g->pendingWaitMs);
        return g_zero;
    }
    if (!g_traceOn) return g->invoker->Call();
    if (g_traceN < 40)
        SHVI_LOG("trace:   calling 0x%016llX (%u args: 0x%llX 0x%llX 0x%llX)", g_traceHash, g_traceArgc, g_traceArgs[0], g_traceArgs[1],
                 g_traceArgs[2]);
    const std::size_t faults = g->invoker->FaultCount(), unres = g->invoker->UnresolvedCount(), denied = g->invoker->DeniedCount();
    std::uint64_t* r = g->invoker->Call();
    std::uint32_t st = 0;
    if (g->invoker->UnresolvedCount() != unres) st = 1;
    else if (g->invoker->FaultCount() != faults) st = 2;
    else if (g->invoker->DeniedCount() != denied) st = 3;
    else if (g->invoker->LastCallFailed()) st = 5;
    TraceRecord(st, r ? r[0] : 0);
    return r;
}
int ApiNativeExists(std::uint64_t hash) {
    if (!g || !g->invoker) return 0;
    return g->invoker->HasMapped(hash) ? 1 : 0;
}
std::uint64_t* ApiGlobalPtr(std::int32_t index) {
    if (!g || !g->profile || g->guard.Latched()) return nullptr;
    return g->profile->GlobalPtr(index);
}
HMODULE ModuleOf(const void* address) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(address), &m);
    return m;
}
int ApiKeyboardRegister(shvi_keyboard_fn fn, void* user) {
    if (!g || !fn) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    g->keys.Add(ModuleOf(reinterpret_cast<const void*>(fn)), fn, user);
    return SHVI_OK;
}
int ApiTickRegister(void* module, shvi_tick_fn fn, void* user) {
    if (!g || !fn) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    g->tickCallbacks.Add(OwnerOf(module), fn, user);
    return SHVI_OK;
}

bool InGameCallback(const char* what) {
    if (FiberScheduler::InScript() || t_inTickCallback) return true;
    if (!g->warnedOffThread.exchange(true))
        SHVI_LOG("%s outside a script callback refused (it needs the game's script thread)", what);
    return false;
}
int ApiWorldGetAll(std::uint32_t kind, shvi_entity_ref* out, int max) {
    if (!g || !g->profile || max < 0 || (max > 0 && !out)) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    if (!InGameCallback("world_get_all")) return SHVI_E_NOT_READY;
    static_assert(sizeof(shvi_entity_ref) == 2 * sizeof(std::uint64_t));
    return g->profile->WorldGetAll(kind, reinterpret_cast<std::uint64_t*>(out), max);
}
int ApiWorldFind(std::uint32_t kind, const float* at, float radius, std::uint64_t model, shvi_entity_info* out, int max) {
    if (!g || !g->profile || max < 0 || (max > 0 && !out)) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    if (!InGameCallback("world_find")) return SHVI_E_NOT_READY;
    return g->profile->WorldFind(kind, at, radius, model, out, max);
}
int ApiWorldRef(std::uint32_t kind, const shvi_entity_info* entity, shvi_entity_ref* out) {
    if (!g || !g->profile || !entity || !out) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    if (!InGameCallback("world_ref")) return SHVI_E_NOT_READY;
    return g->profile->WorldRef(kind, *entity, reinterpret_cast<std::uint64_t*>(out)) ? 1 : 0;
}
void* ApiEntityPtr(const shvi_entity_ref* ref) {
    if (!g || !g->profile || !ref || g->guard.Latched()) return nullptr;
    if (!InGameCallback("entity_ptr")) return nullptr;
    return g->profile->EntityPtr(reinterpret_cast<const std::uint64_t*>(ref));
}

void* ApiStaticPtr(std::uint32_t program, std::uint32_t module, std::uint32_t field) {
    if (!g || !g->profile || g->guard.Latched()) return nullptr;
    if (!InGameCallback("static_ptr")) return nullptr;
    return g->profile->StaticPtr(program, module, field);
}

int ApiScriptFunctionCall(std::uint32_t program, std::uint32_t offset, const std::uint64_t* args, std::uint32_t argc,
                          std::uint64_t* ret, std::uint32_t retc) {
    if (!g || !g->profile) return SHVI_E_NOT_READY;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    if ((argc && !args) || (retc && !ret) || argc > 64 || retc > 64) return SHVI_E_INVALID_ARG;
    if (!InGameCallback("script_function_call")) return SHVI_E_NOT_READY;
    return g->profile->CallScriptFunction(program, offset, args, argc, ret, retc);
}

int ApiScriptObjectPin(std::uint64_t object, std::uint64_t* pin) {
    if (!g || !g->profile) return SHVI_E_NOT_READY;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    if (!object || !pin) return SHVI_E_INVALID_ARG;
    if (!InGameCallback("script_object_pin")) return SHVI_E_NOT_READY;
    return g->profile->PinScriptObject(object, pin);
}
int ApiScriptObjectUnpin(std::uint64_t pin) {
    if (!g || !g->profile) return SHVI_E_NOT_READY;
    if (!pin) return SHVI_E_INVALID_ARG;
    if (!InGameCallback("script_object_unpin")) return SHVI_E_NOT_READY;
    return g->profile->UnpinScriptObject(pin);
}

struct PresentEntry {
    shvi_present_fn fn;
    void* user;
    HMODULE owner;
    bool active;
};
std::mutex g_presentMu;
std::vector<PresentEntry*> g_presents;

void PresentTrampoline(const overlay::PresentContext& c, void* p) {
    auto* e = static_cast<PresentEntry*>(p);
    if (!g || g->guard.Latched()) return;
    shvi_present_info info{};
    info.struct_size = sizeof(info);
    info.width = c.width;
    info.height = c.height;
    info.format = c.format;
    info.swap_chain = c.swapChain;
    info.device = c.device;
    info.queue = c.queue;
    info.command_list = c.list;
    info.back_buffer_index = c.backBufferIndex;
    e->fn(&info, e->user);
}

int ApiPresentRegister(shvi_present_fn fn, void* user) {
    if (!g || !fn) return SHVI_E_INVALID_ARG;
    if (g->guard.Latched()) return SHVI_E_BLOCKED;
    auto* e = new PresentEntry{fn, user, ModuleOf(reinterpret_cast<const void*>(fn)), true};
    {
        std::lock_guard<std::mutex> lock(g_presentMu);
        for (PresentEntry* o : g_presents)
            if (o->active && o->fn == fn && o->user == user) {
                delete e;
                return SHVI_E_INVALID_ARG;
            }
        g_presents.push_back(e);
    }
    int rc = overlay::RegisterPresent(&PresentTrampoline, e);
    if (rc != SHVI_OK) {
        std::lock_guard<std::mutex> lock(g_presentMu);
        e->active = false;
    }
    return rc;
}

template <class Match>
int DropPresents(Match match) {
    std::vector<PresentEntry*> drop;
    {
        std::lock_guard<std::mutex> lock(g_presentMu);
        for (PresentEntry* e : g_presents)
            if (e->active && match(*e)) {
                e->active = false;
                drop.push_back(e);
            }
    }
    for (PresentEntry* e : drop) overlay::UnregisterPresent(&PresentTrampoline, e);
    return static_cast<int>(drop.size());
}

int ApiPresentUnregister(shvi_present_fn fn, void* user) {
    if (!g || !fn) return SHVI_E_INVALID_ARG;
    return DropPresents([&](const PresentEntry& e) { return e.fn == fn && e.user == user; }) ? SHVI_OK
                                                                                            : SHVI_E_INVALID_ARG;
}

void RemovePresentOwner(HMODULE owner) {
    DropPresents([&](const PresentEntry& e) { return e.owner == owner; });
}

const shvi_api g_api = {
    sizeof(shvi_api), SHVI_ABI_MAJOR, SHVI_ABI_MINOR,
    ApiLog, ApiGameName, ApiGameBuild, ApiIsBlocked,
    ApiScriptRegister, ApiModuleUnregister, ApiScriptWait,
    ApiNativeInit, ApiNativePush64, ApiNativeCall,
    ApiGlobalPtr, ApiKeyboardRegister,
    ApiTickRegister,
    ApiWorldGetAll, ApiEntityPtr,
    ApiStaticPtr,
    ApiPresentRegister, ApiPresentUnregister,
    ApiNativeExists,
    ApiScriptFunctionCall,
    ApiScriptObjectPin, ApiScriptObjectUnpin,
    ApiWorldFind, ApiWorldRef,
};

std::string Narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

void LoadPlugins() {
    std::wstring dir = g->host.dataDir + L"\\plugins\\";
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) dir = g->host.dataDir + L"\\";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.asi").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        SHVI_LOG("no plugins in %s", Narrow(dir).c_str());
        return;
    }
    do {
        std::wstring path = dir + fd.cFileName;
        HMODULE m = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!m) {
            SHVI_LOG("plugin %s: LoadLibrary failed (%lu)", Narrow(fd.cFileName).c_str(), GetLastError());
            continue;
        }
        auto load = reinterpret_cast<shvi_plugin_load_fn>(GetProcAddress(m, "shvi_plugin_load"));
        if (!load) {
            SHVI_LOG("plugin %s: no shvi_plugin_load export, skipped",
                     Narrow(fd.cFileName).c_str());
            FreeLibrary(m);
            continue;
        }
        int rc = load(&g_api);
        SHVI_LOG("plugin %s: load returned %d", Narrow(fd.cFileName).c_str(), rc);
        if (rc != SHVI_OK) {
            g->scheduler.RemoveOwner(m);
            continue;
        }
        g->plugins.push_back(m);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int FinishStart(std::unique_ptr<Core> core, pe::Module exe, ResolveResult rr, std::string scanLog) {
    HostInfo& host = core->host;
    for (int attempt = 1; attempt < 240 && rr == ResolveResult::Retry; ++attempt) {
        Sleep(500);
        rr = core->profile->Resolve(host, exe, &scanLog);
    }
    SHVI_LOG("signature scan:\n%s", scanLog.c_str());
    if (rr != ResolveResult::Ok) {
        SHVI_LOG("required signatures missing for %s build %u; staying inert", core->gameName.c_str(),
                 core->profile->Build());
        overlay::SetEnabled(false);
        return SHVI_E_UNSUPPORTED;
    }

    GameProfile* prof = core->profile.get();
    core->invoker = std::make_unique<Invoker>([prof](std::uint64_t h) { return prof->FindTarget(h); },
                                              prof->VectorFixup());
    Core* raw = core.get();
    core->invoker->SetGate([raw] { return raw->guard.Allowed(); });
    core->invoker->SetMainLock([prof] { return prof->MainLockDepth(); }, [prof](int d) { return prof->ReleaseMainLock(d); });
    std::wstring cm = host.dataDir + L"\\crossmap\\" + std::to_wstring(prof->Build()) + L".txt";
    if (core->crossmap.LoadFile(cm)) {
        core->invoker->SetCrossmap(&core->crossmap);
        SHVI_LOG("crossmap: %zu entries", core->crossmap.size());
    }
    std::size_t badDeny = 0;
    if (core->denylist.LoadFile(host.dataDir + L"\\denylist.txt", &badDeny)) {
        core->invoker->SetDenylist(&core->denylist);
        SHVI_LOG("denylist: %zu natives denied (%zu bad lines)", core->denylist.size(), badDeny);
    }
    core->waitHash = prof->WaitNativeHash();

    g = core.release();
    LoadPlugins();
    if (!g->profile->InstallTick(&OnTick)) {
        SHVI_LOG("tick hook failed; staying inert");
        overlay::SetEnabled(false);
        g->guard.Latch("tick hook failed");
        return SHVI_E_UNSUPPORTED;
    }
    SHVI_LOG("ready: %zu plugin(s); scripts start after %d offline ticks", g->plugins.size(), OnlineGuard::kArmTicks);
    return SHVI_OK;
}

int Start(HostInfo hostIn, bool hosted) {
    const HANDLE one = CreateMutexW(nullptr, FALSE, (L"Local\\shvi_core_" + std::to_wstring(GetCurrentProcessId())).c_str());
    if (one && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(one);
        return SHVI_OK;
    }
    auto core = std::make_unique<Core>();
    core->host = std::move(hostIn);
    HostInfo& host = core->host;
    {
        wchar_t own[MAX_PATH] = {};
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&LoadPlugins), &self);
        const DWORD n = GetModuleFileNameW(self, own, MAX_PATH);
        if (n && n < MAX_PATH) {
            std::wstring dir(own, n);
            dir.resize(dir.find_last_of(L"\\/"));
            if (GetFileAttributesW((dir + L"\\natives").c_str()) != INVALID_FILE_ATTRIBUTES) host.dataDir = dir;
        }
        if (host.dataDir.empty()) host.dataDir = host.exeDir + L"\\shvi";
    }

    CreateDirectoryW((host.dataDir).c_str(), nullptr);
    MoveFileExW((host.dataDir + L"\\shvi.log").c_str(), (host.dataDir + L"\\shvi-previous.log").c_str(),
                MOVEFILE_REPLACE_EXISTING);
    log::Init(host.dataDir + L"\\shvi.log");
    SHVI_LOG("ScriptHook VI core, ABI %d.%d. Host %s %s (%s start)", SHVI_ABI_MAJOR, SHVI_ABI_MINOR,
             Narrow(host.exeName).c_str(), host.version.ToString().c_str(), hosted ? "hosted" : "proxy");

    std::vector<std::unique_ptr<GameProfile>> profiles = CreateGta6Profiles();
    for (auto& p : profiles)
        if (p->Matches(host)) { core->profile = std::move(p); break; }
    if (!core->profile) {
        SHVI_LOG("unsupported host executable; staying inert");
        return SHVI_E_UNSUPPORTED;
    }
    core->gameName = core->profile->Name();

    core->antiCheat = core->profile->AntiCheatModules();
    auto flags = core->profile->OnlineCommandLineFlags();
    auto pre = OnlineGuard::Check(core->antiCheat, flags, GetCommandLineW(),
                                  [](std::wstring_view m) { return GetModuleHandleW(std::wstring(m).c_str()) != nullptr; });
    if (!pre.ok) {
        SHVI_LOG("preflight refused: %s", pre.reason.c_str());
        return SHVI_E_BLOCKED;
    }

    if (GetFileAttributesW((host.dataDir + L"\\overlay.off").c_str()) != INVALID_FILE_ATTRIBUTES) {
        SHVI_LOG("overlay: off (shvi\\overlay.off)");
    } else if (overlay::Install(&overlay::GlobalDrawList())) {
        bool pattern = GetFileAttributesW((host.dataDir + L"\\overlay_test.on").c_str()) != INVALID_FILE_ATTRIBUTES;
        overlay::SetTestPattern(pattern);
        SHVI_LOG("overlay: installed%s", pattern ? "; test pattern on (shvi\\overlay_test.on)" : "");
    } else {
        SHVI_LOG("overlay: not installed; plugins run without drawing");
    }

    auto exe = pe::Module::FromLoaded(host.exe);
    if (!exe && host.imageSize) {
        SHVI_LOG("no PE headers at the title base; building from the loader's range (%llu MB) - headerless host (larp)",
                 static_cast<unsigned long long>(host.imageSize >> 20));
        exe = pe::Module::FromRange(reinterpret_cast<std::uintptr_t>(host.exe), static_cast<std::size_t>(host.imageSize));
        if (exe) SHVI_LOG("headerless title: %zu committed section(s) in range", exe->sections.size());
    }
    if (!exe) {
        overlay::SetEnabled(false);
        return SHVI_E_UNSUPPORTED;
    }
    std::string scanLog;
    ResolveResult rr = core->profile->Resolve(host, *exe, &scanLog);
    if (hosted && rr == ResolveResult::Retry) {
        SHVI_LOG("hosted start: signatures need runtime data; resolving on a background thread");
        std::thread(FinishStart, std::move(core), std::move(*exe), rr, std::move(scanLog)).detach();
        return SHVI_OK;
    }
    return FinishStart(std::move(core), std::move(*exe), rr, std::move(scanLog));
}

int Start() {
    HostInfo host;
    host.exe = GetModuleHandleW(nullptr);
    wchar_t buf[MAX_PATH * 2];
    GetModuleFileNameW(host.exe, buf, static_cast<DWORD>(std::size(buf)));
    host = HostInfoFromTitle(host.exe, buf);
    return Start(std::move(host), false);
}

int StartOnce(int (*start)(const void*), const void* arg) {
    static std::once_flag once;
    static int rc = SHVI_E_NOT_READY;
    std::call_once(once, [&] { rc = start(arg); });
    return rc;
}

}
}

extern "C" __declspec(dllexport) int shvi_core_start() {
    return shvi::StartOnce([](const void*) { return shvi::Start(); }, nullptr);
}

static void* g_titleBase = nullptr;
static std::uint64_t g_titleSize = 0;
extern "C" __declspec(dllexport) std::uint32_t __cdecl shvi_world(const shvi::worldfx::Look* look) { return shvi::worldfx::Submit(look); }
extern "C" __declspec(dllexport) std::uint32_t __cdecl shvi_figure(const shvi::worldfx::Body* body) { return shvi::worldfx::SubmitFigure(body); }
extern "C" __declspec(dllexport) std::uint32_t __cdecl shvi_figure_page(const std::uint32_t* texels, std::uint32_t w, std::uint32_t h) { return shvi::worldfx::FigurePage(texels, w, h); }
extern "C" __declspec(dllexport) std::uint32_t __cdecl shvi_figure_on() { return shvi::worldfx::WantsFigure() ? 1u : 0u; }
extern "C" __declspec(dllexport) std::uint32_t __cdecl shvi_wire(const shvi::worldfx::Piece* pieces, std::uint32_t many) { return shvi::worldfx::SubmitWires(pieces, many); }
extern "C" __declspec(dllexport) void* __cdecl shvi_title_base(std::uint64_t* size) {
    if (size) *size = g_titleSize;
    return g_titleBase;
}

extern "C" __declspec(dllexport) int __cdecl victory_on_title_mapped(const shvi::VictoryTitleInfo* info) {
    if (int rc = shvi::ValidateTitleInfo(info); rc != SHVI_OK) return rc;
    g_titleBase = info->image_base;
    g_titleSize = info->image_size;
    return shvi::StartOnce(
        [](const void* p) {
            auto* i = static_cast<const shvi::VictoryTitleInfo*>(p);
            return shvi::Start(shvi::HostInfoFromTitle(static_cast<HMODULE>(i->image_base), i->exe_path), true);
        },
        info);
}

extern "C" __declspec(dllexport) const shvi_api* shvi_get_api(std::uint32_t abiMajor) {
    return abiMajor == SHVI_ABI_MAJOR ? &shvi::g_api : nullptr;
}

#include <MinHook.h>
#include "games/gta6/vi_script.h"
namespace {
std::atomic<int> g_armsOn{0};
struct InputName { std::uint32_t hash; const char* name; };
const InputName kInputNames[] = {
    {0x37D1E1CCu, "ACTION_CAMERA_ZOOM"},
    {0xF2BB78BBu, "ACTION_INTERACT"},
    {0xCE432E49u, "ACTION_INTERACT_AIM"},
    {0x71D60860u, "ACTION_INTERACT_HOLD"},
    {0x7E29E406u, "ACTION_ITEM_INTERACTION"},
    {0x406ADFAEu, "INPUT_ACCURATE_AIM"},
    {0xF84FA74Fu, "INPUT_AIM"},
    {0xD8F73058u, "INPUT_AIM_IN_AIR"},
    {0x81639BEEu, "INPUT_ANIMAL_PLAY_DEAD"},
    {0xA4F1006Bu, "INPUT_ARREST"},
    {0x07CE1E61u, "INPUT_ATTACK"},
    {0x97C71B28u, "INPUT_BREAK_VEHICLE_LOCK"},
    {0xD593C221u, "INPUT_CAMERA_ADVANCED_SWITCH_CONTROLS"},
    {0xB869EDFEu, "INPUT_CAMERA_ADVANCED_TAKE_PHOTO"},
    {0xBF14CFE7u, "INPUT_CAMERA_ADVANCED_ZOOM_IN"},
    {0xED7AE13Fu, "INPUT_CAMERA_ADVANCED_ZOOM_OUT"},
    {0xA4BD74A5u, "INPUT_CAMERA_BACK"},
    {0xE8337356u, "INPUT_CAMERA_CONTEXT_GALLERY"},
    {0x3003F9DCu, "INPUT_CAMERA_DOF"},
    {0xCFA703D3u, "INPUT_CAMERA_EXPRESSION_NEXT"},
    {0x07B6435Du, "INPUT_CAMERA_EXPRESSION_PREV"},
    {0x776F65E9u, "INPUT_CAMERA_HANDHELD_USE"},
    {0xF810FB35u, "INPUT_CAMERA_POSE_NEXT"},
    {0x8D5BE9D1u, "INPUT_CAMERA_POSE_PREV"},
    {0x5FC770EAu, "INPUT_CAMERA_PUT_AWAY"},
    {0xAC5922EAu, "INPUT_CAMERA_SELFIE"},
    {0x44FA14C2u, "INPUT_CAMERA_TAKE_PHOTO"},
    {0x47EC4C22u, "INPUT_CAMERA_ZOOM"},
    {0x295175BFu, "INPUT_CARRIABLE_BREAK_FREE"},
    {0x6E9734E8u, "INPUT_CARRIABLE_SUICIDE"},
    {0x593DB489u, "INPUT_CELLPHONE_CAMERA_DOF"},
    {0xD7E274E7u, "INPUT_CELLPHONE_CAMERA_EXPRESSION"},
    {0x5AC1805Eu, "INPUT_CELLPHONE_CAMERA_FOCUS_LOCK"},
    {0xE18CC57Au, "INPUT_CELLPHONE_CAMERA_GRID"},
    {0x6A440BFEu, "INPUT_CELLPHONE_CAMERA_SELFIE"},
    {0xDD833287u, "INPUT_CELLPHONE_CANCEL"},
    {0x82196002u, "INPUT_CELLPHONE_DOWN"},
    {0xBE354011u, "INPUT_CELLPHONE_EXTRA_OPTION"},
    {0x3ABBE990u, "INPUT_CELLPHONE_LEFT"},
    {0xD2C28BB4u, "INPUT_CELLPHONE_OPTION"},
    {0xD25EFDCDu, "INPUT_CELLPHONE_RIGHT"},
    {0x47CD0F3Bu, "INPUT_CELLPHONE_SCROLL_BACKWARD"},
    {0xCB4E1798u, "INPUT_CELLPHONE_SCROLL_FORWARD"},
    {0xDC264018u, "INPUT_CELLPHONE_SELECT"},
    {0xD2EE3B1Eu, "INPUT_CELLPHONE_UP"},
    {0x8F87BFD6u, "INPUT_CELLPHONE_ZOOM"},
    {0x972F8D1Eu, "INPUT_CHARACTER_WHEEL"},
    {0x620A6C5Eu, "INPUT_CINEMATIC_CAM"},
    {0xA6C67243u, "INPUT_CINEMATIC_CAM_CHANGE_SHOT"},
    {0x23AE34A2u, "INPUT_CINEMATIC_CAM_DOWN_ONLY"},
    {0xD7E7B375u, "INPUT_CINEMATIC_CAM_HOLD"},
    {0x6BC904FCu, "INPUT_CINEMATIC_CAM_LR"},
    {0x84574AE8u, "INPUT_CINEMATIC_CAM_UD"},
    {0xEFCFE6B7u, "INPUT_CINEMATIC_CAM_UP_ONLY"},
    {0x7A9093DEu, "INPUT_CINEMATIC_SLOWMO"},
    {0xB73BCA77u, "INPUT_CONTEXT"},
    {0x5181713Du, "INPUT_CONTEXT_A"},
    {0xB28318C0u, "INPUT_CONTEXT_ACTION"},
    {0x3B24C470u, "INPUT_CONTEXT_B"},
    {0xC13A6564u, "INPUT_CONTEXT_LT"},
    {0x07B8BEAFu, "INPUT_CONTEXT_RT"},
    {0xF19BE385u, "INPUT_CONTEXT_SECONDARY"},
    {0xE3BF959Bu, "INPUT_CONTEXT_X"},
    {0xD51B784Fu, "INPUT_CONTEXT_Y"},
    {0x8EDFFB30u, "INPUT_COUNT"},
    {0xDE794E3Eu, "INPUT_COVER"},
    {0x16F0C00Fu, "INPUT_COVER_AIM"},
    {0x750C8010u, "INPUT_COVER_TRANSITION"},
    {0x2CD5343Eu, "INPUT_CREATOR_ACCEPT"},
    {0x3F4DC0EFu, "INPUT_CREATOR_DELETE"},
    {0x414034D5u, "INPUT_CREATOR_DROP"},
    {0xB05FDA25u, "INPUT_CREATOR_FUNCTION"},
    {0x338A0D45u, "INPUT_CREATOR_GRAB"},
    {0xAEB2A9C7u, "INPUT_CREATOR_LOOK_LR"},
    {0x55EA24F3u, "INPUT_CREATOR_LOOK_UD"},
    {0x1BDE2EB3u, "INPUT_CREATOR_LOWER"},
    {0x339F3730u, "INPUT_CREATOR_LS"},
    {0x446258B6u, "INPUT_CREATOR_LT"},
    {0xFB9C3231u, "INPUT_CREATOR_MENU_ACCEPT"},
    {0xBB3FC460u, "INPUT_CREATOR_MENU_CANCEL"},
    {0x97410755u, "INPUT_CREATOR_MENU_DOWN"},
    {0xE6B8F103u, "INPUT_CREATOR_MENU_EXTRA_FUNCTION"},
    {0x5A03B3F3u, "INPUT_CREATOR_MENU_FUNCTION"},
    {0xEC6A30AAu, "INPUT_CREATOR_MENU_LEFT"},
    {0x19D8334Cu, "INPUT_CREATOR_MENU_RIGHT"},
    {0x0984E40Au, "INPUT_CREATOR_MENU_SELECT"},
    {0x85D24405u, "INPUT_CREATOR_MENU_TOGGLE"},
    {0xBCD1444Bu, "INPUT_CREATOR_MENU_UP"},
    {0x59753EDCu, "INPUT_CREATOR_MOVE_LR"},
    {0x82428676u, "INPUT_CREATOR_MOVE_UD"},
    {0xD74CACADu, "INPUT_CREATOR_PLACE"},
    {0x0D0FB9B1u, "INPUT_CREATOR_RAISE"},
    {0xD41E9C2Au, "INPUT_CREATOR_ROTATE_LEFT"},
    {0x9D75674Eu, "INPUT_CREATOR_ROTATE_RIGHT"},
    {0xD8CF0C95u, "INPUT_CREATOR_RS"},
    {0x3C3DD371u, "INPUT_CREATOR_RT"},
    {0xF55864CDu, "INPUT_CREATOR_SEARCH"},
    {0x16CCFEC6u, "INPUT_CREATOR_SWITCH_CAM"},
    {0x335D8D76u, "INPUT_CREATOR_ZOOM_IN"},
    {0x24A42F93u, "INPUT_CREATOR_ZOOM_OUT"},
    {0x9D2AEA88u, "INPUT_CURSOR_ACCEPT"},
    {0x1C559F2Eu, "INPUT_CURSOR_ACCEPT_DOUBLE_CLICK"},
    {0xE474F150u, "INPUT_CURSOR_ACCEPT_HOLD"},
    {0x9AF38793u, "INPUT_CURSOR_BACKWARD_CLICK"},
    {0xA14BA1FCu, "INPUT_CURSOR_BACKWARD_DOUBLE_CLICK"},
    {0x01AA9FA1u, "INPUT_CURSOR_BACKWARD_HOLD"},
    {0x27568539u, "INPUT_CURSOR_CANCEL"},
    {0x9CB4ECCEu, "INPUT_CURSOR_CANCEL_DOUBLE_CLICK"},
    {0xD7F70F36u, "INPUT_CURSOR_CANCEL_HOLD"},
    {0x11DBBAB9u, "INPUT_CURSOR_FORWARD_CLICK"},
    {0x9805D715u, "INPUT_CURSOR_FORWARD_DOUBLE_CLICK"},
    {0x7630C9A1u, "INPUT_CURSOR_FORWARD_HOLD"},
    {0x6AA8A71Bu, "INPUT_CURSOR_SCROLL_CLICK"},
    {0xE1B6ED6Du, "INPUT_CURSOR_SCROLL_DOUBLE_CLICK"},
    {0x8BDE7443u, "INPUT_CURSOR_SCROLL_DOWN"},
    {0x5484DBDDu, "INPUT_CURSOR_SCROLL_HOLD"},
    {0x62800C92u, "INPUT_CURSOR_SCROLL_UP"},
    {0xD6C4ECDCu, "INPUT_CURSOR_X"},
    {0xE4130778u, "INPUT_CURSOR_Y"},
    {0x2F342465u, "INPUT_DANCE"},
    {0xC1D24F92u, "INPUT_DEPRECATED_ABOVE"},
    {0x73846677u, "INPUT_DETONATE"},
    {0x70CBD78Du, "INPUT_DISABLE_RADAR"},
    {0x06052D11u, "INPUT_DIVE"},
    {0x1A0D4342u, "INPUT_DIVE_ASCEND"},
    {0xFC7FB0A3u, "INPUT_DIVE_DESCEND"},
    {0xC97792B7u, "INPUT_DOCUMENT_PAGE_NEXT"},
    {0x20190AB4u, "INPUT_DOCUMENT_PAGE_PREV"},
    {0xAC70F311u, "INPUT_DOCUMENT_SCROLL"},
    {0xD72F3E29u, "INPUT_DOCUMENT_SCROLL_DOWN_ONLY"},
    {0x3D0C19ECu, "INPUT_DOCUMENT_SCROLL_UP_ONLY"},
    {0xD2928083u, "INPUT_DROP"},
    {0x4E42696Eu, "INPUT_DROP_AMMO"},
    {0x7DBCD016u, "INPUT_DROP_WEAPON"},
    {0xDB096B85u, "INPUT_DUCK"},
    {0x2EAB0795u, "INPUT_DYNAMIC_SCENARIO"},
    {0xA835261Bu, "INPUT_EMOTES_FAVORITE"},
    {0x7E75F4DCu, "INPUT_EMOTES_MANAGE"},
    {0xCBB12F87u, "INPUT_EMOTES_SLOT_NAV_NEXT"},
    {0x13C42BB2u, "INPUT_EMOTE_ACTION"},
    {0x661857B3u, "INPUT_EMOTE_COMM"},
    {0xF311100Cu, "INPUT_EMOTE_DANCE"},
    {0x72BAD5AAu, "INPUT_EMOTE_GREET"},
    {0x1C826362u, "INPUT_EMOTE_GROUP_LINK"},
    {0x4FD1C57Bu, "INPUT_EMOTE_GROUP_LINK_HORSE"},
    {0x470DC190u, "INPUT_EMOTE_TAUNT"},
    {0x04FB8191u, "INPUT_EMOTE_TWIRL_GUN_HOLD"},
    {0x6990BDDFu, "INPUT_EMOTE_TWIRL_GUN_VAR_A"},
    {0x52D29063u, "INPUT_EMOTE_TWIRL_GUN_VAR_B"},
    {0xBC2AE312u, "INPUT_EMOTE_TWIRL_GUN_VAR_C"},
    {0xAE69478Fu, "INPUT_EMOTE_TWIRL_GUN_VAR_D"},
    {0xCEFD9220u, "INPUT_ENTER"},
    {0x7BF65AC8u, "INPUT_ENTER_CHEAT_CODE"},
    {0xCF0B11DEu, "INPUT_EXPAND_RADAR"},
    {0xA8E3F467u, "INPUT_FEED_INTERACT"},
    {0x79767699u, "INPUT_FEED_MESSAGE_ACCEPT"},
    {0xE7D49E21u, "INPUT_FEED_MESSAGE_BACK"},
    {0xFA29AEAFu, "INPUT_FEED_MESSAGE_START"},
    {0xFFD753FBu, "INPUT_FEED_MESSAGE_X"},
    {0x15147E75u, "INPUT_FEED_MESSAGE_Y"},
    {0xE72B43F4u, "INPUT_FOCUS_CAM"},
    {0xC7B5340Au, "INPUT_FRONTEND_ACCEPT"},
    {0xFB56DD5Bu, "INPUT_FRONTEND_AXIS_X"},
    {0x091178D0u, "INPUT_FRONTEND_AXIS_Y"},
    {0x156F7119u, "INPUT_FRONTEND_CANCEL"},
    {0x4AF4D473u, "INPUT_FRONTEND_DELETE"},
    {0x05CA7C52u, "INPUT_FRONTEND_DOWN"},
    {0x3E32FCEEu, "INPUT_FRONTEND_ENDSCREEN_ACCEPT"},
    {0xC79BDE9Fu, "INPUT_FRONTEND_ENDSCREEN_EXPAND"},
    {0x3E89055Au, "INPUT_FRONTEND_KEYMAPPING_CANCEL"},
    {0xE885EF16u, "INPUT_FRONTEND_LB"},
    {0x9EDC8D65u, "INPUT_FRONTEND_LEADERBOARD"},
    {0xA65EBAB4u, "INPUT_FRONTEND_LEFT"},
    {0x43CDA5B0u, "INPUT_FRONTEND_LS"},
    {0x51104035u, "INPUT_FRONTEND_LT"},
    {0xF8480EEDu, "INPUT_FRONTEND_MAP_NAV_DOWN"},
    {0xE0D75B00u, "INPUT_FRONTEND_MAP_NAV_LEFT"},
    {0x28725E5Du, "INPUT_FRONTEND_MAP_NAV_RIGHT"},
    {0x125A70E5u, "INPUT_FRONTEND_MAP_NAV_UP"},
    {0x45302126u, "INPUT_FRONTEND_MAP_ROTATE_UD"},
    {0x6B359A27u, "INPUT_FRONTEND_MAP_ZOOM"},
    {0x78114AB3u, "INPUT_FRONTEND_NAV_DOWN"},
    {0x877F1027u, "INPUT_FRONTEND_NAV_LEFT"},
    {0x08BD758Cu, "INPUT_FRONTEND_NAV_RIGHT"},
    {0x8CFFE0A1u, "INPUT_FRONTEND_NAV_UP"},
    {0xD82E0BD2u, "INPUT_FRONTEND_PAUSE"},
    {0x4A903C11u, "INPUT_FRONTEND_PAUSE_ALTERNATE"},
    {0x44CD301Bu, "INPUT_FRONTEND_PHOTO_MODE"},
    {0x17BEC168u, "INPUT_FRONTEND_RB"},
    {0x5734A944u, "INPUT_FRONTEND_RDOWN"},
    {0xDEB34313u, "INPUT_FRONTEND_RIGHT"},
    {0x3D23549Au, "INPUT_FRONTEND_RIGHT_AXIS_X"},
    {0xEB4130DFu, "INPUT_FRONTEND_RIGHT_AXIS_Y"},
    {0x39336A4Fu, "INPUT_FRONTEND_RLEFT"},
    {0x5B48F938u, "INPUT_FRONTEND_RRIGHT"},
    {0x7DA48D2Au, "INPUT_FRONTEND_RS"},
    {0x6FED71BCu, "INPUT_FRONTEND_RT"},
    {0xD7DE6B1Eu, "INPUT_FRONTEND_RUP"},
    {0x3224BC55u, "INPUT_FRONTEND_SCROLL_AXIS_X"},
    {0x21651AD6u, "INPUT_FRONTEND_SCROLL_AXIS_Y"},
    {0x171910DCu, "INPUT_FRONTEND_SELECT"},
    {0x064D1698u, "INPUT_FRONTEND_SOCIAL_CLUB"},
    {0xBDB8D6F3u, "INPUT_FRONTEND_SOCIAL_CLUB_SECONDARY"},
    {0x1661FAB0u, "INPUT_FRONTEND_TOUCH_DOUBLE_TAP_X"},
    {0x96E87BBFu, "INPUT_FRONTEND_TOUCH_DOUBLE_TAP_Y"},
    {0xEC93548Eu, "INPUT_FRONTEND_TOUCH_DRAG_X"},
    {0x9AC130EBu, "INPUT_FRONTEND_TOUCH_DRAG_Y"},
    {0x0FF17F1Du, "INPUT_FRONTEND_TOUCH_HOLD_X"},
    {0x398ED257u, "INPUT_FRONTEND_TOUCH_HOLD_Y"},
    {0xE3B30955u, "INPUT_FRONTEND_TOUCH_SWIPE_DOWN_X"},
    {0xBDFF3DEAu, "INPUT_FRONTEND_TOUCH_SWIPE_DOWN_Y"},
    {0x2545B0DEu, "INPUT_FRONTEND_TOUCH_SWIPE_LEFT_X"},
    {0xD43D0ECEu, "INPUT_FRONTEND_TOUCH_SWIPE_LEFT_Y"},
    {0xEAB68397u, "INPUT_FRONTEND_TOUCH_SWIPE_RIGHT_X"},
    {0x675B7CE3u, "INPUT_FRONTEND_TOUCH_SWIPE_RIGHT_Y"},
    {0x0B71D439u, "INPUT_FRONTEND_TOUCH_SWIPE_UP_X"},
    {0x19CA70EAu, "INPUT_FRONTEND_TOUCH_SWIPE_UP_Y"},
    {0xC10E180Au, "INPUT_FRONTEND_TOUCH_TAP_X"},
    {0xCF4B3484u, "INPUT_FRONTEND_TOUCH_TAP_Y"},
    {0xE7F89C38u, "INPUT_FRONTEND_TOUCH_ZOOM_FACTOR"},
    {0x16661AD0u, "INPUT_FRONTEND_TOUCH_ZOOM_X"},
    {0x253DB87Fu, "INPUT_FRONTEND_TOUCH_ZOOM_Y"},
    {0x6319DB71u, "INPUT_FRONTEND_UP"},
    {0x6DB8C62Fu, "INPUT_FRONTEND_X"},
    {0x7C0162C0u, "INPUT_FRONTEND_Y"},
    {0x43DBF61Fu, "INPUT_GAME_MENU_ACCEPT"},
    {0x308588E6u, "INPUT_GAME_MENU_CANCEL"},
    {0xB67162EDu, "INPUT_GAME_MENU_DECREASE_AMOUNT"},
    {0x1560354Bu, "INPUT_GAME_MENU_DECREASE_SLIDER"},
    {0x4403F97Fu, "INPUT_GAME_MENU_DOWN"},
    {0xD596CFB0u, "INPUT_GAME_MENU_EXTRA_OPTION"},
    {0x5909B64Bu, "INPUT_GAME_MENU_INCREASE_AMOUNT"},
    {0xCD8E8A8Eu, "INPUT_GAME_MENU_INCREASE_SLIDER"},
    {0xAD7FCC5Bu, "INPUT_GAME_MENU_LEFT"},
    {0xF431D57Au, "INPUT_GAME_MENU_LEFT_AXIS_X"},
    {0x226EB1EFu, "INPUT_GAME_MENU_LEFT_AXIS_Y"},
    {0xA8F6DE66u, "INPUT_GAME_MENU_LS"},
    {0xFBD7B3E6u, "INPUT_GAME_MENU_OPTION"},
    {0x65F9EC5Bu, "INPUT_GAME_MENU_RIGHT"},
    {0x4685AA33u, "INPUT_GAME_MENU_RIGHT_AXIS_X"},
    {0x60C65EB4u, "INPUT_GAME_MENU_RIGHT_AXIS_Y"},
    {0xADB78673u, "INPUT_GAME_MENU_RIGHT_STICK_DOWN"},
    {0x71E38966u, "INPUT_GAME_MENU_RIGHT_STICK_LEFT"},
    {0xE1CECE4Bu, "INPUT_GAME_MENU_RIGHT_STICK_RIGHT"},
    {0xF0232A03u, "INPUT_GAME_MENU_RIGHT_STICK_UP"},
    {0x89EA3FA5u, "INPUT_GAME_MENU_RS"},
    {0x9DA42644u, "INPUT_GAME_MENU_SCROLL_BACKWARD"},
    {0x81457A1Au, "INPUT_GAME_MENU_SCROLL_FORWARD"},
    {0x85397EB5u, "INPUT_GAME_MENU_SELECT"},
    {0x63898D36u, "INPUT_GAME_MENU_STICK_DOWN"},
    {0x06C089D4u, "INPUT_GAME_MENU_STICK_LEFT"},
    {0x5BDBE841u, "INPUT_GAME_MENU_STICK_RIGHT"},
    {0x9CA97399u, "INPUT_GAME_MENU_STICK_UP"},
    {0xCBD5B26Eu, "INPUT_GAME_MENU_TAB_LEFT"},
    {0x56B16645u, "INPUT_GAME_MENU_TAB_LEFT_ALT"},
    {0x26E9DC00u, "INPUT_GAME_MENU_TAB_LEFT_SECONDARY"},
    {0x110AD1D2u, "INPUT_GAME_MENU_TAB_RIGHT"},
    {0xE4530F9Eu, "INPUT_GAME_MENU_TAB_RIGHT_ALT"},
    {0x8CC9CD42u, "INPUT_GAME_MENU_TAB_RIGHT_SECONDARY"},
    {0x911CB09Eu, "INPUT_GAME_MENU_UP"},
    {0xD9C50532u, "INPUT_HOGTIE"},
    {0x57260F88u, "INPUT_HUD_QUICK_SELECT_AUDIO_DOWN"},
    {0x46493F28u, "INPUT_HUD_QUICK_SELECT_AUDIO_SELECTION_NEXT"},
    {0xB8CF12DEu, "INPUT_HUD_QUICK_SELECT_AUDIO_SELECTION_PREV"},
    {0xC0EF1871u, "INPUT_HUD_QUICK_SELECT_AUDIO_TRACK_REVERSE"},
    {0x2589EFAAu, "INPUT_HUD_QUICK_SELECT_AUDIO_TRACK_SKIP"},
    {0xCB73EFB9u, "INPUT_HUD_QUICK_SELECT_AUDIO_UP"},
    {0x663C539Bu, "INPUT_HUD_QUICK_SELECT_AUDIO_VOLUME_CYCLE"},
    {0x3E3510F9u, "INPUT_HUD_QUICK_SELECT_CHANGE_AMMO"},
    {0xEA422238u, "INPUT_HUD_QUICK_SELECT_DROP_TARGET"},
    {0x2C66CA1Fu, "INPUT_HUD_QUICK_SELECT_DROP_TARGET_LOOT"},
    {0x9B995AE2u, "INPUT_HUD_QUICK_SELECT_ENTER_MODIFY_MODE"},
    {0xA5EC10D8u, "INPUT_HUD_QUICK_SELECT_EXIT_MODIFY_MODE"},
    {0x1DFC62AFu, "INPUT_HUD_QUICK_SELECT_NEXT_ITEM"},
    {0x7BF44E8Bu, "INPUT_HUD_QUICK_SELECT_NEXT_WHEEL"},
    {0x038AC8CFu, "INPUT_HUD_QUICK_SELECT_PREV_ITEM"},
    {0x2401939Bu, "INPUT_HUD_QUICK_SELECT_QUICK_USE_PRIMARY"},
    {0xCA856CECu, "INPUT_HUD_QUICK_SELECT_QUICK_USE_RDOWN"},
    {0x0907DC75u, "INPUT_HUD_QUICK_SELECT_QUICK_USE_RRIGHT"},
    {0xE356F3E4u, "INPUT_HUD_QUICK_SELECT_QUICK_USE_SECONDARY"},
    {0xC3F35F77u, "INPUT_HUD_QUICK_SELECT_RIGHT_AXIS_X"},
    {0xD234FBFAu, "INPUT_HUD_QUICK_SELECT_RIGHT_AXIS_Y"},
    {0x7E8DB55Cu, "INPUT_HUD_QUICK_SELECT_STICK_DOWN"},
    {0x7043CA3Eu, "INPUT_HUD_QUICK_SELECT_STICK_LEFT"},
    {0x2CEB131Bu, "INPUT_HUD_QUICK_SELECT_STICK_RIGHT"},
    {0x69CF4B1Fu, "INPUT_HUD_QUICK_SELECT_STICK_UP"},
    {0xA3C6D24Eu, "INPUT_HUD_QUICK_SELECT_STOW_TARGET"},
    {0x9352939Du, "INPUT_HUD_QUICK_SELECT_TOGGLE_FLASHLIGHT"},
    {0x2A0D44D3u, "INPUT_HUD_QUICK_SELECT_TOGGLE_STATS_ALT"},
    {0xFF9D2E42u, "INPUT_HUD_QUICK_SELECT_TOGGLE_SUPPRESSOR"},
    {0x532DC05Eu, "INPUT_HUD_QUICK_SELECT_TRAY_LEFT"},
    {0x619669D1u, "INPUT_HUD_QUICK_SELECT_TRAY_RIGHT"},
    {0x580C4473u, "INPUT_HUD_SPECIAL"},
    {0xC75C27B0u, "INPUT_IGNITE"},
    {0xA61DC630u, "INPUT_INSPECT"},
    {0x1788C283u, "INPUT_INSPECT_LR"},
    {0xF9781997u, "INPUT_INSPECT_UD"},
    {0x53296B75u, "INPUT_INSPECT_ZOOM"},
    {0xCC510E59u, "INPUT_INTERACTION_MENU"},
    {0xA1ABB953u, "INPUT_INTERACT_ANIMAL"},
    {0x0522B243u, "INPUT_INTERACT_HIT_CARRIABLE"},
    {0x63A38F2Cu, "INPUT_INTERACT_HORSE_BRUSH"},
    {0xB0BCE5D6u, "INPUT_INTERACT_HORSE_CARE"},
    {0x0D55A0F0u, "INPUT_INTERACT_HORSE_FEED"},
    {0x17D3BFF5u, "INPUT_INTERACT_LEAD_ANIMAL"},
    {0xF8982F00u, "INPUT_INTERACT_LOCKON"},
    {0xD10A3A36u, "INPUT_INTERACT_LOCKON_A"},
    {0x5415BE48u, "INPUT_INTERACT_LOCKON_ANIMAL"},
    {0x71F89BBCu, "INPUT_INTERACT_LOCKON_CALL_ANIMAL"},
    {0xF5C4701Bu, "INPUT_INTERACT_LOCKON_DETACH_HORSE"},
    {0x26A18F47u, "INPUT_INTERACT_LOCKON_NEG"},
    {0xF63A17F9u, "INPUT_INTERACT_LOCKON_POS"},
    {0x9FA5AD07u, "INPUT_INTERACT_LOCKON_ROB"},
    {0xB3F388BCu, "INPUT_INTERACT_LOCKON_STUDY_BINOCULARS"},
    {0x31219490u, "INPUT_INTERACT_LOCKON_TARGET_INFO"},
    {0xE2473BF0u, "INPUT_INTERACT_LOCKON_TRACK_ANIMAL"},
    {0x09A92B8Bu, "INPUT_INTERACT_LOCKON_Y"},
    {0x424BD2D2u, "INPUT_INTERACT_NEG"},
    {0x760A9C6Fu, "INPUT_INTERACT_OPTION1"},
    {0x84543902u, "INPUT_INTERACT_OPTION2"},
    {0xF6BB7378u, "INPUT_INTERACT_POS"},
    {0x89F3D2E0u, "INPUT_INTERACT_WILD_ANIMAL"},
    {0x841240A9u, "INPUT_IRON_SIGHT"},
    {0xD9D0E1C0u, "INPUT_JUMP"},
    {0x9959A6F0u, "INPUT_LOOK_BEHIND"},
    {0x6175BEAAu, "INPUT_LOOK_DOWN"},
    {0x8ED92E16u, "INPUT_LOOK_DOWN_ONLY"},
    {0x7CA9B5D1u, "INPUT_LOOK_LEFT"},
    {0x08F8BC6Du, "INPUT_LOOK_LEFT_ONLY"},
    {0xA987235Fu, "INPUT_LOOK_LR"},
    {0x4E192A3Du, "INPUT_LOOK_RIGHT"},
    {0xA1EB1353u, "INPUT_LOOK_RIGHT_ONLY"},
    {0xD2047988u, "INPUT_LOOK_UD"},
    {0xE0DD1739u, "INPUT_LOOK_UP"},
    {0xC0651D40u, "INPUT_LOOK_UP_ONLY"},
    {0x41AC83D1u, "INPUT_LOOT"},
    {0x399C6619u, "INPUT_LOOT2"},
    {0x27D1C284u, "INPUT_LOOT3"},
    {0xFF8109D8u, "INPUT_LOOT_ALIVE_COMPONENT"},
    {0xC23D7B9Eu, "INPUT_LOOT_AMMO"},
    {0x14DB6C5Eu, "INPUT_LOOT_VEHICLE"},
    {0xE31C6A41u, "INPUT_MAP"},
    {0x8DDDC16Eu, "INPUT_MAP_MENU_ACCEPT"},
    {0xB28245D7u, "INPUT_MAP_MENU_CANCEL"},
    {0xF88F25BEu, "INPUT_MAP_MENU_EXTRA_OPTION"},
    {0xD0910414u, "INPUT_MAP_MENU_LEFT"},
    {0xE4FBD04Eu, "INPUT_MAP_MENU_LS"},
    {0x65678015u, "INPUT_MAP_MENU_OPTION"},
    {0x4CE9B3CBu, "INPUT_MAP_MENU_RIGHT"},
    {0x11E590F1u, "INPUT_MAP_MENU_RS"},
    {0x701DE7C4u, "INPUT_MAP_MENU_SELECT"},
    {0x9BEE9213u, "INPUT_MAP_POI"},
    {0xB2F377E8u, "INPUT_MELEE_ATTACK"},
    {0x72C288E6u, "INPUT_MELEE_ATTACK_HEAVY"},
    {0x215BD5F2u, "INPUT_MELEE_ATTACK_LIGHT"},
    {0xB5EEEFB7u, "INPUT_MELEE_BLOCK"},
    {0x2277FAE9u, "INPUT_MELEE_GRAPPLE"},
    {0xADEAF48Cu, "INPUT_MELEE_GRAPPLE_ATTACK"},
    {0x956C2A0Eu, "INPUT_MERCY_KILL"},
    {0xAABDB7DEu, "INPUT_MINIGAME_ACTION"},
    {0xA1CD103Au, "INPUT_MINIGAME_FISHING_HOOK"},
    {0x52C5C34Au, "INPUT_MINIGAME_FISHING_KEEP_FISH"},
    {0x0D4C3ABAu, "INPUT_MINIGAME_FISHING_LEAN_LEFT"},
    {0x05074A9Bu, "INPUT_MINIGAME_FISHING_LEAN_RIGHT"},
    {0x69B10623u, "INPUT_MINIGAME_FISHING_LEFT_AXIS_X"},
    {0x09BF4645u, "INPUT_MINIGAME_FISHING_LEFT_AXIS_Y"},
    {0xA303F462u, "INPUT_MINIGAME_FISHING_MANUAL_REEL_IN"},
    {0x33B2A8CCu, "INPUT_MINIGAME_FISHING_MANUAL_REEL_OUT_MODIFER"},
    {0x25F525CDu, "INPUT_MINIGAME_FISHING_QUICK_EQUIP"},
    {0x49C73CB2u, "INPUT_MINIGAME_FISHING_REEL_SPEED_AXIS"},
    {0xD7AF56A0u, "INPUT_MINIGAME_FISHING_REEL_SPEED_DOWN"},
    {0x2FA915F5u, "INPUT_MINIGAME_FISHING_REEL_SPEED_UP"},
    {0xF14FD435u, "INPUT_MINIGAME_FISHING_RELEASE_FISH"},
    {0xB40A9BDBu, "INPUT_MINIGAME_FISHING_RESET_CAST"},
    {0x4FD4E558u, "INPUT_MINIGAME_FISHING_RIGHT_AXIS_X"},
    {0x95F2F193u, "INPUT_MINIGAME_FISHING_RIGHT_AXIS_Y"},
    {0xE9094BA0u, "INPUT_MINIGAME_QUIT"},
    {0x95B605F9u, "INPUT_MOVE_DOWN"},
    {0xD27782E3u, "INPUT_MOVE_DOWN_ONLY"},
    {0xF1F1F91Du, "INPUT_MOVE_LEFT"},
    {0x7065027Du, "INPUT_MOVE_LEFT_ONLY"},
    {0x4D8FB4C1u, "INPUT_MOVE_LR"},
    {0xB6334FACu, "INPUT_MOVE_RIGHT"},
    {0xB4E465B4u, "INPUT_MOVE_RIGHT_ONLY"},
    {0xFDA83190u, "INPUT_MOVE_UD"},
    {0x8795C4EDu, "INPUT_MOVE_UP"},
    {0x8FD015D8u, "INPUT_MOVE_UP_ONLY"},
    {0x9720FCEEu, "INPUT_MP_TEXT_CHAT_ALL"},
    {0x8142FA92u, "INPUT_MP_TEXT_CHAT_CREW"},
    {0x7098AC73u, "INPUT_MP_TEXT_CHAT_FRIENDS"},
    {0x9098AD9Du, "INPUT_MP_TEXT_CHAT_TEAM"},
    {0x18987353u, "INPUT_MULTIPLAYER_DEAD_RESPAWN"},
    {0xB4F298BAu, "INPUT_MULTIPLAYER_DEAD_SWITCH_RESPAWN"},
    {0xE8342FF2u, "INPUT_MULTIPLAYER_INFO"},
    {0x9C68CE34u, "INPUT_MULTIPLAYER_INFO_PLAYERS"},
    {0xA917D24Bu, "INPUT_MULTIPLAYER_LEADERBOARD_SCROLL_UD"},
    {0x014CA044u, "INPUT_MULTIPLAYER_RACE_RESPAWN"},
    {0x7DBA5D49u, "INPUT_MULTIPLAYER_SPECTATE_HIDE_HUD"},
    {0xBA065692u, "INPUT_MULTIPLAYER_SPECTATE_PLAYER_NEXT"},
    {0x4E074EE6u, "INPUT_MULTIPLAYER_SPECTATE_PLAYER_OPTIONS"},
    {0x5092BF47u, "INPUT_MULTIPLAYER_SPECTATE_PLAYER_PREV"},
    {0x7F8D09B8u, "INPUT_NEXT_CAMERA"},
    {0xFD0F0C2Cu, "INPUT_NEXT_WEAPON"},
    {0xE2B557A3u, "INPUT_OPEN_EMOTE_WHEEL"},
    {0x8B3FA65Eu, "INPUT_OPEN_EMOTE_WHEEL_HORSE"},
    {0xAC4BD4F1u, "INPUT_OPEN_WHEEL_MENU"},
    {0x66AB9127u, "INPUT_PARACHUTE_ATTACK"},
    {0x272BD8BAu, "INPUT_PARACHUTE_BRAKE_LEFT"},
    {0x948B3EA7u, "INPUT_PARACHUTE_BRAKE_RIGHT"},
    {0xEBF53058u, "INPUT_PARACHUTE_DEPLOY"},
    {0xFFBFF139u, "INPUT_PARACHUTE_DETACH"},
    {0x7C3A4352u, "INPUT_PARACHUTE_PITCH_DOWN_ONLY"},
    {0xF0526228u, "INPUT_PARACHUTE_PITCH_UD"},
    {0x08BFEA69u, "INPUT_PARACHUTE_PITCH_UP_ONLY"},
    {0xC675B8BDu, "INPUT_PARACHUTE_PRECISION_LANDING"},
    {0x2574FAB0u, "INPUT_PARACHUTE_SMOKE"},
    {0xC4CF3322u, "INPUT_PARACHUTE_TURN_LEFT_ONLY"},
    {0x8EC920BFu, "INPUT_PARACHUTE_TURN_LR"},
    {0x2BDBA378u, "INPUT_PARACHUTE_TURN_RIGHT_ONLY"},
    {0x8AAA0AD4u, "INPUT_PC_FREE_LOOK"},
    {0x4CF871D0u, "INPUT_PHONE"},
    {0x3C0A40F2u, "INPUT_PHOTO_MODE"},
    {0x2F13EC9Au, "INPUT_PHOTO_MODE_BACK"},
    {0x9F06B29Cu, "INPUT_PHOTO_MODE_CHANGE_CAMERA"},
    {0x483F707Fu, "INPUT_PHOTO_MODE_CONTRAST"},
    {0x30811620u, "INPUT_PHOTO_MODE_CONTRAST_DOWN_ONLY"},
    {0x5D2DD717u, "INPUT_PHOTO_MODE_CONTRAST_UP_ONLY"},
    {0x26B9AE6Au, "INPUT_PHOTO_MODE_DOF"},
    {0x047099F1u, "INPUT_PHOTO_MODE_DOF_DOWN_ONLY"},
    {0x87B07940u, "INPUT_PHOTO_MODE_DOF_UP_ONLY"},
    {0xAD07A5A5u, "INPUT_PHOTO_MODE_EXPOSURE_DOWN"},
    {0x9DE08D71u, "INPUT_PHOTO_MODE_EXPOSURE_LOCK"},
    {0xC64E2284u, "INPUT_PHOTO_MODE_EXPOSURE_UP"},
    {0xFE6DD360u, "INPUT_PHOTO_MODE_FILTER_INTENSITY"},
    {0xB341F407u, "INPUT_PHOTO_MODE_FILTER_INTENSITY_DOWN"},
    {0x2286D46Bu, "INPUT_PHOTO_MODE_FILTER_INTENSITY_UP"},
    {0x699F8D08u, "INPUT_PHOTO_MODE_FILTER_NEXT"},
    {0x4F640885u, "INPUT_PHOTO_MODE_FILTER_PREV"},
    {0x886ABA4Eu, "INPUT_PHOTO_MODE_FOCAL_LENGTH"},
    {0x01EBFABDu, "INPUT_PHOTO_MODE_FOCAL_LENGTH_DOWN_ONLY"},
    {0xFAFBD66Au, "INPUT_PHOTO_MODE_FOCAL_LENGTH_UP_ONLY"},
    {0xB138D899u, "INPUT_PHOTO_MODE_LENSE_NEXT"},
    {0x06A057F8u, "INPUT_PHOTO_MODE_LENSE_PREV"},
    {0x4EBCC409u, "INPUT_PHOTO_MODE_MOVE_DOWN_ONLY"},
    {0x311353EBu, "INPUT_PHOTO_MODE_MOVE_LEFT_ONLY"},
    {0x4F136512u, "INPUT_PHOTO_MODE_MOVE_LR"},
    {0x5357A7F5u, "INPUT_PHOTO_MODE_MOVE_RIGHT_ONLY"},
    {0xEC001315u, "INPUT_PHOTO_MODE_MOVE_UD"},
    {0x315D57E6u, "INPUT_PHOTO_MODE_MOVE_UP_ONLY"},
    {0x35957F6Cu, "INPUT_PHOTO_MODE_PC"},
    {0xA209BD57u, "INPUT_PHOTO_MODE_RESET"},
    {0x2EEA1D2Au, "INPUT_PHOTO_MODE_ROTATE_LEFT"},
    {0x96E70854u, "INPUT_PHOTO_MODE_ROTATE_RIGHT"},
    {0x8F32E2EBu, "INPUT_PHOTO_MODE_SWITCH_MODE"},
    {0xA190AAC7u, "INPUT_PHOTO_MODE_TAKE_PHOTO"},
    {0x7F9055F5u, "INPUT_PHOTO_MODE_TOGGLE_HUD"},
    {0xDCE96D67u, "INPUT_PHOTO_MODE_VIEW_PHOTOS"},
    {0x5B843BC9u, "INPUT_PHOTO_MODE_ZOOM_IN"},
    {0x2354D2E6u, "INPUT_PHOTO_MODE_ZOOM_OUT"},
    {0xE6360A8Eu, "INPUT_PICKUP"},
    {0xEB2AC491u, "INPUT_PICKUP_CARRIABLE"},
    {0xBE8593AFu, "INPUT_PICKUP_CARRIABLE2"},
    {0xA1202C7Bu, "INPUT_PICKUP_CARRIABLE_FROM_PARENT"},
    {0x7D326951u, "INPUT_PLACE_CARRIABLE_ONTO_PARENT"},
    {0x80F28E95u, "INPUT_PLAYER_MENU"},
    {0x098C0832u, "INPUT_PREV_CAMERA"},
    {0xCC1075A7u, "INPUT_PREV_WEAPON"},
    {0x8CF90A9Du, "INPUT_PROMPT_PAGE_NEXT"},
    {0x4BC9DABBu, "INPUT_PUSH_TO_TALK"},
    {0x6070D032u, "INPUT_QUICK_EQUIP_ITEM"},
    {0xF09866F3u, "INPUT_QUICK_SELECT_INSPECT"},
    {0x253FEC09u, "INPUT_QUICK_SELECT_PUT_AWAY_ROD"},
    {0xF1421CF5u, "INPUT_QUICK_SELECT_SECONDARY_NAV_NEXT"},
    {0xD9F9F017u, "INPUT_QUICK_SELECT_SECONDARY_NAV_PREV"},
    {0xD45EC04Fu, "INPUT_QUICK_SELECT_SET_FOR_SWAP"},
    {0xFA0B29CDu, "INPUT_QUICK_SELECT_TOGGLE_SHORTCUT_ITEM"},
    {0x9CC7A1A4u, "INPUT_QUICK_SHORTCUT_ABILITIES_MENU"},
    {0xC1989F95u, "INPUT_QUICK_USE_ITEM"},
    {0x8E90C7BBu, "INPUT_QUIT"},
    {0xD6D48982u, "INPUT_RACE_QUIT"},
    {0xA5FD8EC5u, "INPUT_RACE_RESPAWN"},
    {0x390948DCu, "INPUT_RADIAL_MENU_NAV_LR"},
    {0xBA60039Fu, "INPUT_RADIAL_MENU_NAV_UD"},
    {0xE71F89B8u, "INPUT_RADIAL_MENU_SLOT_NAV_NEXT"},
    {0x9E6A9358u, "INPUT_RADIAL_MENU_SLOT_NAV_NEXT_ALTERNATE"},
    {0x93D6723Fu, "INPUT_RADIAL_MENU_SLOT_NAV_PREV"},
    {0xD33B28BEu, "INPUT_RADIAL_MENU_SLOT_NAV_PREV_ALTERNATE"},
    {0xF9FA6BC8u, "INPUT_RADIO_WHEEL_LR"},
    {0x14C7291Du, "INPUT_RADIO_WHEEL_UD"},
    {0x49AC1263u, "INPUT_RAPPEL_JUMP"},
    {0x43295289u, "INPUT_RAPPEL_LONG_JUMP"},
    {0x8CABB45Du, "INPUT_RAPPEL_SMASH_WINDOW"},
    {0x51AA7A35u, "INPUT_REGULAR_RADAR"},
    {0xE30CD707u, "INPUT_RELOAD"},
    {0x93776CAEu, "INPUT_REPLAY_ACTION_REPLAY_CANCEL"},
    {0xD9961107u, "INPUT_REPLAY_ACTION_REPLAY_START"},
    {0x323AA450u, "INPUT_REPLAY_ADVANCE"},
    {0x088C7CD4u, "INPUT_REPLAY_BACK"},
    {0xA1FE9E2Au, "INPUT_REPLAY_CAMERADOWN"},
    {0x749EFF0Cu, "INPUT_REPLAY_CAMERAUP"},
    {0xF6734E42u, "INPUT_REPLAY_CLIP_DELETE"},
    {0xD88B47E7u, "INPUT_REPLAY_CTRL"},
    {0x5C220959u, "INPUT_REPLAY_CYCLEMARKERLEFT"},
    {0xC69AE799u, "INPUT_REPLAY_CYCLEMARKERRIGHT"},
    {0x4EF75BBDu, "INPUT_REPLAY_ENDPOINT"},
    {0x609A27E8u, "INPUT_REPLAY_FFWD"},
    {0x2B88D701u, "INPUT_REPLAY_FOVDECREASE"},
    {0x5925A10Du, "INPUT_REPLAY_FOVINCREASE"},
    {0x7E479C7Bu, "INPUT_REPLAY_HIDEHUD"},
    {0xC7D2C51Bu, "INPUT_REPLAY_MARKER_DELETE"},
    {0xF7C6DA28u, "INPUT_REPLAY_NEWMARKER"},
    {0x083137B2u, "INPUT_REPLAY_PAUSE"},
    {0x58AC1355u, "INPUT_REPLAY_PREVIEW"},
    {0x79022218u, "INPUT_REPLAY_PREVIEW_AUDIO"},
    {0xAD9A9C7Cu, "INPUT_REPLAY_RECORD"},
    {0xFD28D0F4u, "INPUT_REPLAY_RECORDING_START"},
    {0xDB16E702u, "INPUT_REPLAY_RECORDING_STOP"},
    {0x81B8BC9Du, "INPUT_REPLAY_RESTART"},
    {0xC1339A31u, "INPUT_REPLAY_REWIND"},
    {0xEBC60685u, "INPUT_REPLAY_SAVE"},
    {0xEFEC8FDEu, "INPUT_REPLAY_SAVE_SNAPSHOT"},
    {0x567FAF34u, "INPUT_REPLAY_SCREENSHOT"},
    {0xEBA2A41Eu, "INPUT_REPLAY_SHOWHOTKEY"},
    {0x5DAFACCFu, "INPUT_REPLAY_STARTPOINT"},
    {0xDCA6978Eu, "INPUT_REPLAY_START_STOP_RECORDING"},
    {0x8991A70Bu, "INPUT_REPLAY_START_STOP_RECORDING_SECONDARY"},
    {0x4146A033u, "INPUT_REPLAY_TIMELINE_DUPLICATE_CLIP"},
    {0xD2454F90u, "INPUT_REPLAY_TIMELINE_PICKUP_CLIP"},
    {0x60726F50u, "INPUT_REPLAY_TIMELINE_PLACE_CLIP"},
    {0x65D70E9Du, "INPUT_REPLAY_TIMELINE_SAVE"},
    {0xE3FB91B3u, "INPUT_REPLAY_TOGGLETIME"},
    {0xC8A1DE20u, "INPUT_REPLAY_TOGGLETIPS"},
    {0xF8629909u, "INPUT_REPLAY_TOGGLE_TIMELINE"},
    {0x561A3387u, "INPUT_REPLAY_TOOLS"},
    {0xCF8A4ECAu, "INPUT_REVEAL_HUD"},
    {0x43F2959Cu, "INPUT_REVIVE"},
    {0x5B3AF9E3u, "INPUT_SAVE_REPLAY_CLIP"},
    {0xF1111E4Au, "INPUT_SCRIPTED_FLY_LR"},
    {0xAEB4B1DEu, "INPUT_SCRIPTED_FLY_UD"},
    {0x9C5E030Cu, "INPUT_SCRIPTED_FLY_ZDOWN"},
    {0x639B9FC9u, "INPUT_SCRIPTED_FLY_ZUP"},
    {0xE624C062u, "INPUT_SCRIPT_LB"},
    {0x1F8EEF84u, "INPUT_SCRIPT_LEFT_AXIS_X"},
    {0x5418D8ABu, "INPUT_SCRIPT_LEFT_AXIS_Y"},
    {0xAADDC975u, "INPUT_SCRIPT_LS"},
    {0x2B314A1Eu, "INPUT_SCRIPT_LT"},
    {0xB1DA5574u, "INPUT_SCRIPT_PAD_DOWN"},
    {0x1AF81D9Eu, "INPUT_SCRIPT_PAD_LEFT"},
    {0x82A9B758u, "INPUT_SCRIPT_PAD_RIGHT"},
    {0x0DC15ADDu, "INPUT_SCRIPT_PAD_UP"},
    {0x91E9231Cu, "INPUT_SCRIPT_RB"},
    {0x37933367u, "INPUT_SCRIPT_RDOWN"},
    {0xA6B769E9u, "INPUT_SCRIPT_RIGHT_AXIS_X"},
    {0x27A5EBC0u, "INPUT_SCRIPT_RIGHT_AXIS_Y"},
    {0xA4DB0458u, "INPUT_SCRIPT_RLEFT"},
    {0x22A3B800u, "INPUT_SCRIPT_RRIGHT"},
    {0xD04E9FE2u, "INPUT_SCRIPT_RS"},
    {0x26E9CD17u, "INPUT_SCRIPT_RT"},
    {0x771D6E13u, "INPUT_SCRIPT_RUP"},
    {0xC8722109u, "INPUT_SCRIPT_SELECT"},
    {0x1F6D95E5u, "INPUT_SELECT_ITEM_WHEEL"},
    {0xD0842EDFu, "INPUT_SELECT_NEXT_WEAPON"},
    {0x77E56FB3u, "INPUT_SELECT_NEXT_WHEEL"},
    {0xF78D7337u, "INPUT_SELECT_PREV_WEAPON"},
    {0x1CE6D9EBu, "INPUT_SELECT_QUICKSELECT_DUALWIELD"},
    {0xAB62E997u, "INPUT_SELECT_QUICKSELECT_MELEE_NO_UNARMED"},
    {0x42385422u, "INPUT_SELECT_QUICKSELECT_PRIMARY_LONGARM"},
    {0xA1FDE2A6u, "INPUT_SELECT_QUICKSELECT_SECONDARY_LONGARM"},
    {0xE6F612E4u, "INPUT_SELECT_QUICKSELECT_SIDEARMS_LEFT"},
    {0x4F49CC4Cu, "INPUT_SELECT_QUICKSELECT_SIDEARMS_RIGHT"},
    {0xB03A913Bu, "INPUT_SELECT_QUICKSELECT_THROWN"},
    {0x8F9F9E58u, "INPUT_SELECT_QUICKSELECT_UNARMED"},
    {0x0F39B3D4u, "INPUT_SELECT_RADAR_MODE"},
    {0x05EEA9D0u, "INPUT_SELECT_WEAPON_AUTO_RIFLE"},
    {0x184960E3u, "INPUT_SELECT_WEAPON_HANDGUN"},
    {0x3D1675C3u, "INPUT_SELECT_WEAPON_HEAVY"},
    {0x109E6852u, "INPUT_SELECT_WEAPON_MELEE"},
    {0x76D3EA05u, "INPUT_SELECT_WEAPON_SHOTGUN"},
    {0xCEF1BB48u, "INPUT_SELECT_WEAPON_SMG"},
    {0x96C61FDFu, "INPUT_SELECT_WEAPON_SNIPER"},
    {0xC41ECEF8u, "INPUT_SELECT_WEAPON_SPECIAL"},
    {0x1F6EEB0Fu, "INPUT_SELECT_WEAPON_UNARMED"},
    {0xD3ECF82Fu, "INPUT_SHOP_BOUNTY"},
    {0xDFF812F9u, "INPUT_SHOP_BUY"},
    {0x90FA19ABu, "INPUT_SHOP_CHANGE_CURRENCY"},
    {0x5E723D8Cu, "INPUT_SHOP_INSPECT"},
    {0xCBBCB0CBu, "INPUT_SHOP_MENU_LEFT"},
    {0x69723D06u, "INPUT_SHOP_MENU_RIGHT"},
    {0x31DD5833u, "INPUT_SHOP_MENU_STICK_LEFT"},
    {0x3F8D1351u, "INPUT_SHOP_MENU_STICK_RIGHT"},
    {0x6D1319BEu, "INPUT_SHOP_SELL"},
    {0xEA150E72u, "INPUT_SHOP_SPECIAL"},
    {0x5FEF1B6Du, "INPUT_SIMPLE_RADAR"},
    {0xCDC4E4E9u, "INPUT_SKIP_CUTSCENE"},
    {0x7ABC6A66u, "INPUT_SNIPER_ZOOM"},
    {0xE4568AA1u, "INPUT_SNIPER_ZOOM_IN"},
    {0x3A9897C1u, "INPUT_SNIPER_ZOOM_IN_ALTERNATE"},
    {0xA5BDCD3Cu, "INPUT_SNIPER_ZOOM_IN_ONLY"},
    {0x6BE9C207u, "INPUT_SNIPER_ZOOM_IN_SECONDARY"},
    {0xE40CE39Eu, "INPUT_SNIPER_ZOOM_OUT"},
    {0xBC820489u, "INPUT_SNIPER_ZOOM_OUT_ALTERNATE"},
    {0x430593AAu, "INPUT_SNIPER_ZOOM_OUT_ONLY"},
    {0x8A7B8833u, "INPUT_SNIPER_ZOOM_OUT_SECONDARY"},
    {0xCEE12B50u, "INPUT_SPECIAL_ABILITY"},
    {0x1ECA87D4u, "INPUT_SPECIAL_ABILITY_ACTION"},
    {0x52E60A8Bu, "INPUT_SPECIAL_ABILITY_PC"},
    {0x8FFC75D6u, "INPUT_SPRINT"},
    {0x7914A3DDu, "INPUT_STOP_LEADING_ANIMAL"},
    {0xDB8D69B8u, "INPUT_SURRENDER"},
    {0x9EFB5650u, "INPUT_SWITCH_CAMERA"},
    {0x970EED9Eu, "INPUT_SWITCH_CHARACTER"},
    {0xEED15F18u, "INPUT_SWITCH_FIRING_MODE"},
    {0x827E9EE8u, "INPUT_SWITCH_SHOULDER"},
    {0x7DCA9C75u, "INPUT_TALK"},
    {0xB238FE0Bu, "INPUT_TOGGLE_HOLSTER"},
    {0x3076E97Cu, "INPUT_TOGGLE_WEAPON_SCOPE"},
    {0x3E99917Eu, "INPUT_VEHICLE_MELEE"},
    {0xA1FDBCC0u, "INPUT_VEHICLE_RESET"},
    {0x5B9FD4E2u, "INPUT_VEH_ACCELERATE"},
    {0xD7CAFCEFu, "INPUT_VEH_AIM"},
    {0xF4330038u, "INPUT_VEH_ATTACK"},
    {0xB341E812u, "INPUT_VEH_BOAT_ACCELERATE"},
    {0x92F5F01Eu, "INPUT_VEH_BOAT_AIM"},
    {0x6866FA3Au, "INPUT_VEH_BOAT_ATTACK"},
    {0x428D5F39u, "INPUT_VEH_BOAT_BRAKE"},
    {0x5BED7C91u, "INPUT_VEH_BOAT_TURN_LEFT_ONLY"},
    {0xD8DFCAB3u, "INPUT_VEH_BOAT_TURN_LR"},
    {0xF9780DFBu, "INPUT_VEH_BOAT_TURN_RIGHT_ONLY"},
    {0x6E1F639Bu, "INPUT_VEH_BRAKE"},
    {0xB9F544B0u, "INPUT_VEH_CAR_ACCELERATE"},
    {0x6777B840u, "INPUT_VEH_CAR_AIM"},
    {0x5572F386u, "INPUT_VEH_CAR_ATTACK"},
    {0xD1887B3Fu, "INPUT_VEH_CAR_BRAKE"},
    {0x07D1654Cu, "INPUT_VEH_CAR_TURN_LEFT_ONLY"},
    {0x3BD38D43u, "INPUT_VEH_CAR_TURN_LR"},
    {0x6E3C3649u, "INPUT_VEH_CAR_TURN_RIGHT_ONLY"},
    {0xB006F331u, "INPUT_VEH_DETACH"},
    {0xE99D2B05u, "INPUT_VEH_DRAFT_ACCELERATE"},
    {0xBDD5830Du, "INPUT_VEH_DRAFT_AIM"},
    {0xF40AB198u, "INPUT_VEH_DRAFT_ATTACK"},
    {0xD648E48Du, "INPUT_VEH_DRAFT_BRAKE"},
    {0x25493EB3u, "INPUT_VEH_DRAFT_MOVE_DOWN_ONLY"},
    {0x23595CEAu, "INPUT_VEH_DRAFT_MOVE_UD"},
    {0x29A5E51Eu, "INPUT_VEH_DRAFT_MOVE_UP_ONLY"},
    {0x70B87844u, "INPUT_VEH_DRAFT_SWITCH_DRIVERS"},
    {0x198AFC64u, "INPUT_VEH_DRAFT_TURN_LEFT_ONLY"},
    {0xA7DFAE8Au, "INPUT_VEH_DRAFT_TURN_LR"},
    {0x5E371EA7u, "INPUT_VEH_DRAFT_TURN_RIGHT_ONLY"},
    {0xA2117C9Au, "INPUT_VEH_DRIVE_LOOK"},
    {0x55AC04E5u, "INPUT_VEH_DRIVE_LOOK2"},
    {0xC61611E6u, "INPUT_VEH_DROP_PROJECTILE"},
    {0x5B3690F2u, "INPUT_VEH_DUCK"},
    {0xFEFAB9B4u, "INPUT_VEH_EXIT"},
    {0x1D71D7AAu, "INPUT_VEH_FLY_ATTACK"},
    {0x2FBA3F0Bu, "INPUT_VEH_FLY_ATTACK_CAMERA"},
    {0x378A10F7u, "INPUT_VEH_FLY_DUCK"},
    {0x6C9810A5u, "INPUT_VEH_FLY_MOUSE_CONTROL_OVERRIDE"},
    {0x0F4E369Fu, "INPUT_VEH_FLY_PITCH_DOWN_ONLY"},
    {0xE67E1E57u, "INPUT_VEH_FLY_PITCH_UD"},
    {0x6280BA1Au, "INPUT_VEH_FLY_PITCH_UP_ONLY"},
    {0x56F84EA0u, "INPUT_VEH_FLY_ROLL_LEFT_ONLY"},
    {0x3C8AB570u, "INPUT_VEH_FLY_ROLL_LR"},
    {0x876B3361u, "INPUT_VEH_FLY_ROLL_RIGHT_ONLY"},
    {0x24E94299u, "INPUT_VEH_FLY_SELECT_NEXT_WEAPON"},
    {0xC0D874E5u, "INPUT_VEH_FLY_SELECT_PREV_WEAPON"},
    {0x307FC4C1u, "INPUT_VEH_FLY_SELECT_TARGET_LEFT"},
    {0x52F25C96u, "INPUT_VEH_FLY_SELECT_TARGET_RIGHT"},
    {0x084DFF95u, "INPUT_VEH_FLY_THROTTLE_DOWN"},
    {0x7232BAB3u, "INPUT_VEH_FLY_THROTTLE_UP"},
    {0xFE0FE518u, "INPUT_VEH_FLY_UNDERCARRIAGE"},
    {0xE3238029u, "INPUT_VEH_FLY_VERTICAL_FLIGHT_MODE"},
    {0x31589AD1u, "INPUT_VEH_FLY_YAW_LEFT"},
    {0xBD143FC6u, "INPUT_VEH_FLY_YAW_RIGHT"},
    {0xB985AA5Eu, "INPUT_VEH_GRAPPLING_HOOK"},
    {0x4F363F57u, "INPUT_VEH_GUN_DOWN"},
    {0x69DBDAC6u, "INPUT_VEH_GUN_LEFT"},
    {0xB6F3E4FEu, "INPUT_VEH_GUN_LR"},
    {0x01BBDA09u, "INPUT_VEH_GUN_RIGHT"},
    {0x482560EEu, "INPUT_VEH_GUN_UD"},
    {0x2D2DAB0Bu, "INPUT_VEH_GUN_UP"},
    {0x65D24C98u, "INPUT_VEH_HANDBRAKE"},
    {0xFF3626FCu, "INPUT_VEH_HANDCART_ACCELERATE"},
    {0x2D79D80Au, "INPUT_VEH_HANDCART_BRAKE"},
    {0xF1301666u, "INPUT_VEH_HEADLIGHT"},
    {0x63A0D258u, "INPUT_VEH_HORN"},
    {0xAA56B926u, "INPUT_VEH_JUMP"},
    {0x38247E10u, "INPUT_VEH_LOOK_LEFT"},
    {0x9A9EE626u, "INPUT_VEH_LOOK_RIGHT"},
    {0x39CCABD5u, "INPUT_VEH_MOUSE_CONTROL_OVERRIDE"},
    {0x18721B67u, "INPUT_VEH_MOVE_DOWN"},
    {0x16D73E1Du, "INPUT_VEH_MOVE_DOWN_ONLY"},
    {0x0CDB9E99u, "INPUT_VEH_MOVE_LEFT"},
    {0x9DF54706u, "INPUT_VEH_MOVE_LEFT_ONLY"},
    {0xF1E2852Cu, "INPUT_VEH_MOVE_LR"},
    {0xCC93F028u, "INPUT_VEH_MOVE_RIGHT"},
    {0x97A8FD98u, "INPUT_VEH_MOVE_RIGHT_ONLY"},
    {0x8A81C00Cu, "INPUT_VEH_MOVE_UD"},
    {0x2BD502E0u, "INPUT_VEH_MOVE_UP"},
    {0xDEBD7EF6u, "INPUT_VEH_MOVE_UP_ONLY"},
    {0x22E0F7E7u, "INPUT_VEH_NEXT_RADIO"},
    {0xF7FA2DDCu, "INPUT_VEH_NEXT_RADIO_TRACK"},
    {0xEE2804D0u, "INPUT_VEH_PASSENGER_AIM"},
    {0x27AD4433u, "INPUT_VEH_PASSENGER_ATTACK"},
    {0x9785CE13u, "INPUT_VEH_PREV_RADIO"},
    {0x0A94C4FFu, "INPUT_VEH_PREV_RADIO_TRACK"},
    {0x585E942Du, "INPUT_VEH_PUSHBIKE_FRONT_BRAKE"},
    {0xFD8D64A7u, "INPUT_VEH_PUSHBIKE_PEDAL"},
    {0xF8CBAFB5u, "INPUT_VEH_PUSHBIKE_REAR_BRAKE"},
    {0xF03EE151u, "INPUT_VEH_PUSHBIKE_SPRINT"},
    {0x4915AC0Au, "INPUT_VEH_RADIO_WHEEL"},
    {0xF3C8C00Au, "INPUT_VEH_RAPPEL"},
    {0xE3B41DAEu, "INPUT_VEH_RELOAD"},
    {0x3E7CF9A4u, "INPUT_VEH_ROOF"},
    {0x889A626Fu, "INPUT_VEH_SELECT_NEXT_WEAPON"},
    {0x0C97BAC7u, "INPUT_VEH_SELECT_PREV_WEAPON"},
    {0xC7083798u, "INPUT_VEH_SHUFFLE"},
    {0x642DE054u, "INPUT_VEH_SLOWMO_DOWN_ONLY"},
    {0xF1F9CD26u, "INPUT_VEH_SLOWMO_UD"},
    {0x2B981F4Fu, "INPUT_VEH_SLOWMO_UP_ONLY"},
    {0x493919DBu, "INPUT_VEH_SPECIAL"},
    {0x5EC33578u, "INPUT_VEH_SPECIAL_ABILITY_FRANKLIN"},
    {0x4AA1560Eu, "INPUT_VEH_STUNT_UD"},
    {0xD7991F74u, "INPUT_VEH_SUB_ASCEND"},
    {0x7D51DE24u, "INPUT_VEH_SUB_DESCEND"},
    {0x2CAF327Eu, "INPUT_VEH_SUB_MOUSE_CONTROL_OVERRIDE"},
    {0xBA2D22AAu, "INPUT_VEH_SUB_PITCH_DOWN_ONLY"},
    {0x469CE271u, "INPUT_VEH_SUB_PITCH_UD"},
    {0xF9EF072Au, "INPUT_VEH_SUB_PITCH_UP_ONLY"},
    {0xF5B2CEFBu, "INPUT_VEH_SUB_THROTTLE_DOWN"},
    {0xD28C446Fu, "INPUT_VEH_SUB_THROTTLE_UP"},
    {0x64214D49u, "INPUT_VEH_SUB_TURN_HARD_LEFT"},
    {0xA44C0F83u, "INPUT_VEH_SUB_TURN_HARD_RIGHT"},
    {0x44E7E093u, "INPUT_VEH_SUB_TURN_LEFT_ONLY"},
    {0x627C4619u, "INPUT_VEH_SUB_TURN_LR"},
    {0xE78A5A3Cu, "INPUT_VEH_SUB_TURN_RIGHT_ONLY"},
    {0xC2B9058Au, "INPUT_VEH_TRANSITION"},
    {0x739D6261u, "INPUT_VEH_TRAVERSAL"},
    {0x5E2D66CDu, "INPUT_VIEWFINDER_ENTER"},
    {0x1F65AE1Cu, "INPUT_VIEWFINDER_TAKE_PHOTO"},
    {0xC511543Bu, "INPUT_WEAPON_INSPECT_ZOOM"},
    {0x733901F3u, "INPUT_WEAPON_SPECIAL"},
    {0x50BA1A77u, "INPUT_WEAPON_SPECIAL_TWO"},
    {0x2417F471u, "UNDEFINED_INPUT"},
    {0x3CBF361Cu, "drequan_enter_security3"},
};
const char* InputNameOf(std::uint32_t h) {
    for (const auto& i : kInputNames) if (i.hash == h) return i.name;
    return nullptr;
}
std::mutex g_armsEvMutex;
std::string g_armsEv[4];
int g_armsEvNext = 0;
void ArmsEvent(const char* text) {
    std::lock_guard<std::mutex> l(g_armsEvMutex);
    g_armsEv[g_armsEvNext++ % 4] = text;
}
std::uint32_t g_armsInputs[256] = {};
std::atomic<int> g_armsCount{0};
void (*g_origDca)(void*) = nullptr;
void (*g_origDpf)(void*) = nullptr;
bool g_armsHooked = false, g_armsFailed = false;
void DcaDetour(void* ctx) {
    if (g_armsOn.load(std::memory_order_relaxed)) {
        auto* args = *static_cast<std::uint64_t**>(ctx);
        if (args) {
            const auto input = static_cast<std::uint32_t>(args[1]);
            const int n = g_armsCount.load(std::memory_order_acquire);
            bool ours = false;
            for (int i = 0; i < n && !ours; ++i) ours = g_armsInputs[i] == input;
            static std::uint32_t seen[200] = {};
            static std::atomic<int> nSeen{0};
            bool known = false;
            const int have = nSeen.load(std::memory_order_acquire);
            for (int i = 0; i < have && !known; ++i) known = seen[i] == input;
            if (!known && have < 200) {
                seen[have] = input;
                nSeen.store(have + 1, std::memory_order_release);
                const char* nm = InputNameOf(input);
                SHVI_LOG("weapons anywhere: a script disabled input 0x%08X %s (pad %u)%s", input, nm ? nm : "(name not known)",
                         static_cast<std::uint32_t>(args[0]), ours ? ": ignored" : "");
                char ev[96];
                std::snprintf(ev, sizeof(ev), "%s %s", ours ? "kept on" : "OFF", nm ? nm + (std::strncmp(nm, "INPUT_", 6) ? 0 : 6) : "?");
                ArmsEvent(ev);
            }
            if (ours) return;
        }
    }
    g_origDca(ctx);
}
void DpfDetour(void* ctx) {
    if (g_armsOn.load(std::memory_order_relaxed)) return;
    g_origDpf(ctx);
}
void (*g_origSpcf)(void*) = nullptr;
std::atomic<std::uint64_t> g_armsPlayer0{0}, g_armsPlayer1{0};
std::atomic<std::uint8_t> g_flagSeen[1024] = {};
bool g_flagBlock[1024] = {};
void SpcfDetour(void* ctx) {
    if (g_armsOn.load(std::memory_order_relaxed)) {
        auto* args = *static_cast<std::uint64_t**>(ctx);
        if (args && args[0] == g_armsPlayer0.load(std::memory_order_relaxed) && args[1] == g_armsPlayer1.load(std::memory_order_relaxed)) {
            const auto flag = static_cast<std::uint32_t>(args[2]);
            const bool value = static_cast<std::uint32_t>(args[3]) != 0;
            if (flag < 1024) {
                const std::uint8_t bit = value ? 1 : 2;
                if (!(g_flagSeen[flag].fetch_or(bit) & bit))
                    SHVI_LOG("weapons anywhere: a script set player ped flag %u %s%s", flag, value ? "ON" : "off",
                             value && g_flagBlock[flag] ? " (blocked)" : "");
                char ev[64];
                std::snprintf(ev, sizeof(ev), "flag %u %s%s", flag, value ? "ON" : "off", value && g_flagBlock[flag] ? " blocked" : "");
                ArmsEvent(ev);
                if (value && g_flagBlock[flag]) return;
            }
        }
    }
    g_origSpcf(ctx);
}
void (*g_origHide)(void*) = nullptr;
std::atomic<int> g_hideSeen{0}, g_hideBlocked{0};
std::atomic<unsigned long long> g_hideAllowUntil{0};
extern "C" __declspec(dllexport) void __cdecl shvi_weapons_anywhere_allow_hide(unsigned ms) { g_hideAllowUntil.store(GetTickCount64() + ms); }
void HideDetour(void* ctx) {
    auto* args = *static_cast<std::uint64_t**>(ctx);
    if (args && args[0] == g_armsPlayer0.load(std::memory_order_relaxed) && args[1] == g_armsPlayer1.load(std::memory_order_relaxed)) {
        const bool block = g_armsOn.load(std::memory_order_relaxed) != 0 && GetTickCount64() >= g_hideAllowUntil.load(std::memory_order_relaxed);
        const int n = g_hideSeen.fetch_add(1);
        if (n < 60)
            SHVI_LOG("weapons anywhere: a script called _HIDE_PED_WEAPONS on the player (int %d, bool %d)%s", static_cast<int>(args[2]),
                     static_cast<int>(args[3] & 0xFF), block ? ": skipped" : "");
        char ev[64];
        std::snprintf(ev, sizeof(ev), "HIDE_WEAPONS %d,%d%s", static_cast<int>(args[2]), static_cast<int>(args[3] & 0xFF), block ? " blocked" : "");
        ArmsEvent(ev);
        if (block) {
            g_hideBlocked.fetch_add(1);
            return;
        }
    }
    g_origHide(ctx);
}
void (*g_origFocus)(void*) = nullptr;
std::atomic<int> g_focusSeen{0};
void FocusDetour(void* ctx) {
    if (g_armsOn.load(std::memory_order_relaxed)) {
        auto* args = *static_cast<std::uint64_t**>(ctx);
        const int n = g_focusSeen.fetch_add(1);
        if (n < 20)
            SHVI_LOG("weapons anywhere: a script asked to disable player actions (focus preset, player %u, mask 0x%X): skipped",
                     args ? static_cast<unsigned>(args[0] & 0xFF) : 0u, args ? static_cast<unsigned>(args[1]) : 0u);
        if (n < 400) ArmsEvent("FOCUS PRESET blocked");
        return;
    }
    g_origFocus(ctx);
}
constexpr int kWatchMax = 2048;
void (*g_watchOrig[kWatchMax])(void*) = {};
std::string g_watchName[kWatchMax];
int g_watchCells[kWatchMax] = {};
std::atomic<int> g_watchPer[kWatchMax] = {};
std::atomic<int> g_watchTotal{0};
std::mutex g_watchMutex;
std::unordered_set<std::uint64_t> g_watchSeen;
void WatchSeen(int i, void* ctx) {
    if (g_watchTotal.load(std::memory_order_relaxed) >= 30000 || g_watchPer[i].load(std::memory_order_relaxed) >= 4) return;
    auto* args = *static_cast<std::uint64_t**>(ctx);
    const int cells = g_watchCells[i] < 8 ? g_watchCells[i] : 8;
    std::uint64_t h = 1469598103934665603ull ^ static_cast<std::uint64_t>(i);
    for (int k = 0; args && k < cells; ++k) h = (h ^ args[k]) * 1099511628211ull;
    {
        std::lock_guard<std::mutex> l(g_watchMutex);
        if (!g_watchSeen.insert(h).second) return;
    }
    g_watchPer[i].fetch_add(1);
    g_watchTotal.fetch_add(1);
    char vals[200] = {};
    int at = 0;
    for (int k = 0; args && k < cells && at < 180; ++k)
        at += std::snprintf(vals + at, sizeof(vals) - at, "%s0x%llX", k ? ", " : "", static_cast<unsigned long long>(args[k]));
    const bool player = args && cells >= 2 && args[0] == g_armsPlayer0.load(std::memory_order_relaxed) &&
                        args[1] == g_armsPlayer1.load(std::memory_order_relaxed);
    SHVI_LOG("watch: %s(%s)%s", g_watchName[i].c_str(), vals, player ? " PLAYER" : "");
}
template <int I>
void WatchDetour(void* ctx) {
    WatchSeen(I, ctx);
    g_watchOrig[I](ctx);
}
using WatchFn = void (*)(void*);
template <int... Is>
constexpr std::array<WatchFn, sizeof...(Is)> MakeWatchDetours(std::integer_sequence<int, Is...>) {
    return {&WatchDetour<Is>...};
}
constexpr auto kWatchDetours = MakeWatchDetours(std::make_integer_sequence<int, kWatchMax>{});
void InstallWatch(std::uint8_t* base) {
    char path[MAX_PATH] = {};
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&InstallWatch), &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    std::string file(path);
    file = file.substr(0, file.find_last_of("\\/") + 1) + "watch_natives.txt";
    FILE* f = std::fopen(file.c_str(), "r");
    if (!f) return;
    int n = 0, bad = 0;
    char line[256];
    while (n < kWatchMax && std::fgets(line, sizeof(line), f)) {
        if (line[0] == '#') continue;
        char name[128];
        unsigned long long rva = 0, id = 0;
        int cells = 0;
        if (std::sscanf(line, "%127s %llx %llx %d", name, &rva, &id, &cells) < 3) continue;
        if (rva + 64 > g_titleSize) { ++bad; continue; }
        auto hid = shvi::gta6::script::HandlerId(base + rva, g_titleSize - rva < 4096 ? g_titleSize - rva : 4096);
        if (!hid || *hid != id) { ++bad; continue; }
        g_watchName[n] = name;
        g_watchCells[n] = cells;
        if (MH_CreateHook(base + rva, reinterpret_cast<void*>(kWatchDetours[n]), reinterpret_cast<void**>(&g_watchOrig[n])) != MH_OK ||
            MH_QueueEnableHook(base + rva) != MH_OK) {
            ++bad;
            continue;
        }
        ++n;
    }
    std::fclose(f);
    if (n && MH_ApplyQueued() != MH_OK) SHVI_LOG("watch: applying the queued hooks failed");
    SHVI_LOG("watch: %d natives hooked, %d skipped (not where the table says, or already hooked), from %s", n, bad, file.c_str());
}
void LoadFlagBlocks() {
    char path[MAX_PATH] = {};
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&LoadFlagBlocks), &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    std::string file(path);
    file = file.substr(0, file.find_last_of("\\/") + 1) + "weapons_anywhere_flags.txt";
    FILE* f = std::fopen(file.c_str(), "r");
    if (!f) return;
    int n = 0, v = 0;
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == '#') continue;
        for (char* t = std::strtok(line, " ,;\t\r\n"); t; t = std::strtok(nullptr, " ,;\t\r\n"))
            if (std::sscanf(t, "%d", &v) == 1 && v >= 0 && v < 1024) g_flagBlock[v] = true, ++n;
    }
    std::fclose(f);
    SHVI_LOG("weapons anywhere: %d ped flags blocked from %s", n, file.c_str());
}
bool HookArms() {
    if (!g_titleBase) return false;
    struct One { std::uint32_t rva; std::uint64_t id; void* detour; void (**orig)(void*); const char* name; };
    const One hooks[] = {
        {0x4BC94F0, 0xF863094301664992ull, reinterpret_cast<void*>(&DcaDetour), &g_origDca, "DISABLE_CONTROL_ACTION"},
        {0x44FE3D0, 0x2A060376D68F6D60ull, reinterpret_cast<void*>(&DpfDetour), &g_origDpf, "DISABLE_PLAYER_FIRING"},
    };
    const auto base = reinterpret_cast<std::uint8_t*>(g_titleBase);
    for (const One& h : hooks) {
        const std::size_t avail = g_titleSize - h.rva < 4096 ? g_titleSize - h.rva : 4096;
        if (h.rva + 64 > g_titleSize) return false;
        auto id = shvi::gta6::script::HandlerId(base + h.rva, avail);
        if (!id || *id != h.id) {
            SHVI_LOG("weapons anywhere: %s is not where the table says (another game build?): not hooked", h.name);
            return false;
        }
    }
    MH_Initialize();
    for (const One& h : hooks) {
        void* target = base + h.rva;
        if (MH_CreateHook(target, h.detour, reinterpret_cast<void**>(h.orig)) != MH_OK || MH_QueueEnableHook(target) != MH_OK) {
            SHVI_LOG("weapons anywhere: could not hook %s", h.name);
            return false;
        }
    }
    SHVI_LOG("weapons anywhere: the game's DISABLE_CONTROL_ACTION and DISABLE_PLAYER_FIRING are filtered while it is on");
    constexpr std::uint32_t kSpcf = 0x4BD8670;
    auto id = kSpcf + 64 <= g_titleSize ? shvi::gta6::script::HandlerId(base + kSpcf, g_titleSize - kSpcf < 4096 ? g_titleSize - kSpcf : 4096)
                                        : std::nullopt;
    if (id && *id == 0x40BE3B9CE6EC01B3ull) {
        LoadFlagBlocks();
        if (MH_CreateHook(base + kSpcf, reinterpret_cast<void*>(&SpcfDetour), reinterpret_cast<void**>(&g_origSpcf)) == MH_OK &&
            MH_QueueEnableHook(base + kSpcf) == MH_OK)
            SHVI_LOG("weapons anywhere: SET_PED_CONFIG_FLAG on the player is watched");
    } else {
        SHVI_LOG("weapons anywhere: SET_PED_CONFIG_FLAG is not where the table says: ped flags not watched");
    }
    constexpr std::uint32_t kHide = 0x4A885A0;
    auto hid = kHide + 64 <= g_titleSize ? shvi::gta6::script::HandlerId(base + kHide, g_titleSize - kHide < 4096 ? g_titleSize - kHide : 4096)
                                         : std::nullopt;
    if (!hid || *hid != 0x21C39C1303337791ull)
        SHVI_LOG("weapons anywhere: _HIDE_PED_WEAPONS is not where the table says: not watched");
    else if (MH_CreateHook(base + kHide, reinterpret_cast<void*>(&HideDetour), reinterpret_cast<void**>(&g_origHide)) == MH_OK &&
             MH_QueueEnableHook(base + kHide) == MH_OK)
        SHVI_LOG("weapons anywhere: _HIDE_PED_WEAPONS on the player is watched");
    else
        SHVI_LOG("weapons anywhere: _HIDE_PED_WEAPONS could not be hooked");
    constexpr std::uint32_t kFocus = 0x44FE410;
    auto fid = kFocus + 64 <= g_titleSize ? shvi::gta6::script::HandlerId(base + kFocus, g_titleSize - kFocus < 4096 ? g_titleSize - kFocus : 4096)
                                          : std::nullopt;
    if (!fid || *fid != 0xBDA0EE0E3985B6EFull)
        SHVI_LOG("weapons anywhere: the focus preset native is not where the table says: not blocked");
    else if (MH_CreateHook(base + kFocus, reinterpret_cast<void*>(&FocusDetour), reinterpret_cast<void**>(&g_origFocus)) == MH_OK &&
             MH_QueueEnableHook(base + kFocus) == MH_OK)
        SHVI_LOG("weapons anywhere: the scripts' player action disable (focus preset) is blocked while on");
    else
        SHVI_LOG("weapons anywhere: the focus preset native could not be hooked");
    if (MH_ApplyQueued() != MH_OK) {
        SHVI_LOG("weapons anywhere: the hooks could not be switched on");
        return false;
    }
    InstallWatch(base);
    return true;
}
}

extern "C" __declspec(dllexport) void __cdecl shvi_trace_begin(const char* label) {
    shvi::g_traceN = 0;
    shvi::g_traceOn = true;
    SHVI_LOG("trace: %s", label ? label : "(feature)");
}
extern "C" __declspec(dllexport) int __cdecl shvi_trace_end(void* out, int max) {
    shvi::g_traceOn = false;
    if (out && max > 0) {
        const int n = shvi::g_traceN < shvi::kTraceMax ? shvi::g_traceN : shvi::kTraceMax;
        std::memcpy(out, shvi::g_trace, sizeof(shvi::TraceRec) * static_cast<std::size_t>(n < max ? n : max));
    }
    return shvi::g_traceN;
}
extern "C" __declspec(dllexport) int __cdecl shvi_weapons_anywhere_events(char* out, int size) {
    if (!out || size <= 0) return 0;
    std::lock_guard<std::mutex> l(g_armsEvMutex);
    std::string all;
    for (int i = 1; i <= 4; ++i) {
        const std::string& e = g_armsEv[(g_armsEvNext - i + 400) % 4];
        if (e.empty()) continue;
        if (!all.empty()) all += " | ";
        all += e;
    }
    std::snprintf(out, static_cast<std::size_t>(size), "%s", all.c_str());
    return static_cast<int>(all.size());
}
extern "C" __declspec(dllexport) void __cdecl shvi_weapons_anywhere_player(std::uint64_t lo, std::uint64_t hi) {
    g_armsPlayer0.store(lo), g_armsPlayer1.store(hi);
}
extern "C" __declspec(dllexport) int __cdecl shvi_weapons_anywhere(int on, const std::uint32_t* inputs, int count) {
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    if (on) SHVI_LOG("weapons anywhere: asked on (hooked %d, failed before %d)", g_armsHooked ? 1 : 0, g_armsFailed ? 1 : 0);
    if (inputs && count > 0 && g_armsCount.load() == 0) {
        const int n = count < 256 ? count : 256;
        for (int i = 0; i < n; ++i) g_armsInputs[i] = inputs[i];
        g_armsCount.store(n, std::memory_order_release);
    }
    if (on && !g_armsHooked && !g_armsFailed) {
        g_armsHooked = HookArms();
        g_armsFailed = !g_armsHooked;
    }
    g_armsOn.store(on && g_armsHooked ? 1 : 0);
    return g_armsHooked ? 1 : 0;
}
