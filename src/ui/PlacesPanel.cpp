#include "PlacesPanel.h"
#include <imgui.h>
#include <cstring>
#include "Bodies.h"
#include "SkyObjects.h"

static int click = -1;      // нажатие из командной строки: какая кнопка по счёту

// ряд кнопок одной ширины, по сколько влезет
static bool Cell(const char* name, int i, float minW = 150.0f) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float full = ImGui::GetContentRegionAvail().x;
    static float rowW = 0.0f; static int cols = 1;
    if (i == 0) { cols = (int)((full + st.ItemSpacing.x) / (minW + st.ItemSpacing.x)); if (cols < 1) cols = 1; rowW = (full - st.ItemSpacing.x * (cols - 1)) / cols; }
    if (i % cols) ImGui::SameLine();
    const bool auto_ = click >= 0 && click-- == 0;
    return ImGui::Button(name, ImVec2(rowW, 0.0f)) || auto_;
}

static void LeaveBodies(SimulationState& s) {
    s.life.on = false;
    s.binary = false;
    bodies::Preset(s, bodies::kPresets);      // такого номера нет: просто убирает тела и возвращает небо
    s.bodySel = -1;
}

static void ToHole(SimulationState& s, int disk) {
    LeaveBodies(s);
    s.bhOn = true; s.diskOn = true; s.jetsOn = true; s.skyPlace = 0;
    SetDiskMode(s, disk);
}

static void ToPlanet(SimulationState& s, int body) {
    const bool here = s.realUnits && !s.bodies.empty() && std::strcmp(s.bodies[0].name, u8"Солнце") == 0;
    s.life.on = false; s.skyPlace = 0;
    if (here && body < (int)s.bodies.size()) { s.bodyViewRequest = body; return; }
    SetDiskMode(s, 0); s.quasarViewRequest = false;
    s.bhOn = false;
    s.bodyPresetRequest = 4; s.bodyPresetView = body;
}

void PlacesPanel::Sky(SimulationState& s, const int* obj, int n) {
    for (int i = 0; i < n; i++) {
        if (!Cell(skyobj::Name(obj[i]), i, 200.0f)) continue;
        SetDiskMode(s, 0); s.quasarViewRequest = false;
        LeaveBodies(s);
        s.bhOn = false; s.skyVolumes = true;
        if (s.skyMode == 1 || s.skyMode == 2) s.skyMode = 4;
        s.skyObject = obj[i];
        (fly ? s.flyRequest : s.teleportRequest) = obj[i];
    }
}

void PlacesPanel::Draw(SimulationState& s) {
    if (ImGui::GetFrameCount() > 8) { click = s.placeClick; s.placeClick = -1; }
    ImGui::SeparatorText(u8"Чёрные дыры");
    if (Cell(u8"Тонкий диск", 0)) ToHole(s, 0);
    if (Cell(u8"Квазар", 1)) ToHole(s, 1);
    if (Cell(u8"Как в «Интерстелларе»", 2)) ToHole(s, 2);
    if (Cell(u8"Две дыры", 3)) { ToHole(s, 0); s.binary = true; s.binViewRequest = true; }

    ImGui::SeparatorText(u8"Солнечная система");
    static const struct { const char* n; int body; } pl[] = {{u8"Солнце", 0}, {u8"Меркурий", 1}, {u8"Венера", 2}, {u8"Земля", 3}, {u8"Луна", 10},
        {u8"Марс", 4}, {u8"Юпитер", 5}, {u8"Сатурн", 6}, {u8"Уран", 7}, {u8"Нептун", 8}};
    for (int i = 0; i < 10; i++) if (Cell(pl[i].n, i, 110.0f)) ToPlanet(s, pl[i].body);

    ImGui::SeparatorText(u8"Туманности");
    static const int neb[] = {7, 5, 11, 34, 8, 6, 4, 9, 10, 12, 29, 30, 31, 32, 33};
    Sky(s, neb, IM_ARRAYSIZE(neb));

    ImGui::SeparatorText(u8"Галактики");
    static const int gal[] = {0, 2, 16, 17, 19, 20, 21, 22, 25, 26, 15, 14, 3, 13, 27, 1};
    ImGui::PushID("gal");
    Sky(s, gal, IM_ARRAYSIZE(gal));
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::Checkbox(u8"Лететь, а не прыгать", &fly);
}
