#pragma once
#include "core/joaat.h"
#include "core/native_context.h"
#include "core/overlay_drawlist.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace shvi::gta6 {

inline constexpr std::array<std::uint32_t, 14> kMenuControls{{
    Joaat("INPUT_FRONTEND_UP"),     Joaat("INPUT_FRONTEND_DOWN"),   Joaat("INPUT_FRONTEND_LEFT"),
    Joaat("INPUT_FRONTEND_RIGHT"),  Joaat("INPUT_FRONTEND_ACCEPT"), Joaat("INPUT_FRONTEND_CANCEL"),
    Joaat("INPUT_FRONTEND_RDOWN"),  Joaat("INPUT_FRONTEND_RRIGHT"), Joaat("INPUT_PHONE"),
    Joaat("INPUT_CHARACTER_WHEEL"), Joaat("INPUT_SELECT_WEAPON_UNARMED"), Joaat("INPUT_ATTACK"),
    Joaat("INPUT_AIM"),             Joaat("INPUT_MELEE_ATTACK"),
}};
static_assert(Joaat("INPUT_MOVE_LR") == 0x4D8FB4C1u, "the hash scripts pass for INPUT_MOVE_LR");

inline void DisableControls(rage::ViNativeHandler disableControlAction, std::uint32_t group = 0) {
    if (!disableControlAction) return;
    for (std::uint32_t c : kMenuControls) {
        std::uint64_t args[3] = {group, c, 0};
        std::uint64_t ret[4] = {};
        rage::ViNativeContext ctx{args, ret, 3, 0};
        disableControlAction(&ctx);
    }
}

inline void UiDrawRect(float x, float y, float w, float h, std::uint32_t rgba) {
    overlay::GlobalDrawList().AddRect(x, y, w, h, rgba);
}

inline void UiDrawRRect(float x, float y, float w, float h, std::uint32_t rgba, std::uint32_t rgba2, float radius, float thickness) {
    overlay::GlobalDrawList().AddRoundRect(x, y, w, h, rgba, rgba2, radius, thickness);
}

inline void UiImageSet(std::int32_t slot, std::int32_t w, std::int32_t h, std::uint64_t rgba) {
    overlay::SetImage(slot, w, h, reinterpret_cast<const void*>(rgba));
}
inline void UiDrawImage(std::int32_t slot, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, std::uint32_t rgba) {
    const float q[8] = {x0, y0, x1, y1, x2, y2, x3, y3};
    overlay::GlobalDrawList().AddImage(slot, q, rgba);
}
inline void UiDrawMesh(std::uint64_t tri, std::int32_t corners, std::uint64_t line, std::int32_t lines) {
    overlay::GlobalDrawList().AddMesh(reinterpret_cast<const overlay::MeshCorner*>(tri), static_cast<std::size_t>(corners < 0 ? 0 : corners),
                                      reinterpret_cast<const overlay::MeshLine*>(line), static_cast<std::size_t>(lines < 0 ? 0 : lines));
}

inline void UiDrawText(const char* utf8, float x, float y, float scale, std::int32_t font, std::uint32_t rgba,
                       std::int32_t align) {
    if (!utf8) return;
    int a = align < 0 ? 0 : align > 2 ? 2 : align;
    overlay::GlobalDrawList().AddText(std::string_view(utf8), x, y, scale, rgba, a, font);
}

}
