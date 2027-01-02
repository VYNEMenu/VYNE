// SPDX-License-Identifier: GPL-3.0-or-later
// The Win32 calls VYNE makes beyond the ones in win32.cpp (declared in include/win32_vyne.h).
//
// Paths: VYNE writes Windows paths beside "shvi_core.dll" and beside the title. Both are answered
// as being in the folder PengVIn gives the mod, and a path outside that folder opens nothing.
#include <windows.h>
#include <xinput.h>
#include <main.h>
#include <vhshim.h>
#include <vyne_compat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <glob.h>
#include <memory>
#include <mutex>
#include <vector>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace {
char g_xinput;

// Empty until the shim is attached: VYNE's static constructors run before that.
const std::string &dataDir() {
    static const std::string none;
    if (!*vhshim_data_dir())
        return none;
    static const std::string dir = [] {
        std::string d = vhshim_data_dir();
        while (d.size() > 1 && d.back() == '/')
            d.pop_back();
        return d;
    }();
    return dir;
}

std::string windowsPath(const char *file) {
    std::string p = dataDir() + "/" + file;
    for (char &c : p)
        if (c == '/')
            c = '\\';
    return p;
}

DWORD copyOut(const std::string &s, char *out, DWORD n) {
    if (!out || !n)
        return 0;
    if (s.size() >= n) {
        out[0] = 0;
        return n;
    }
    memcpy(out, s.c_str(), s.size() + 1);
    return DWORD(s.size());
}

struct Search {
    glob_t list{};
    size_t i = 0;
    ~Search() { globfree(&list); }
};

// A handle is a descriptor + 1, so that none is null.
int fd(HANDLE h) {
    return h && h != INVALID_HANDLE_VALUE ? int(intptr_t(h)) - 1 : -1;
}

FILETIME fileTime(timespec ts) {
    const uint64_t n = (uint64_t(ts.tv_sec) + 11644473600ull) * 10000000ull + uint64_t(ts.tv_nsec) / 100;
    return {uint32_t(n), uint32_t(n >> 32)};
}

bool xinputState(uint32_t slot, XINPUT_STATE *out) {
    XINPUT_GAMEPAD pad{};
    if (slot || !out || !getPadState(reinterpret_cast<VhPad *>(&pad)))
        return false;
    static uint32_t packet = 0;
    static XINPUT_GAMEPAD last{};
    if (memcmp(&last, &pad, sizeof pad))
        last = pad, ++packet;
    out->dwPacketNumber = packet;
    out->Gamepad = pad;
    return true;
}

// XInputGetState: 0, or ERROR_DEVICE_NOT_CONNECTED.
uint32_t XInputGetState(uint32_t slot, void *out) {
    return xinputState(slot, static_cast<XINPUT_STATE *>(out)) ? 0 : 1167;
}
}  // namespace

FARPROC vyneXinput(HMODULE m, const char *name) {
    return m == &g_xinput && name && !strcmp(name, "XInputGetState") ? reinterpret_cast<FARPROC>(&XInputGetState) : nullptr;
}

std::string vyPath(const std::string &windows) {
    std::string p = windows;
    for (char &c : p)
        if (c == '\\')
            c = '/';
    const std::string &dir = dataDir();
    if (dir.empty() || p.compare(0, dir.size(), dir) || (p.size() > dir.size() && p[dir.size()] != '/'))
        return {};
    for (size_t at = 0; (at = p.find("/..", at)) != std::string::npos; at += 3)
        if (at + 3 == p.size() || p[at + 3] == '/')
            return {};
    return p;
}

std::string vyPath(const char *windows) {
    return windows ? vyPath(std::string(windows)) : std::string();
}

std::string vyPath(const std::wstring &windows) {
    if (windows.empty())
        return {};
    std::string s(windows.size() * 4, '\0');
    const int n = vhshim_wide_to_utf8(windows.data(), int(windows.size()), s.data(), int(s.size()));
    s.resize(n > 0 ? size_t(n) : 0);
    return vyPath(s);
}

FILE *vyFopen(const char *path, const char *mode) {
    const std::string p = vyPath(path);
    return p.empty() ? nullptr : fopen(p.c_str(), mode);
}

int fopen_s(FILE **out, const char *path, const char *mode) {
    *out = vyFopen(path, mode);
    return *out ? 0 : EINVAL;
}

HMODULE GetModuleHandleA(const char *name) {
    if (!name)
        return getGameBase();
    return !strcasecmp(name, "shvi_core.dll") ? vyneCoreModule() : nullptr;
}

HMODULE LoadLibraryA(const char *name) {
    return name && !strcasecmp(name, "xinput1_4.dll") ? static_cast<HMODULE>(&g_xinput) : nullptr;
}

DWORD GetModuleFileNameA(HMODULE m, char *out, DWORD n) {
    return copyOut(windowsPath(m && m == vyneCoreModule() ? "shvi_core.dll" : "title.exe"), out, n);
}

extern "C" size_t vyne_mod_path(char *buf, size_t n) {
    const std::string p = windowsPath("plugins/VYNE-menu.asi");
    if (p.size() >= n)
        return 0;
    memcpy(buf, p.c_str(), p.size() + 1);
    return p.size();
}

// The variables VYNE reads name folders of Windows launchers.
DWORD GetEnvironmentVariableA(const char *, char *out, DWORD n) {
    if (out && n)
        out[0] = 0;
    return 0;
}

DWORD GetFileAttributesA(const char *path) {
    struct stat s {};
    const std::string p = vyPath(path);
    if (p.empty() || stat(p.c_str(), &s))
        return INVALID_FILE_ATTRIBUTES;
    return S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

BOOL CreateDirectoryA(const char *path, void *) {
    const std::string p = vyPath(path);
    return !p.empty() && !mkdir(p.c_str(), 0755);
}

BOOL DeleteFileA(const char *path) {
    const std::string p = vyPath(path);
    return !p.empty() && !unlink(p.c_str());
}

BOOL MoveFileExA(const char *a, const char *b, DWORD flags) {
    const std::string from = vyPath(a), to = vyPath(b);
    return !from.empty() && !to.empty() &&
           !renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(),
                      (flags & MOVEFILE_REPLACE_EXISTING) ? 0 : RENAME_NOREPLACE);
}

BOOL CopyFileA(const char *a, const char *b, BOOL failIfThere) {
    const std::string from = vyPath(a), to = vyPath(b);
    std::error_code e;
    return !from.empty() && !to.empty() &&
           std::filesystem::copy_file(from, to,
                                      failIfThere ? std::filesystem::copy_options::none
                                                  : std::filesystem::copy_options::overwrite_existing,
                                      e);
}

BOOL FindNextFileA(HANDLE h, WIN32_FIND_DATAA *fd) {
    if (!fd || !h || h == INVALID_HANDLE_VALUE)
        return 0;
    auto &s = *static_cast<Search *>(h);
    while (s.i < s.list.gl_pathc) {
        const char *p = s.list.gl_pathv[s.i++];
        struct stat st {};
        const char *slash = strrchr(p, '/');
        const char *name = slash ? slash + 1 : p;
        if (stat(p, &st) || strlen(name) >= sizeof fd->cFileName)
            continue;
        fd->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
        fd->ftLastWriteTime = fileTime(st.st_mtim);
        fd->nFileSizeHigh = DWORD(uint64_t(st.st_size) >> 32);
        fd->nFileSizeLow = DWORD(st.st_size);
        strcpy(fd->cFileName, name);
        return 1;
    }
    return 0;
}

// FindClose (win32.cpp) deletes its own Search: the two are one layout, glob_t and an index.
HANDLE FindFirstFileA(const char *pattern, WIN32_FIND_DATAA *fd) {
    const std::string p = vyPath(pattern);
    auto s = std::make_unique<Search>();
    if (p.empty() || glob(p.c_str(), 0, nullptr, &s->list) || !FindNextFileA(s.get(), fd))
        return INVALID_HANDLE_VALUE;
    return s.release();
}

// Opened for reading only: VYNE writes through stdio.
HANDLE CreateFileA(const char *path, DWORD access, DWORD, void *, DWORD, DWORD, HANDLE) {
    const std::string p = vyPath(path);
    if (p.empty() || (access & GENERIC_WRITE))
        return INVALID_HANDLE_VALUE;
    const int f = open(p.c_str(), O_RDONLY | O_CLOEXEC);
    return f < 0 ? INVALID_HANDLE_VALUE : reinterpret_cast<HANDLE>(intptr_t(f) + 1);
}

BOOL ReadFile(HANDLE h, void *out, DWORD n, DWORD *got, void *) {
    const ssize_t r = read(fd(h), out, n);
    if (got)
        *got = r > 0 ? DWORD(r) : 0;
    return r >= 0;
}

BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER to, LARGE_INTEGER *now, DWORD from) {
    const off_t r = lseek(fd(h), to.QuadPart, from == FILE_END ? SEEK_END : from == 1 ? SEEK_CUR : SEEK_SET);
    if (now)
        now->QuadPart = r;
    return r >= 0;
}

BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER *size) {
    struct stat s {};
    if (fstat(fd(h), &s))
        return 0;
    size->QuadPart = s.st_size;
    return 1;
}

BOOL CloseHandle(HANDLE h) {
    return fd(h) >= 0 && !close(fd(h));
}

void GetLocalTime(SYSTEMTIME *t) {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    std::tm l{};
    localtime_r(&now.tv_sec, &l);
    *t = {WORD(l.tm_year + 1900), WORD(l.tm_mon + 1), WORD(l.tm_wday), WORD(l.tm_mday),
          WORD(l.tm_hour),        WORD(l.tm_min),     WORD(l.tm_sec),  WORD(now.tv_nsec / 1000000)};
}

void GetSystemTime(SYSTEMTIME *t) {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    std::tm l{};
    gmtime_r(&now.tv_sec, &l);
    *t = {WORD(l.tm_year + 1900), WORD(l.tm_mon + 1), WORD(l.tm_wday), WORD(l.tm_mday),
          WORD(l.tm_hour),        WORD(l.tm_min),     WORD(l.tm_sec),  WORD(now.tv_nsec / 1000000)};
}

SHORT GetAsyncKeyState(int vk) {
    const pengvin_host_api_t *h = vyneHost();
    if (!h || vk <= 0 || vk > 255 || !h->input.window_focused())
        return 0;
    const auto down = [&](int k) { return h->input.is_key_down(uint8_t(k)); };
    const uint32_t mouse = vk <= 6 ? h->input_more.mouse_buttons(h->input_more.ctx) : 0;
    bool on = false;
    switch (vk) {
    case 1:
        on = mouse & PENGVIN_MOUSE_LEFT;
        break;
    case 2:
        on = mouse & PENGVIN_MOUSE_RIGHT;
        break;
    case 4:
        on = mouse & PENGVIN_MOUSE_MIDDLE;
        break;
    case 5:
        on = mouse & PENGVIN_MOUSE_X1;
        break;
    case 6:
        on = mouse & PENGVIN_MOUSE_X2;
        break;
    case 0x10:
        on = down(0x10) || down(0xA0) || down(0xA1);
        break;
    case 0x11:
        on = down(0x11) || down(0xA2) || down(0xA3);
        break;
    case 0x12:
        on = down(0x12) || down(0xA4) || down(0xA5);
        break;
    default:
        on = down(vk);
    }
    return on ? SHORT(0x8000) : 0;
}

SHORT GetKeyState(int vk) {
    return GetAsyncKeyState(vk);
}

BOOL GetCursorPos(POINT *p) {
    const pengvin_host_api_t *h = vyneHost();
    float x = 0, y = 0;
    if (!h || !p || !h->input.pointer_pos(&x, &y))
        return 0;
    *p = {long(x), long(y)};
    return 1;
}

// PengVIn has no call that moves the pointer: it stays where the look around left it.
BOOL SetCursorPos(int, int) {
    return 0;
}

// The pointer is already in the window's pixels.
BOOL ScreenToClient(HWND, POINT *) {
    return 1;
}

BOOL ClientToScreen(HWND, POINT *) {
    return 1;
}

// The scan code only goes on to GetKeyNameTextA and ToUnicode, which want the key itself.
unsigned MapVirtualKeyW(unsigned vk, unsigned) {
    return vk;
}

int ToUnicode(unsigned vk, unsigned, const BYTE *keys, wchar_t *out, int cap, unsigned) {
    const pengvin_host_api_t *h = vyneHost();
    if (!h || !out || cap < 1 || vk > 255)
        return 0;
    uint8_t text[8] = {};
    const uint8_t mods = keys && (keys[0x10] & 0x80) ? PENGVIN_MOD_SHIFT : 0;
    const size_t n = h->keyboard.key_text(h->keyboard.ctx, uint8_t(vk), mods, text, sizeof text);
    if (!n || n > sizeof text)
        return 0;
    const int wrote = vhshim_utf8_to_wide(reinterpret_cast<const char *>(text), int(n), out, cap);
    return wrote > 0 ? wrote : 0;
}

int GetKeyNameTextA(int lparam, char *out, int cap) {
    const unsigned vk = unsigned(lparam) >> 16 & 0xFF;
    static const struct {
        unsigned vk;
        const char *name;
    } names[] = {{8, "Backspace"},     {9, "Tab"},           {0x0D, "Enter"},       {0x10, "Shift"},      {0x11, "Ctrl"},
                 {0x12, "Alt"},        {0x13, "Pause"},      {0x14, "Caps Lock"},   {0x1B, "Esc"},        {0x20, "Space"},
                 {0x21, "Page Up"},    {0x22, "Page Down"},  {0x23, "End"},         {0x24, "Home"},       {0x25, "Left"},
                 {0x26, "Up"},         {0x27, "Right"},      {0x28, "Down"},        {0x2C, "Print Screen"}, {0x2D, "Insert"},
                 {0x2E, "Delete"},     {0x6A, "Num *"},      {0x6B, "Num +"},       {0x6D, "Num -"},      {0x6E, "Num ."},
                 {0x6F, "Num /"},      {0x90, "Num Lock"},   {0x91, "Scroll Lock"}, {0xA0, "Shift"},      {0xA1, "Right Shift"},
                 {0xA2, "Ctrl"},       {0xA3, "Right Ctrl"}, {0xA4, "Alt"},         {0xA5, "Right Alt"}};
    std::string s;
    for (const auto &n : names)
        if (n.vk == vk)
            s = n.name;
    if (s.empty() && vk >= 0x60 && vk <= 0x69)
        s = "Num " + std::to_string(vk - 0x60);
    if (s.empty() && vk >= 0x70 && vk <= 0x87)
        s = "F" + std::to_string(vk - 0x6F);
    if (s.empty()) {
        wchar_t w[4] = {};
        if (ToUnicode(vk, 0, nullptr, w, 4, 0) == 1 && w[0] > 0x20 && w[0] < 0x7F)
            s = char(w[0] >= 'a' && w[0] <= 'z' ? w[0] - 32 : w[0]);
    }
    return s.empty() ? 0 : int(copyOut(s, out, DWORD(cap)));
}

// Only ever this process.
BOOL ReadProcessMemory(HANDLE, const void *from, void *to, size_t n, size_t *got) {
    if (got)
        *got = 0;
    PV_TRY {
        memcpy(to, from, n);
        if (got)
            *got = n;
        return 1;
    }
    PV_EXCEPT(1) {
        return 0;
    }
}

// VirtualAlloc maps whole pages at the size asked for; every free is of one page.
BOOL VirtualFree(void *p, size_t, DWORD) {
    return p && !munmap(p, 4096);
}

DWORD GetCurrentThreadId() {
    return DWORD(gettid());
}

HANDLE CreateThread(void *, size_t, LPTHREAD_START_ROUTINE run, void *arg, DWORD, DWORD *) {
    std::thread([run, arg] { run(arg); }).detach();
    const int f = open("/dev/null", O_RDONLY | O_CLOEXEC);  // something for CloseHandle
    return f < 0 ? nullptr : reinterpret_cast<HANDLE>(intptr_t(f) + 1);
}

void GetCurrentThreadStackLimits(ULONG_PTR *low, ULONG_PTR *high) {
    pthread_attr_t a;
    void *at = nullptr;
    size_t size = 0;
    if (!pthread_getattr_np(pthread_self(), &a)) {
        pthread_attr_getstack(&a, &at, &size);
        pthread_attr_destroy(&a);
    }
    *low = uintptr_t(at);
    *high = uintptr_t(at) + size;
}

// Out of line: a fiber may resume on another thread, which has its own array.
__attribute__((noinline)) uint64_t vyTlsArray(unsigned) {
    static thread_local uint64_t array[1];
    array[0] = pv_tls_block();
    return array[0] ? uintptr_t(array) : 0;
}

bool vyGraphicsMemory(unsigned long long at, unsigned long long *until) {
    using Ranges = std::vector<std::pair<unsigned long long, unsigned long long>>;
    static std::mutex lock;
    static std::shared_ptr<const Ranges> kept;
    static unsigned long long keptAt = 0;
    std::shared_ptr<const Ranges> ranges;
    {
        std::lock_guard<std::mutex> hold(lock);
        const unsigned long long now = GetTickCount64();
        if (!kept || now - keptAt > 20000) {
            auto fresh = std::make_shared<Ranges>();
            if (FILE *f = std::fopen("/proc/self/maps", "re")) {
                char line[512];
                while (std::fgets(line, sizeof line, f)) {
                    unsigned long long a = 0, b = 0;
                    if ((!std::strstr(line, " /dev/dri/") && !std::strstr(line, " /dev/nvidia")) ||
                        std::sscanf(line, "%llx-%llx", &a, &b) != 2)
                        continue;
                    if (!fresh->empty() && fresh->back().second == a)
                        fresh->back().second = b;
                    else
                        fresh->emplace_back(a, b);
                }
                std::fclose(f);
            }
            kept = fresh, keptAt = now;
        }
        ranges = kept;
    }
    const auto next = std::upper_bound(ranges->begin(), ranges->end(), at,
                                       [](unsigned long long v, const auto &r) { return v < r.second; });
    if (next == ranges->end()) {
        *until = ~0ull;
        return false;
    }
    const bool in = at >= next->first;
    *until = in ? next->second : next->first;
    return in;
}
