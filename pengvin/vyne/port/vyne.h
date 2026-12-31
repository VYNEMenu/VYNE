#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// The port's own seams: port/vyne.cpp (the ScriptHook VI host), port/overlay.cpp,
// port/worldfx.cpp, port/weapons_anywhere.cpp, port/port.patch and src/host.rs.
#include <cstddef>
#include <cstdint>

extern void *g_titleBase;
extern std::uint64_t g_titleSize;

namespace shvi {
// gta6_profile.cpp: a tick of VYNE on a script thread of the title.
bool TickBegin(void *thread, bool extra);
void TickEnd();
bool WantsExtraTicks();
}  // namespace shvi

extern "C" {
void *shvi_title_base(std::uint64_t *size);
void shvi_want_steady_tick(unsigned ms);
unsigned shvi_steady_script();
void shvi_trace_begin(const char *label);
int shvi_trace_end(void *out, int max);
void shvi_weapons_anywhere_allow_hide(unsigned ms);
int shvi_weapons_anywhere_events(char *out, int size);
void shvi_weapons_anywhere_player(std::uint64_t lo, std::uint64_t hi);
int shvi_weapons_anywhere(int on, const std::uint32_t *inputs, int count);

// `size` bytes of the title at `at` as its executable has them, for reading only. The copies are
// kept until vyne_own_code_done.
const void *vyne_own_code(std::uintptr_t at, std::size_t size);
void vyne_own_code_done();

// Called by src/host.rs.
bool vyne_tick_begin(bool player, bool extra);
void vyne_tick_end();
bool vyne_wants_extra_ticks();
void vyne_key(std::uint32_t vk, bool down);
void vyne_overlay(const void *surface);
// port/worldfx.cpp: the drawn effects. vyne_world is `shvi_world` of the Windows core; `there` says
// whether this computer can draw them, `kept` whether the picture that hides a portal's look has come, `inside` whether they are drawn in the title's own frame.
__attribute__((ms_abi)) std::uint32_t vyne_world(const void *look);
bool vyne_world_there();
bool vyne_world_kept();
bool vyne_world_inside();
void vyne_world_start();
void vyne_world_stop();
// Rust: VYNE's text with only the letters PengVIn's font has (src/text.rs).
std::size_t vhshim_fold_text(const char *utf8, std::size_t len, char *out, std::size_t cap);
}
