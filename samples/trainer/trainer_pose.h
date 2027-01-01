#pragma once

namespace posesync {
void* SkeletonOf(void* entity);
bool ArmsInstall(unsigned char* titleBase, unsigned long long size);
void ArmsSet(void* skel, const float* move, const float* turn, unsigned long long until);
unsigned ArmsMoved();
}
