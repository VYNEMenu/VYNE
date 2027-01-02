#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// The Win32 names VYNE uses beyond those Kerosene's compat/include/windows.h stands in for.
// Included at the end of windows.h. Implemented in compat/win32_vyne.cpp.
#include <sched.h>
#include <pthread.h>
#include <atomic>
#include <cstdarg>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <strings.h>
#include <type_traits>
#include <x86intrin.h>

#define __stdcall
#define VOID void
typedef unsigned int UINT;
typedef int INT;
typedef unsigned short USHORT;
typedef long long LONGLONG, LONG64;
typedef unsigned long long ULONGLONG, ULONG64, UINT64;
typedef uint32_t ULONG;
typedef size_t SIZE_T;
typedef uintptr_t ULONG_PTR, DWORD_PTR, WPARAM;
typedef intptr_t LONG_PTR, LRESULT;
typedef int32_t HRESULT;
typedef const char *LPCSTR;
typedef const wchar_t *LPCWSTR;
struct POINT {
    long x, y;
};
struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
};
struct WIN32_FIND_DATAA {
    DWORD dwFileAttributes;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
    char cFileName[260];
};
#define SUCCEEDED(hr) ((hr) >= 0)
#define FAILED(hr) ((hr) < 0)
#define S_OK 0
#define E_FAIL ((HRESULT)0x80004005)
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define PAGE_NOCACHE 0x200
#define PAGE_WRITECOMBINE 0x400
#define THREAD_PRIORITY_LOWEST (-2)
#define WM_LBUTTONUP 0x202
#define CF_TEXT 1
#define DBG_PRINTEXCEPTION_C 0x40010006
#define FILE_BEGIN 0
#define FILE_END 2
#define FILE_MAP_ALL_ACCESS 0xF001F
#define MEM_RELEASE 0x8000
#define MEM_IMAGE 0x1000000
#define PAGE_EXECUTE_WRITECOPY 0x80
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0
#define MAPVK_VK_TO_VSC 0
#define MOVEFILE_COPY_ALLOWED 2
#define MOVEFILE_WRITE_THROUGH 8
#define CF_UNICODETEXT 13
// The PE headers src/core/pe.cpp reads.
#define IMAGE_DOS_SIGNATURE 0x5A4D
#define IMAGE_NT_SIGNATURE 0x4550
#define IMAGE_NT_OPTIONAL_HDR64_MAGIC 0x20B
#define IMAGE_SCN_MEM_EXECUTE 0x20000000u
#define IMAGE_SCN_MEM_READ 0x40000000u
typedef const void *LPCVOID;
struct IMAGE_DOS_HEADER {
    WORD e_magic, e_unused[29];
    int32_t e_lfanew;
};
struct IMAGE_DATA_DIRECTORY {
    DWORD VirtualAddress, Size;
};
struct IMAGE_FILE_HEADER {
    WORD Machine, NumberOfSections;
    DWORD TimeDateStamp, PointerToSymbolTable, NumberOfSymbols;
    WORD SizeOfOptionalHeader, Characteristics;
};
struct IMAGE_OPTIONAL_HEADER64 {
    WORD Magic, LinkerVersion;
    DWORD SizeOfCode, SizeOfInitializedData, SizeOfUninitializedData, AddressOfEntryPoint, BaseOfCode;
    uint64_t ImageBase;
    DWORD SectionAlignment, FileAlignment;
    WORD Versions[6];
    DWORD Win32VersionValue, SizeOfImage, SizeOfHeaders, CheckSum;
    WORD Subsystem, DllCharacteristics;
    uint64_t StackHeap[4];
    DWORD LoaderFlags, NumberOfRvaAndSizes;
    IMAGE_DATA_DIRECTORY DataDirectory[16];
};
struct IMAGE_NT_HEADERS64 {
    DWORD Signature;
    IMAGE_FILE_HEADER FileHeader;
    IMAGE_OPTIONAL_HEADER64 OptionalHeader;
};
struct IMAGE_SECTION_HEADER {
    BYTE Name[8];
    union {
        DWORD VirtualSize;
    } Misc;
    DWORD VirtualAddress, SizeOfRawData, PointerToRawData, PointerToRelocations, PointerToLinenumbers;
    DWORD NumberOfRelocationsLinenumbers, Characteristics;
};
static_assert(sizeof(IMAGE_DOS_HEADER) == 64 && sizeof(IMAGE_NT_HEADERS64) == 264 && sizeof(IMAGE_SECTION_HEADER) == 40);
#define IMAGE_FIRST_SECTION(nt) \
    ((const IMAGE_SECTION_HEADER *)((const char *)&(nt)->OptionalHeader + (nt)->FileHeader.SizeOfOptionalHeader))
#define GMEM_MOVEABLE 2
#define COINIT_MULTITHREADED 0
#define _TRUNCATE ((size_t) - 1)

// A detour is called by the title's code, with the title's calling convention. One that is not
// Win64 reads its arguments from the wrong registers, so it does not compile.
template <class F> struct VyWin64 : std::false_type {};
template <class R, class... A> struct VyWin64<R(__attribute__((ms_abi)) *)(A...)> : std::true_type {};
template <class R, class... A> struct VyWin64<R(__attribute__((ms_abi)) *)(A...) noexcept> : std::true_type {};
template <class F> inline void *vyDetour(F f) {
    static_assert(VyWin64<F>::value, "a detour must be __fastcall (Win64)");
    return reinterpret_cast<void *>(f);
}
#define VY_DETOUR(fn) vyDetour(&fn)
// The pointer a hook leaves the title's own code in is called the same way.
template <class F> inline void **vyOrig(F *f) {
    static_assert(VyWin64<F>::value, "a hook's original must be __fastcall (Win64)");
    return reinterpret_cast<void **>(f);
}
#define VY_ORIG(p) vyOrig(&p)

// SEH: the guard of windows.h (PvGuard). __try/__finally is VY_TRY_THEN {body} VY_THEN {clean-up}
// VY_THEN_END: the clean-up runs faulted or not, then a fault goes on to the guard around it.
#define VY_TRY PV_TRY
#define VY_EXCEPT(...) else
[[noreturn]] void vyRethrowFault();
#define VY_TRY_THEN         \
    {                       \
        bool vyFault = false; \
        PV_TRY
#define VY_THEN \
    else vyFault = true;
#define VY_THEN_END       \
    if (vyFault)          \
        vyRethrowFault(); \
    }

HMODULE GetModuleHandleA(const char *);
HMODULE LoadLibraryA(const char *);
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
inline BOOL GetModuleHandleExA(DWORD, const char *, HMODULE *) {
    return 0;
}
DWORD GetModuleFileNameA(HMODULE, char *, DWORD);
inline unsigned GetSystemDirectoryW(wchar_t *, unsigned) {
    return 0;
}
DWORD GetEnvironmentVariableA(const char *, char *, DWORD);
DWORD GetFileAttributesA(const char *);
BOOL CreateDirectoryA(const char *, void *);
BOOL DeleteFileA(const char *);
BOOL MoveFileExA(const char *, const char *, DWORD);
BOOL CopyFileA(const char *, const char *, BOOL);
HANDLE FindFirstFileA(const char *, WIN32_FIND_DATAA *);
BOOL FindNextFileA(HANDLE, WIN32_FIND_DATAA *);
HANDLE CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
BOOL SetFilePointerEx(HANDLE, LARGE_INTEGER, LARGE_INTEGER *, DWORD);
BOOL GetFileSizeEx(HANDLE, LARGE_INTEGER *);
BOOL CloseHandle(HANDLE);
void GetLocalTime(SYSTEMTIME *);
void GetSystemTime(SYSTEMTIME *);
SHORT GetAsyncKeyState(int);
SHORT GetKeyState(int);
BOOL GetCursorPos(POINT *);
BOOL SetCursorPos(int, int);
BOOL ScreenToClient(HWND, POINT *);
BOOL ClientToScreen(HWND, POINT *);
unsigned MapVirtualKeyW(unsigned, unsigned);
int ToUnicode(unsigned, unsigned, const BYTE *, wchar_t *, int, unsigned);
BOOL ReadProcessMemory(HANDLE, const void *, void *, size_t, size_t *);
BOOL VirtualFree(void *, size_t, DWORD);
DWORD GetCurrentThreadId();
inline DWORD GetLastError() {
    return 0;
}
typedef DWORD (*LPTHREAD_START_ROUTINE)(void *);
HANDLE CreateThread(void *, size_t, LPTHREAD_START_ROUTINE, void *, DWORD, DWORD *);
inline HANDLE OpenFileMappingW(DWORD, BOOL, const wchar_t *) {
    return nullptr;
}
inline void *MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, size_t) {
    return nullptr;
}
inline BOOL UnmapViewOfFile(const void *) {
    return 1;
}
inline HANDLE GetCurrentThread() {
    return nullptr;
}
inline BOOL SetThreadPriority(HANDLE, int) {
    return 1;
}
void GetCurrentThreadStackLimits(ULONG_PTR *, ULONG_PTR *);
inline USHORT RtlCaptureStackBackTrace(DWORD, DWORD, void **, DWORD *) {
    return 0;
}
inline wchar_t *GetEnvironmentStringsW() {
    return nullptr;
}
inline BOOL FreeEnvironmentStringsW(wchar_t *) {
    return 1;
}
inline BOOL PostMessageW(HWND, unsigned, WPARAM, intptr_t) {
    return 0;
}
int GetKeyNameTextA(int, char *, int);
#define INPUT_MOUSE 0
#define MOUSEEVENTF_LEFTDOWN 2
#define MOUSEEVENTF_LEFTUP 4
struct INPUT {
    DWORD type;
    struct {
        DWORD dwFlags;
    } mi;
};
inline unsigned SendInput(unsigned, INPUT *, int) {
    return 0;
}
// Only read by the fault notes, which are not taken: the guard keeps no context.
struct EXCEPTION_RECORD {
    DWORD ExceptionCode, NumberParameters;
    void *ExceptionAddress;
    ULONG_PTR ExceptionInformation[15];
};
struct CONTEXT {
    uint64_t Rip, Rsp, Rax, Rbx, Rcx, Rdx, Rsi, Rdi, Rbp, R8, R9, R10, R11, R12, R13, R14, R15;
};
struct EXCEPTION_POINTERS {
    EXCEPTION_RECORD *ExceptionRecord;
    CONTEXT *ContextRecord;
};
inline void *AddVectoredExceptionHandler(unsigned, LONG (*)(EXCEPTION_POINTERS *)) {
    return nullptr;
}
// PNG and JPEG, straight RGBA (src/image.rs). The path is a Windows one, inside VYNE's folder.
extern "C" uint8_t *vyne_decode_image(const char *path, uint32_t *w, uint32_t *h);
extern "C" void vyne_free_image(uint8_t *px, uint32_t w, uint32_t h);
// The clipboard is not shared with the title.
inline BOOL OpenClipboard(HWND) {
    return 0;
}
inline BOOL CloseClipboard() {
    return 1;
}
inline BOOL EmptyClipboard() {
    return 0;
}
inline HANDLE GetClipboardData(unsigned) {
    return nullptr;
}
inline HANDLE SetClipboardData(unsigned, HANDLE) {
    return nullptr;
}
typedef void *HGLOBAL;
inline HGLOBAL GlobalAlloc(unsigned, size_t) {
    return nullptr;
}
inline void *GlobalLock(HGLOBAL) {
    return nullptr;
}
inline BOOL GlobalUnlock(HGLOBAL) {
    return 0;
}
inline HGLOBAL GlobalFree(HGLOBAL) {
    return nullptr;
}
inline HRESULT CoInitializeEx(void *, DWORD) {
    return E_FAIL;
}
inline void CoUninitialize() {}

int fopen_s(FILE **, const char *, const char *);
FILE *vyFopen(const char *, const char *);
// Files: a Windows path becomes a Linux one, and one outside VYNE's folder becomes "", which
// opens nothing (compat/win32_vyne.cpp).
std::string vyPath(const std::string &);
std::string vyPath(const char *);  // null: no path
std::string vyPath(const std::wstring &);
struct vyIfstream : std::ifstream {
    vyIfstream() = default;
    template <class P> explicit vyIfstream(const P &p, std::ios::openmode m = std::ios::in) : std::ifstream(vyPath(p), m) {}
    template <class P> void open(const P &p, std::ios::openmode m = std::ios::in) { std::ifstream::open(vyPath(p), m); }
};
struct vyOfstream : std::ofstream {
    vyOfstream() = default;
    template <class P> explicit vyOfstream(const P &p, std::ios::openmode m = std::ios::out) : std::ofstream(vyPath(p), m) {}
    template <class P> void open(const P &p, std::ios::openmode m = std::ios::out) { std::ofstream::open(vyPath(p), m); }
};
// Writes `n` bytes of the title's code with the title's other threads paused (compat/hooks.cpp).
// Refused where another mod changed them.
bool vyPatchCode(void *at, const void *bytes, size_t n);
// For good: switches off every hook of VYNE's and puts back the code it changed. False while a
// thread is still inside that code: call it again in the next frame. `closing`: the game is ending
// and PengVIn takes no more code changes, so only the hooks go off.
bool vyStop(bool closing = false);
// Whether `at` is in memory of the graphics card, which the processor reads very slowly. `until`
// is set to where the answer changes. From a list of the process's mappings up to 20 s old.
bool vyGraphicsMemory(unsigned long long at, unsigned long long *until);
#define _fseeki64 fseeko
#define _ftelli64 ftello
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _snprintf snprintf
#define sscanf_s sscanf
inline int localtime_s(std::tm *out, const time_t *t) {
    return localtime_r(t, out) ? 0 : 1;
}
#define YieldProcessor _mm_pause
#define _ReturnAddress() __builtin_return_address(0)
// With a frame pointer, which asking for the frame gives the function, it is just above the saved one.
#define _AddressOfReturnAddress() (static_cast<void *>(static_cast<void **>(__builtin_frame_address(0)) + 1))
#define _InterlockedOr(p, v) __sync_fetch_and_or(p, v)
template <class T, class V> inline T vyExchange(volatile T *p, V v) {
    return __atomic_exchange_n(p, T(v), __ATOMIC_SEQ_CST);
}
struct MEMORYSTATUSEX { uint32_t dwLength, dwMemoryLoad; uint64_t ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual; };
inline int GlobalMemoryStatusEx(MEMORYSTATUSEX *m) {
    const uint32_t size = m->dwLength;
    *m = {}, m->dwLength = size;
    FILE *f = std::fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char line[160], name[64];
    unsigned long long kb = 0, swap = 0, swapAll = 0;
    while (std::fgets(line, sizeof line, f))
        if (std::sscanf(line, "%63[^:]: %llu", name, &kb) == 2) {
            if (!std::strcmp(name, "MemTotal")) m->ullTotalPhys = kb << 10;
            else if (!std::strcmp(name, "MemAvailable")) m->ullAvailPhys = kb << 10;
            else if (!std::strcmp(name, "SwapTotal")) swapAll = kb << 10;
            else if (!std::strcmp(name, "SwapFree")) swap = kb << 10;
        }
    std::fclose(f);
    m->ullTotalPageFile = m->ullTotalPhys + swapAll, m->ullAvailPageFile = m->ullAvailPhys + swap;
    return 1;
}
#define InterlockedExchange64 vyExchange
#define _InterlockedExchange64 vyExchange
#define InterlockedExchange vyExchange
#define InterlockedOr(p, v) __sync_fetch_and_or(p, v)
#define InterlockedAnd(p, v) __sync_fetch_and_and(p, v)
inline BOOL SwitchToThread() {
    return sched_yield() == 0;
}
using SRWLOCK = pthread_rwlock_t;
#define SRWLOCK_INIT PTHREAD_RWLOCK_INITIALIZER
inline void AcquireSRWLockShared(SRWLOCK *l) {
    pthread_rwlock_rdlock(l);
}
inline void ReleaseSRWLockShared(SRWLOCK *l) {
    pthread_rwlock_unlock(l);
}
inline void AcquireSRWLockExclusive(SRWLOCK *l) {
    pthread_rwlock_wrlock(l);
}
inline BOOL TryAcquireSRWLockExclusive(SRWLOCK *l) {
    return pthread_rwlock_trywrlock(l) == 0;
}
inline void ReleaseSRWLockExclusive(SRWLOCK *l) {
    pthread_rwlock_unlock(l);
}
inline LONG64 InterlockedCompareExchange64(volatile LONG64 *p, LONG64 put, LONG64 want) {
    return __sync_val_compare_and_swap(p, want, put);
}
// gs:[58h] is the title's TLS array; PengVIn names the title's own block.
uint64_t vyTlsArray(unsigned);
#define __readgsqword(off) vyTlsArray(off)
