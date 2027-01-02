#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

#define WIDE2(x) L##x
#define WIDE(x) WIDE2(x)
#ifndef FOLDER
#define FOLDER "vyne"
#define LIST "vyne-loader.txt"
#endif

namespace {
constexpr unsigned kGameSize = 0x0B06D000;
struct TitleInfo { unsigned struct_size, version; void* image_base; unsigned long long image_size; const wchar_t* exe_path; };
HMODULE g_me = nullptr;
unsigned char* g_base = nullptr;
volatile LONG g_ran = 0;
wchar_t g_dir[MAX_PATH], g_exe[MAX_PATH * 2];

void Log(const char* f, ...) {
    char b[1200];
    va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    wchar_t p[MAX_PATH + 32]; swprintf(p, MAX_PATH + 32, L"%ls\\" WIDE(FOLDER) L"-loader.log", g_dir);
    static bool first = true;
    HANDLE h = CreateFileW(p, first ? GENERIC_WRITE : FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, first ? CREATE_ALWAYS : OPEN_ALWAYS, 0, nullptr);
    first = false;
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t; GetLocalTime(&t);
    char l[1300]; int n = snprintf(l, sizeof l, "%02d:%02d:%02d.%03d %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, b);
    DWORD w; WriteFile(h, l, static_cast<DWORD>(n), &w, nullptr); CloseHandle(h);
}
std::wstring Wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n); w.resize(n - 1); return w;
}
std::string Trim(std::string s) {
    const char* ws = " \t\r\n";
    s.erase(0, s.find_first_not_of(ws)); if (const auto e = s.find_last_not_of(ws); e != std::string::npos) s.erase(e + 1); return s;
}
bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
int Call(int(__cdecl* f)(const TitleInfo*), const TitleInfo* i, unsigned* code) {
    __try { return f(i); } __except (*code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void Load(const std::wstring& path) {
    const HMODULE m = LoadLibraryW(path.c_str());
    if (!m) { Log("not loaded (error %lu): %ls", GetLastError(), path.c_str()); return; }
    const auto f = reinterpret_cast<int(__cdecl*)(const TitleInfo*)>(GetProcAddress(m, "victory_on_title_mapped"));
    if (!f) { Log("loaded, no victory_on_title_mapped: %ls", path.c_str()); return; }
    const TitleInfo info{sizeof(TitleInfo), 1, g_base, kGameSize, g_exe};
    unsigned code = 0;
    const int r = Call(f, &info, &code);
    if (code) Log("FAILED with %08X: %ls", code, path.c_str()); else Log("loaded, answer %d: %ls", r, path.c_str());
}

int Boot(int(__cdecl* f)(const wchar_t*), const wchar_t* root, unsigned* code) {
    __try { return f(root); } __except (*code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
void LoadVise(const std::wstring& root) {
    const std::wstring dll = root + L"\\vise_core.dll";
    if (!Exists(dll)) { Log("VISE is not there: %ls", dll.c_str()); return; }
    if (GetModuleHandleW(L"vise_core.dll")) { Log("VISE is loaded already: left alone"); return; }
    const HMODULE m = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) { Log("VISE not loaded (error %lu): %ls", GetLastError(), dll.c_str()); return; }
    const auto f = reinterpret_cast<int(__cdecl*)(const wchar_t*)>(GetProcAddress(m, "vise_core_bootstrap"));
    if (!f) { Log("VISE has no vise_core_bootstrap: %ls", dll.c_str()); return; }
    unsigned code = 0;
    const int r = Boot(f, root.c_str(), &code);
    if (code) Log("VISE FAILED with %08X", code); else Log("VISE started, answer %d: %ls", r, root.c_str());
}

void RunAll() {
    if (InterlockedExchange(&g_ran, 1)) return;

    int n = 0;
    if (wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n)) {
        if (n > 1) GetFullPathNameW(a[1], MAX_PATH * 2, g_exe, nullptr);
        LocalFree(a);
    }
    wchar_t p[MAX_PATH + 32]; swprintf(p, MAX_PATH + 32, L"%ls\\" WIDE(LIST), g_dir);
    FILE* f = nullptr;
    if (_wfopen_s(&f, p, L"rb") || !f) {

        std::wstring bin = g_dir; bin.erase(bin.rfind(L'\\'));
        const std::wstring own = std::wstring(g_dir) + L"\\larp_runtime.dll", keys = bin + L"\\keyboard-mouse\\larp_runtime.dll", menu = bin + L"\\vyne\\VYNE\\shvi_core.dll";
        int found = 0;
        if (Exists(own)) Load(own), ++found; else if (Exists(keys)) Load(keys), ++found;
        // the clothes the installer made from the player's own game: before the menu, and only when both parts are there
        const std::wstring cl = bin + L"\\vyne\\VYNE\\clothes\\";
        std::wstring game = g_exe; if (const auto c = game.find_last_of(L"\\/"); c != std::wstring::npos) game.resize(c);
        if (Exists(cl + L"rpf\\common.rpf") && Exists(cl + L"rpf\\data.rpf") && Exists(cl + L"WardrobeStudioArchives.dll")) {
            if (Exists(game + L"\\pack\\wardrobe000\\setup2.xml")) Load(cl + L"WardrobeStudioArchives.dll");
            else Log("clothes: their pack is not in the game folder: left out");
        }
        if (Exists(menu)) Load(menu), ++found;
        Log(found ? "done" : "nothing to load");
        return;
    }
    std::wstring game, vise;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        std::string s = Trim(line);
        if (s.rfind("\xEF\xBB\xBF", 0) == 0) s.erase(0, 3);
        if (s.empty() || s[0] == '#') continue;
        const auto eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(s.substr(0, eq)); std::string val = Trim(s.substr(eq + 1)), need;
        if (key == "game") { game = Wide(val); swprintf(g_exe, MAX_PATH * 2, L"%ls\\game_scarlett_master.exe", game.c_str()); Log("game folder: %ls%s", game.c_str(), Exists(g_exe) ? "" : " (game_scarlett_master.exe is NOT there)"); continue; }
        if (key == "own") { const std::wstring p2 = std::wstring(g_dir) + L"\\" + Wide(val); if (Exists(p2)) Load(p2); else Log("not there: %ls", p2.c_str()); continue; }
        if (key == "vise" && !game.empty()) { vise = game + L"\\" + Wide(val); continue; }
        if (key != "dll" || game.empty()) continue;
        if (const auto i = val.find(" if "); i != std::string::npos) need = Trim(val.substr(i + 4)), val = Trim(val.substr(0, i));
        if (!need.empty() && !Exists(game + L"\\" + Wide(need))) { Log("left out, %s is not there: %s", need.c_str(), val.c_str()); continue; }
        const std::wstring path = game + L"\\" + Wide(val);
        if (!Exists(path)) { Log("not there: %ls", path.c_str()); continue; }
        Load(path);
    }
    fclose(f);
    if (!vise.empty()) LoadVise(vise);
    Log("done");
}
bool Write(unsigned char* at, const void* what, size_t n) {
    DWORD old = 0, o2 = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, what, n);
    VirtualProtect(at, n, old, &o2);
    return FlushInstructionCache(GetCurrentProcess(), at, n) != 0;
}

constexpr unsigned char kSite[13] = {0x48, 0x8b, 0x44, 0x24, 0x58, 0x8b, 0x58, 0x28, 0x48, 0x03, 0x5c, 0x24, 0x50};
constexpr unsigned char kCall[4] = {0x33, 0xc9, 0xff, 0xd3};

extern "C" void AtStart(unsigned char* base) {
    g_base = base;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->OptionalHeader.SizeOfImage != kGameSize) { Log("another game version (%08lX): nothing loaded", nt->OptionalHeader.SizeOfImage); return; }
    Log("the game is at %p and begins now", static_cast<void*>(base));
    RunAll();
}

unsigned char* Near(unsigned char* to) {
    for (unsigned long long off = 0x10000; off < 0x70000000ull; off += 0x10000) {
        auto* at = reinterpret_cast<unsigned char*>((reinterpret_cast<unsigned long long>(to) - off) & ~0xFFFFull);
        if (void* p = VirtualAlloc(at, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) return static_cast<unsigned char*>(p);
    }
    return nullptr;
}

bool Place() {
    auto* exe = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(exe + reinterpret_cast<IMAGE_DOS_HEADER*>(exe)->e_lfanew);
    auto* sec = IMAGE_FIRST_SECTION(nt);
    unsigned char *site = nullptr; int hits = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec[i].Misc.VirtualSize < 512) continue;
        unsigned char* p = exe + sec[i].VirtualAddress;
        for (unsigned char* e = p + sec[i].Misc.VirtualSize - 256; p < e; ++p) {
            if (*p != kSite[0] || memcmp(p, kSite, sizeof kSite)) continue;
            for (unsigned k = sizeof kSite; k < 200; ++k) if (!memcmp(p + k, kCall, sizeof kCall)) { site = p + 5; ++hits; break; }
        }
    }
    if (hits != 1) { Log("this cnf.exe starts the game in another way (%d places fit): nothing done", hits); return false; }
    unsigned char* page = Near(site);
    if (!page) { Log("no room near cnf.exe: nothing done"); return false; }

    unsigned char s[] = {0x8b, 0x58, 0x28,
                         0x48, 0x03, 0x5c, 0x24, 0x58,
                         0x50, 0x48, 0x8b, 0x4c, 0x24, 0x60,
                         0x48, 0x83, 0xec, 0x20,
                         0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xd0,
                         0x48, 0x83, 0xc4, 0x20, 0x58, 0xc3};
    void* fn = reinterpret_cast<void*>(&AtStart);
    memcpy(s + 20, &fn, 8); memcpy(page, s, sizeof s);
    DWORD old = 0;
    if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) return false;
    FlushInstructionCache(GetCurrentProcess(), page, sizeof s);
    unsigned char c[8] = {0xe8, 0, 0, 0, 0, 0x0f, 0x1f, 0x00};
    const int rel = static_cast<int>(page - (site + 5)); memcpy(c + 1, &rel, 4);
    return Write(site, c, sizeof c);
}

HMODULE Real() {
    static HMODULE real = nullptr;
    if (!real) { wchar_t p[MAX_PATH + 20]; const UINT n = GetSystemDirectoryW(p, MAX_PATH); wcscpy_s(p + n, 20, L"\\XINPUT1_4.dll"); real = LoadLibraryW(p); }
    return real;
}
using Any = unsigned long long(WINAPI*)(unsigned long long, unsigned long long, unsigned long long, unsigned long long, unsigned long long);
Any Func(int ordinal) {
    static Any all[109]{};
    if (!all[ordinal]) { const HMODULE m = Real(); all[ordinal] = m ? reinterpret_cast<Any>(GetProcAddress(m, MAKEINTRESOURCEA(ordinal))) : nullptr; }
    return all[ordinal];
}
}

#define ONWARD(n) extern "C" unsigned long long WINAPI X##n(unsigned long long a, unsigned long long b, unsigned long long c, unsigned long long d, unsigned long long e) \
    { const Any f = Func(n); return f ? f(a, b, c, d, e) : ERROR_DEVICE_NOT_CONNECTED; }
ONWARD(2) ONWARD(3) ONWARD(4) ONWARD(5) ONWARD(7) ONWARD(8) ONWARD(10) ONWARD(100) ONWARD(101) ONWARD(102) ONWARD(103) ONWARD(104) ONWARD(108)

extern "C" __declspec(dllexport) void vyne_check(unsigned char* base) { AtStart(base); }

BOOL APIENTRY DllMain(HMODULE m, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(m);
    g_me = m;
    GetModuleFileNameW(m, g_dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) *s = 0;
    wcscat_s(g_dir, L"\\" WIDE(FOLDER));
    wchar_t v[4];
    if (GetEnvironmentVariableW(L"NO_MODMENU", v, 4)) { Log("NO_MODMENU is set: nothing done"); return TRUE; }
    if (Place()) Log("ready: the mods load as the game begins");
    return TRUE;
}
