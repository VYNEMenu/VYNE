#pragma once
#include <cstdint>
namespace routearrows {
struct Look { bool on = false; int colour = 0; float size = 0; int transparency = 0; };
void Tick(void* base, const Look& k);
void State(char* out, unsigned cap);
extern const char* const kColours[];
extern const int kColourCount;
extern const float kSizeOwn, kSizeLeast, kSizeMost;
}
