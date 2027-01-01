#pragma once
#include <cstddef>
#include <memory>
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
struct ObjMesh {
    struct Edge { unsigned a, b; int f, g; };
    std::vector<float> p, n; std::vector<unsigned> t; std::vector<unsigned char> tone;
    struct Mat { unsigned long long tex = 0; bool cut = false, decal = false; int state = 0; std::vector<unsigned char> px; };
    static constexpr int kSkin = 128;
    std::vector<Mat> mats; std::vector<short> mat; std::vector<float> uv;
    std::vector<float> wp, wn; std::vector<unsigned> wt; std::vector<Edge> we;
    float mn[3] = {}, mx[3] = {}; bool closed = false;
};
bool ObjShows(unsigned long long drawable);
int ObjAsk(unsigned long long drawable, std::shared_ptr<const ObjMesh>& out, bool painted = false);
using SkinFn = unsigned (*)(unsigned long long handle, unsigned size, unsigned char* rgba);
void SetSkins(unsigned long long slots, SkinFn fn);
void ObjPicture(unsigned long long key, std::shared_ptr<const ObjMesh> m, float turn, int size);
bool ObjPictureTake(unsigned long long& key, std::vector<unsigned char>& px);
void Stop();
struct Stats { int models, waiting, failed; };
Stats Now();
}
