int g_faults = 0;
bool g_begun = false, g_off = false;
int tickGuarded(void (*what)()) {
    __try { what(); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
void stopAll() { endArrows("faults"); }
void begin() {
    LARGE_INTEGER hz; QueryPerformanceFrequency(&hz);
    g_qpcToSec = 1.0 / double(hz.QuadPart);
    resetState();
}
void hostTick(const routearrows::Look& k) {
    if (g_off || (!g_begun && !k.on)) return;
    if (!g_begun) { g_begun = true; begin(); }
    for (int kind = 0; kind < kRouteKinds; ++kind) {
        Settings& s = g_sets[kind];
        if (s.arrows != k.on) onArrowsRow(kind, k.on);
        const int colour = k.colour > 0 ? k.colour - 1 : solo::kColourDefaults[kind];
        if (s.colour != colour) onColour(kind, colour);
        if (s.size != k.size) onSetting(s.size, k.size, probe::kChevronSizeLeast, probe::kChevronSizeMost);
        if (s.transparency != k.transparency) onSetting(s.transparency, k.transparency, 1, solo::kSeeThroughMost);
        s.stoppedAfter = 0;
    }
    if (tickGuarded(&onTick)) return;
    probe::regionsDrop(g_regions);
    char b[120];
    std::snprintf(b, sizeof b, "trainer: road arrows: a fault in the tick (%d)", ++g_faults);
    shvi::api()->log(b);
    if (g_faults >= 4) { g_off = true; tickGuarded(&stopAll); shvi::api()->log("trainer: road arrows: off until the next start"); }
}
