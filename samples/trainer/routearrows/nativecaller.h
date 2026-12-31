// The calls Route Arrows makes of its host, answered by VYNE's own (shvi).
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <shvi/shvi.hpp>
using Any = std::uint64_t;
struct Vector3 { float x, y, z, w; };
struct Entity {
    std::uint64_t lo = 0, hi = 0;
    bool valid() const { return lo != 0; }
    bool operator==(const Entity&) const = default;
};
namespace vh {
// The mod names the game's functions by their numbers, VYNE's core by the hash of their names. The guard's "native missing" was this.
inline std::uint64_t named(std::uint64_t id) {
    using shvi::sdk::EngineHash;
    switch (id) {
    case 0x6471F11FF69D8A77ull: return EngineHash("PLAYER_PED_ID");
    case 0xE2DA35F466854298ull: return EngineHash("IS_PED_IN_ANY_VEHICLE");
    case 0xE5D157829F6B52FEull: return EngineHash("GET_VEHICLE_PED_IS_USING");
    case 0x6C660BB25792A0F9ull: return EngineHash("GET_ENTITY_COORDS");
    case 0xEB31C3C7A18DFDD6ull: return EngineHash("GET_FRAME_TIME");
    case 0x9CE61954D5D63565ull: return EngineHash("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD");
    case 0xB68DFF497791C813ull: return EngineHash("IS_ENTITY_IN_AIR");
    case 0x6DEF2C9A2589560Cull: return EngineHash("GET_ENTITY_MODEL");
    case 0x2FAB58182347222Aull: return EngineHash("GET_MODEL_DIMENSIONS");
    case 0xAF1FE2180E9DF134ull: return EngineHash("GET_NUM_UNLOCKED_RADIO_STATIONS");
    case 0xA44F6468DBED263Full: return EngineHash("GET_ENTITY_FORWARD_VECTOR");
    default: return id;
    }
}
inline void put(const shvi_api* a, const Entity& e) { a->native_push64(e.lo), a->native_push64(e.hi); }
inline void put(const shvi_api* a, const Vector3& v) { std::uint64_t c[2]; std::memcpy(c, &v, 16); a->native_push64(c[0]), a->native_push64(c[1]); }
inline void put(const shvi_api* a, BOOL v) { a->native_push64(v ? 1 : 0); }
inline void put(const shvi_api* a, std::uint64_t v) { a->native_push64(v); }
template <class T, class... Args> T invoke(std::uint64_t id, Args... args) {
    const shvi_api* a = shvi::api();
    a->native_init(named(id));
    (put(a, args), ...);
    const std::uint64_t* r = a->native_call();
    if constexpr (std::is_void_v<T>) return;
    else {
        T v{};
        if (!r) return v;
        if constexpr (std::is_same_v<T, BOOL>) return static_cast<BOOL>(r[0] & 0xFF);
        else { std::memcpy(&v, r, sizeof(T)); return v; }
    }
}
}  // namespace vh
inline BOOL nativeExists(std::uint64_t id) { return shvi::native_exists(vh::named(id)); }
inline void logLine(const char*) {}
inline void showNotification(const char*) {}
void* getGameBase();
std::uint32_t getGameVersion();
