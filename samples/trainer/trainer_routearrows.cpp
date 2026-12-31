#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define ROUTE_VYNE 1
#include "trainer_routearrows.h"
#include "routearrows/nativecaller.h"
static void* g_vyneBase = nullptr;
void* getGameBase() { return g_vyneBase; }
std::uint32_t getGameVersion() {
    const auto* b = static_cast<const unsigned char*>(getGameBase());
    if (!b || b[0] != 'M' || b[1] != 'Z') return 0;
    return *reinterpret_cast<const std::uint32_t*>(b + *reinterpret_cast<const std::int32_t*>(b + 0x3C) + 8);
}
#include "routearrows/route_probe.cpp"
namespace routearrows {
const char* const kColours[] = {"Route Blue", "White", "Yellow", "Orange", "Red", "Pink", "Purple", "Blue", "Green", "Race Pink"};
const int kColourCount = static_cast<int>(std::size(kColours));
const float kSizeOwn = probe::kChevronSizeDefault, kSizeLeast = probe::kChevronSizeLeast, kSizeMost = probe::kChevronSizeMost;
void Tick(void* base, const Look& k) { g_vyneBase = base; if (base) hostTick(k); }
void State(char* out, unsigned cap) { if (g_begun && !g_off) stateText(out, cap); else std::snprintf(out, cap, "off"); }
}
