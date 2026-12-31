#pragma once
#include <cstdint>
#include <vector>

struct ID3D12Device;
struct ID3D12GraphicsCommandList;
struct ID3D12Resource;

namespace shvi::worldfx {

struct Vert { float at[3]; std::uint32_t colour; };
struct Mark { float at[3], radius, n[3], kind, t[3], grow, fade, heat, deep, ends; };
struct Portal { float at[3], on, n[3], wide, r[3], high, u[3], age, colour[3], number; };
struct Words {
    float camera[3], time, fill, shine;
    std::uint32_t keep, eye;
    float eye_at[3], unused, storm[3], storm_on, storm_turn, storm_high, storm_much, unused1, beam[3], beam_words[9], beam_colour[3], beam_on;
    Portal portals[2];
};
struct Look {
    std::uint32_t size, corners, marks, covers;
    const Vert* all;
    const Mark* all_marks;
    const Vert* all_covers;
    float right[3], up[3], ahead[3], scale[2];
    float portal_far[2], portal_ground[2], portal_see[2], storm_see[4], beam_see[4];
    float map[4];
    Words words;
};
static_assert(sizeof(Vert) == 16 && sizeof(Mark) == 64 && sizeof(Portal) == 80 && sizeof(Words) == 304);

std::uint32_t Submit(const Look* look);
bool Wants();

struct Target {
    ID3D12Device* device;
    ID3D12GraphicsCommandList* list;
    ID3D12Resource* picture;
    std::uint64_t rtv;
    std::uint32_t width, height, format, slot, slots;
    bool linear;
    float white;
};
void Draw(const Target& target);
void ReleaseSized();
void ReleaseAll();
void Off(const char* why);

inline constexpr std::uint32_t kSide = 1024, kMips = 8, kSlices = 4, kCube = 64;
void MakeShapes(std::vector<std::uint16_t>& half4);

namespace testing {
bool Ready();
float Delay();
}
}
