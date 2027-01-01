#pragma once
#ifdef _WIN32
namespace mny {
inline bool ClipDictReady(unsigned dict) {
    if (!Base() || !dict) return false;
    __try {
        Fn<void(*)(unsigned, short)>(mny_rva::fn_request_clip_dict_by_hash)(dict, -1);
        return Fn<unsigned char(*)(unsigned)>(mny_rva::fn_is_clip_dict_loaded)(dict) != 0;
    } __except (1) { return false; }
}
inline bool PlayAnim(u64 ped, unsigned dict, unsigned clip, bool looped, bool upper, bool holdLast, float phase = 0.0f, float rate = 1.0f, float blend = 8.0f) {
    alignas(16) shvi_entity_ref h{};
    if (!Base() || !Handle(ped, &h)) return false;
    alignas(16) unsigned char p[0x90] = {};
    const float one = 1.0f, eight = 8.0f;
    const int dur = -1;
    const unsigned long long flags = (looped ? 1ull : 0ull) | (holdLast ? 2ull : 0ull), slot = upper ? 1ull : 0ull;
    std::memcpy(p + 0x08, &dict, 4);
    std::memcpy(p + 0x0C, &clip, 4);
    std::memcpy(p + 0x10, &phase, 4);
    std::memcpy(p + 0x14, &rate, 4);
    std::memcpy(p + 0x18, &one, 4);
    std::memcpy(p + 0x20, &blend, 4);
    std::memcpy(p + 0x24, &eight, 4);
    std::memcpy(p + 0x28, &dur, 4);
    std::memcpy(p + 0x38, &flags, 8);
    std::memcpy(p + 0x40, &slot, 8);
    std::memcpy(p + 0x50, &eight, 4);
    __try { Fn<void(*)(const shvi_entity_ref*, const unsigned char*)>(mny_rva::fn_task_play_anim)(&h, p); return true; } __except (1) { return false; }
}
inline bool StopTasks(u64 ped) {
    if (!Base() || !Ok(ped)) return false;
    __try { Fn<void(*)(u64, unsigned char, unsigned char)>(mny_rva::fn_clear_ped_tasks_both)(ped, 1, 1); return true; } __except (1) { return false; }
}
inline bool PedScale(u64 ped, float s, bool reset) {
    if (!Base() || !Ok(ped)) return false;
    s = s < 0.35f ? 0.35f : s > 3.0f ? 3.0f : s;
    __try {
        const u64 comp = Fn<u64(*)(unsigned)>(mny_rva::fn_get_ped_metabolism_comp)(EntId(ped));
        if (!Ok(comp)) return false;
        const unsigned flags = *reinterpret_cast<unsigned*>(comp + 0x10);
        if (reset || (flags & 1)) Fn<void(*)(u64, float)>(mny_rva::fn_ped_clear_scale_override)(comp, 0.0f);
        Fn<void(*)(u64, float)>(mny_rva::fn_ped_set_scale_metab)(comp, s);
        return true;
    } __except (1) { return false; }
}
inline bool HeightCm(u64 ped, unsigned cm) {
    shvi_entity_ref h{};
    if (!Handle(ped, &h)) return false;
    cm = cm < 120 ? 120 : cm > 240 ? 240 : cm;
    __try { Fn<unsigned char(*)(const shvi_entity_ref*, unsigned)>(mny_rva::fn_set_ped_height_cm)(&h, cm); } __except (1) { return false; }
    float s = cm / 180.0f;
    s = s < 0.65f ? 0.65f : s > 1.35f ? 1.35f : s;
    return PedScale(ped, s, s > 0.99f && s < 1.01f);
}
inline bool RemoveCategories(u64 ped, const unsigned* cats, unsigned n) {
    if (!Base() || !Ok(ped) || !n || !HasMetaped(ped)) return false;
    struct Slice { const unsigned* ptr; unsigned count, pad; } sl{cats, n, 0};
    __try { Fn<void(*)(u64, const Slice*, unsigned char*, unsigned char)>(mny_rva::fn_metaped_remove_categories)(ped, &sl, nullptr, 1); return true; }
    __except (1) { return false; }
}
}
#endif
