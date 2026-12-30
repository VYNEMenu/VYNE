#include <atomic>
#include "../samples/trainer/trainer.hpp"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

using shvi::ui::Action;
using shvi::ui::Item;
using shvi::ui::Menu;
using shvi::ui::Page;

int g_fail = 0, g_checks = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

const Item& Row(const Menu& m) { return m.Current().Items()[static_cast<std::size_t>(m.Cursor())]; }
// Puts the cursor on the row with this id or label.
bool Mark(Menu& m, const std::string& what) {
    const auto& items = m.Current().Items();
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items[i].id == what || items[i].label == what) { m.SetCursor(static_cast<int>(i)); return true; }
    std::printf("no row '%s' on page '%s'\n", what.c_str(), m.Current().Title().c_str());
    return false;
}
bool Press(Menu& m, const std::string& what) {
    if (!Mark(m, what)) return false;
    m.Handle(Action::Select);
    return true;
}

struct Entry { std::string id, label; };
// A list like the saves and hotkeys: a page for each entry, all with the same rows.
std::unique_ptr<Menu> ListMenu(const std::vector<Entry>& list, const std::string& note = {}) {
    auto m = std::make_unique<Menu>("ROOT");
    Page& p = m->AddPage("LIST");
    m->Root().Submenu("List", p);
    if (!note.empty()) p.Button(note, [] {});
    p.Section("Saved");
    for (const Entry& e : list) {
        Page& s = m->AddPage("Page of " + e.label);
        p.Submenu(e.label, s).Id(e.id);
        s.Button("Load", [] {}).Button("Delete", [] {});
    }
    m->SetOpen(true);
    return m;
}
// The page and row you are on after the menu is built again with another list.
std::string After(const std::vector<Entry>& was, const std::string& open, const std::vector<Entry>& is, const std::string& note = {}) {
    auto a = ListMenu(was), b = ListMenu(is, note);
    CHECK(Press(*a, "List") && Press(*a, open) && Mark(*a, "Delete"));
    b->RestorePlace(a->Place());
    return b->Current().Title() + ": " + Row(*b).label;
}

void TestRebuildNeverOpensAnotherEntry() {
    const std::vector<Entry> abc = {{"a", "A"}, {"b", "B"}, {"c", "C"}};
    CHECK(After(abc, "b", abc) == "Page of B: Delete");
    CHECK(After(abc, "a", {{"b", "B"}, {"c", "C"}}) == "LIST: B");
    CHECK(After(abc, "c", {{"a", "A"}, {"b", "B"}}) == "LIST: B");
    CHECK(After(abc, "a", {{"b", "B"}, {"c", "C"}, {"z", "Z"}}) == "LIST: B");
    CHECK(After(abc, "b", {{"0", "0"}, {"a", "A"}, {"b", "B (off)"}, {"c", "C"}}, "SAVED 0") == "Page of B (off): Delete");
    // Without an id the label counts, and two rows with the same label can't be told apart.
    CHECK(After({{"", "A"}, {"", "B"}}, "A", {{"", "B"}}) == "LIST: B");
    CHECK(After({{"", "A"}, {"", "B"}}, "B", {{"", "0"}, {"", "A"}, {"", "B"}}) == "Page of B: Delete");
    CHECK(After({{"", "A"}, {"", "A"}}, "A", {{"", "A"}}) == "LIST: A");
    CHECK(After({{"", "A"}}, "A", {{"", "A"}, {"", "A"}}) == "LIST: A");
    CHECK(After(abc, "a", {}) == "LIST: Saved");
}

void TestRebuildKeepsRowAndScroll() {
    const auto build = [](int first) {
        auto m = std::make_unique<Menu>("ROOT");
        for (int i = first; i < 30; ++i) m->Root().Button("Row " + std::to_string(i), [] {});
        m->SetOpen(true);
        return m;
    };
    shvi::ui::Style st;
    auto a = build(5);
    for (int i = 0; i < 18; ++i) a->Handle(Action::Down), a->ScrollTop(st);
    for (int i = 0; i < 4; ++i) a->Handle(Action::Up), a->ScrollTop(st);
    CHECK(Row(*a).label == "Row 19" && a->Cursor() - a->ScrollTop(st) == 5);
    for (const int first : {5, 2, 8}) {
        auto b = build(first);
        b->RestorePlace(a->Place());
        CHECK(Row(*b).label == "Row 19" && b->Cursor() - b->ScrollTop(st) == 5);
    }
    auto few = build(28);
    few->RestorePlace(a->Place());
    CHECK(few->Cursor() == 1 && few->ScrollTop(st) == 0);
}

void TestNumericPathStillOpensRows() {
    auto m = ListMenu({{"a", "A"}, {"b", "B"}});
    m->RestorePath({0, 2, 1});
    CHECK(m->Current().Title() == "Page of B" && m->Path() == (std::vector<int>{0, 2, 1}));
}

void TestLeftRightOnlyChangesItsOwnRow() {
    for (const bool live : {false, true}) {
        bool on = false;
        int pick = 1, ran = 0;
        Menu m("ROOT");
        Page& other = m.AddPage("OTHER");
        m.Root().live = live;
        m.Root().Toggle("Switch", &on, [&] { ++ran; }).Button("Button", [&] { ++ran; }).Submenu("Page", other)
            .Choice("Choice", &pick, {"a", "b", "c"}, [&] { ++ran; });
        m.SetOpen(true);
        for (const char* row : {"Switch", "Button", "Page"}) {
            CHECK(Mark(m, row));
            m.Handle(Action::Right), m.Handle(Action::Right), m.Handle(Action::Left);
            CHECK(!on && pick == 1 && ran == 0 && Row(m).label == row);
        }
        CHECK(Mark(m, "Choice"));
        m.Handle(Action::Right);
        CHECK(pick == 2 && ran == (live ? 1 : 0));
    }
}

int g_calls = 0;
std::uint64_t g_hash = 0;
alignas(16) std::uint64_t g_ret[4];

// One for the whole run: the trainer logs before its fixture is ready, and one of its threads outlives it.
shvi_api MakeApi() {
    shvi_api api{};
    api.size = sizeof(api);
    api.abi_major = SHVI_ABI_MAJOR;
    api.abi_minor = SHVI_ABI_MINOR;
    api.log = [](const char*) {};
    api.native_init = [](std::uint64_t h) { g_hash = h; };
    api.native_push64 = [](std::uint64_t) {};
    api.native_call = [] {
        ++g_calls;
        g_ret[0] = g_ret[1] = g_hash == shvi::sdk::EngineHash("PLAYER_PED_ID") ? 1 : 0;
        return g_ret;
    };
    api.native_exists = [](std::uint64_t) { return 1; };
    api.world_get_all = [](std::uint32_t, shvi_entity_ref*, int) { return 0; };
    api.script_wait = [](std::uint32_t) {};
    api.entity_ptr = [](const shvi_entity_ref*) -> void* { return nullptr; };
    api.is_blocked = [] { return 1; };
    return api;
}

struct Fixture {
    trainer::Trainer t;
    std::unique_ptr<Menu> menu = std::make_unique<Menu>("VYNE");
    Fixture() {
        t.settings.allowExperimental = true;
        t.Refresh();
        t.Tick();
        t.BuildMenu(*menu);
        menu->SetOpen(true);
    }
    // As the loop in trainer_main.cpp does it.
    void Rebuild() {
        const auto place = menu->Place();
        menu = std::make_unique<Menu>("VYNE");
        t.BuildMenu(*menu);
        menu->RestorePlace(place);
        menu->SetOpen(true);
    }
    void Type(const std::string& text) {
        t.RootSearchSetActive(true);
        if (t.ConsumeInlineDirty()) t.RebuildRoot(*menu);
        for (const char c : text) t.RootFilterChar(c);
        t.RebuildRoot(*menu, true);
    }
    // Enter on a row, then what the loop does with it.
    bool Enter(const std::string& row) {
        CHECK(Press(*menu, row));
        if (t.ConsumeInlineDirty()) t.RebuildRoot(*menu);
        return t.TakeJump(*menu);
    }
};

void TestRemovedHotkeyDoesNotOpenTheNext() {
    Fixture fx;
    for (const char* id : {"player.god", "player.heal", "veh.nitro"}) {
        trainer::Trainer::HkBind b;
        b.id = id, b.key = 0x70 + static_cast<int>(fx.t.hk_.size());
        fx.t.hk_.push_back(b);
    }
    fx.Rebuild();
    CHECK(Press(*fx.menu, "Settings") && Press(*fx.menu, "Hotkeys") && Press(*fx.menu, "player.god"));
    CHECK(Mark(*fx.menu, "Remove this hotkey"));
    fx.Rebuild();
    CHECK(fx.menu->Current().Title() == "Hotkey" && Row(*fx.menu).label == "Remove this hotkey");
    fx.menu->Handle(Action::Select);
    fx.Rebuild();
    CHECK(fx.t.hk_.size() == 2 && fx.menu->Current().Title() == "Hotkeys");
    fx.menu->Handle(Action::Select);
    CHECK(fx.t.hk_.size() == 2);
}

void TestHomeSearchSurvivesARebuild() {
    Fixture fx;
    fx.Type("nitro");
    CHECK(Mark(*fx.menu, "veh.nitropower"));
    const std::size_t rows = fx.menu->Current().Items().size();
    fx.Rebuild();
    CHECK(fx.t.RootSearchActive() && fx.menu->Root().Items()[0].label == "Search: nitro_");
    CHECK(fx.menu->Current().Items().size() == rows && Row(*fx.menu).id == "veh.nitropower");
}

void TestHomeSearchOpensNestedRows() {
    struct { const char* text; const char* id; const char* page; } const rows[] = {
        {"nitro", "veh.nitro", "Speed & power"},
        {"hazard", "veh.hazards", "Lights"},
        {"invincible", "player.god", "Player Mods"},
        {"search vehicles", "spawn.vsearch", "Vehicle Spawner"},
        {"game speed", "time.scale", "WORLD"}};
    for (const auto& r : rows) {
        Fixture fx;
        fx.Type(r.text);
        const int before = g_calls;
        CHECK(fx.Enter(r.id));
        CHECK(fx.menu->IsOpen() && fx.menu->Current().Title() == r.page && !fx.t.RootSearchActive());
        CHECK(Row(*fx.menu).id == r.id || fx.menu->Cursor() == 0);
        CHECK(g_calls == before && !fx.t.Find(r.id)->on);
    }
}

void TestHomeSearchSaysWhenThereIsNoRow() {
    Fixture fx;
    const std::string id = "spawn.deletepeds";
    fx.Type(fx.t.Find(id)->label);
    const std::string bar = fx.menu->Root().Items()[0].label;
    const int before = g_calls;
    CHECK(!fx.Enter(id));
    CHECK(g_calls == before && fx.t.RootSearchActive());
    CHECK(fx.menu->Root().Items()[0].label == bar && Row(*fx.menu).id == id);
    fx.t.Tick();
    CHECK(fx.t.Notice().find("NO ROW") != std::string::npos);
}

}

int main() {
    static shvi_api api = MakeApi();
    shvi::api() = &api;
    TestRebuildNeverOpensAnotherEntry();
    TestRebuildKeepsRowAndScroll();
    TestNumericPathStillOpensRows();
    TestLeftRightOnlyChangesItsOwnRow();
    TestRemovedHotkeyDoesNotOpenTheNext();
    TestHomeSearchSurvivesARebuild();
    TestHomeSearchOpensNestedRows();
    TestHomeSearchSaysWhenThereIsNoRow();
    std::printf("menu tests: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
