#pragma once
#include <cstddef>
#include <vector>
namespace pedmesh {
using ReadFn = bool (*)(void* dst, unsigned long long src, std::size_t n);
void SetReader(ReadFn fn);
struct View { float m[12]; };
bool FitView(const float (*world)[3], const float (*screen)[2], int n, const float cam[3], const float right[3], const float fwd[3], const float up[3], View& out);
struct Span { float x, y, w, h; };
int Prepare(unsigned long long ped, unsigned long long skeleton);
void Begin();
bool Add(unsigned long long ped, unsigned long long skeleton, const float ent[12], const View& v, float dist);
struct WorldVert { float at[3]; unsigned colour; };
bool AddWorld(unsigned long long ped, unsigned long long skeleton, const float ent[12], float dist, unsigned colour, std::vector<WorldVert>& out);
void Tube(const float a[3], const float b[3], float thick, unsigned colour, std::vector<WorldVert>& out);
int PrepareAnimal(unsigned long long ped, unsigned long long skeleton);
void End(std::vector<Span>& out);
struct Glow { Span s; int ring; };
void EndGlow(std::vector<Glow>& out);
void Shape(const View& v, const float (*world)[3], int n);
void Limb(const View& v, const float a[3], const float b[3], float thick);
void Stop();
struct Stats { int models, waiting, failed; };
Stats Now();
}
