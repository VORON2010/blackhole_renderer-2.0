#include "LifePanel.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include "StarEvolution.h"
#include "SpectralLUT.h"

static life::StarEvolution& Track(const SimulationState& s) {
    static life::StarEvolution e(1.0f, 1.0f, 0.0f);
    static float m = -1, z = -1, w = -1;
    if (m != s.life.mass || z != s.life.metal || w != s.life.rot) { m = s.life.mass; z = s.life.metal; w = s.life.rot; e.Set(m, z, w); }
    return e;
}

static void Age(double myr, char* out, size_t n) {
    if (myr < 0.1) std::snprintf(out, n, u8"%.1f тыс. лет", myr * 1000.0);
    else if (myr < 1000.0) std::snprintf(out, n, u8"%.3g млн лет", myr);
    else std::snprintf(out, n, u8"%.2f млрд лет", myr / 1000.0);
}

void LifePanel::Draw(SimulationState& s) {
    StarLife& L = s.life;
    if (!ImGui::CollapsingHeader(u8"Жизнь звезды", L.on ? ImGuiTreeNodeFlags_DefaultOpen : 0)) return;
    if (ImGui::Checkbox(u8"Показать##life", &L.on) && L.on) { L.phase = 0.0f; L.play = true; }
    if (!L.on) { ImGui::TextDisabled(u8"от сжатия облака до белого карлика, пульсара или дыры"); return; }
    int i = 0;
    for (const life::StellarPreset& p : life::kPresets) {
        if (i++ % 4) ImGui::SameLine();
        if (ImGui::SmallButton(p.name)) { L.mass = p.mass; L.metal = p.metal; L.rot = p.rot; }
    }
    ImGui::SliderFloat(u8"Масса, M☉##life", &L.mass, 0.08f, 120.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat(u8"Металлы, доля солнечной", &L.metal, 0.01f, 3.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat(u8"Вращение, доля предельного", &L.rot, 0.0f, 0.95f, "%.2f");

    life::StarEvolution& e = Track(s);
    const life::Sample a = e.At(L.phase);
    char t[64]; Age(a.ageMyr, t, sizeof t);
    ImGui::SliderFloat(u8"Возраст##life", &L.phase, 0.0f, 1.0f, t);
    if (ImGui::Button(L.play ? u8"Пауза##life" : u8"Пуск##life")) { if (!L.play && L.phase >= 1.0f) L.phase = 0.0f; L.play = !L.play; }
    ImGui::SameLine(); if (ImGui::Button(u8"Перемотать до финала")) L.toFinale = true;
    ImGui::SameLine(); if (ImGui::Button(u8"Сначала##life")) { L.phase = 0.0f; L.play = true; }
    ImGui::SliderFloat(u8"Скорость##life", &L.speed, 0.1f, 5.0f, "x%.1f", ImGuiSliderFlags_Logarithmic);
    ImGui::Checkbox(u8"Камера отъезжает сама", &L.camera);

    const life::RemnantState& r = e.Final();
    ImGui::Separator();
    if (a.stage == life::Stage::Remnant) ImGui::Text("%s", r.type == life::RemnantType::WhiteDwarf ? u8"белый карлик, остывает" : r.type == life::RemnantType::NeutronStar ? u8"нейтронная звезда" : u8"чёрная дыра");
    else ImGui::Text("%s", life::StageName(a.stage, e.Mass()));
    ImGui::Text(u8"масса %.2f M☉", a.mass);
    if (a.stage == life::Stage::Remnant) ImGui::Text(r.type == life::RemnantType::BlackHole ? u8"горизонт %.0f км" : u8"радиус %.0f км", r.radiusKm);
    else ImGui::Text(u8"радиус %.3g R☉   светимость %.3g L☉", a.R, a.L);
    if (!(a.stage == life::Stage::Remnant && r.type == life::RemnantType::BlackHole)) {
        float c[3]; SpectralLUT::Color(a.T, c);
        ImGui::ColorButton("##T", ImVec4(std::pow(c[0], 0.4545f), std::pow(c[1], 0.4545f), std::pow(c[2], 0.4545f), 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(14, 14));
        ImGui::SameLine(); ImGui::Text(u8"%.0f К", a.T);
    }
    ImGui::TextDisabled(r.type == life::RemnantType::WhiteDwarf ? u8"станет белым карликом %.2f M☉, сбросит %.1f M☉" : r.type == life::RemnantType::NeutronStar ?
                        u8"станет нейтронной звездой %.2f M☉, разбросает %.1f M☉" : u8"станет дырой %.1f M☉, разбросает %.1f M☉", r.mass, r.ejecta);
    if (r.fizzled) ImGui::TextDisabled(u8"вспышка слабая: ядро проваливается почти целиком");
    if (r.type == life::RemnantType::BlackHole) ImGui::Checkbox(u8"Дыра кормится всё время", &L.awake);
    if (r.type == life::RemnantType::BlackHole && a.stage == life::Stage::Remnant) { ImGui::SameLine(); if (ImGui::SmallButton(u8"Накормить")) s.feedRequest = true; }
    Diagram(s);
    ImGui::TextDisabled(u8"размеры на экране сжаты, настоящие - на линейке внизу кадра");
}

// Размеры на экране сжаты, поэтому рядом - честная линейка, от десяти километров до тысячи Солнц
void LifePanel::Scale(SimulationState& s) {
    life::StarEvolution& e = Track(s);
    const life::Sample a = e.At(s.life.phase);
    const life::RemnantState& r = e.Final();
    const bool rem = r.type != life::RemnantType::WhiteDwarf && (a.stage == life::Stage::Remnant || (a.stage == life::Stage::Supernova && a.u > 0.10f));
    const double km = rem ? r.radiusKm : a.R * 695700.0;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const ImVec2 D = ImGui::GetIO().DisplaySize;
    const float w = std::fmin(0.46f * D.x, 620.0f), x0 = 0.5f * (D.x - w), y = D.y - 34.0f;
    auto X = [&](double v) { return x0 + w * (float)((std::log10(v) - 1.0) / 8.2); };
    const ImU32 c = IM_COL32(205, 205, 200, 150);
    d->AddLine(ImVec2(x0, y), ImVec2(x0 + w, y), c);
    static const struct { double km; const char* n; } m[] = {{12.0, u8"пульсар"}, {6371.0, u8"Земля"}, {69911.0, u8"Юпитер"}, {695700.0, u8"Солнце"}, {1.496e8, u8"орбита Земли"}};
    for (const auto& k : m) {
        float x = X(k.km); ImVec2 t = ImGui::CalcTextSize(k.n);
        d->AddLine(ImVec2(x, y - 4), ImVec2(x, y + 4), c); d->AddText(ImVec2(x - 0.5f * t.x, y + 7), c, k.n);
    }
    char t[64];
    if (km < 1000.0) std::snprintf(t, sizeof t, u8"%.0f км", km); else if (km < 50000.0) std::snprintf(t, sizeof t, u8"%.0f тыс. км", km / 1000.0);
    else std::snprintf(t, sizeof t, u8"%.3g R☉", km / 695700.0);
    float x = X(km); ImVec2 q = ImGui::CalcTextSize(t);
    d->AddTriangleFilled(ImVec2(x - 5, y - 13), ImVec2(x + 5, y - 13), ImVec2(x, y - 4), IM_COL32(235, 225, 205, 235));
    d->AddText(ImVec2(x - 0.5f * q.x, y - 30), IM_COL32(235, 225, 205, 235), t);
}

void LifePanel::Diagram(SimulationState& s) {
    life::StarEvolution& e = Track(s);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos(), sz(std::fmin(ImGui::GetContentRegionAvail().x, 400.0f), 190.0f);
    ImGui::Dummy(sz);
    d->AddRect(o, ImVec2(o.x + sz.x, o.y + sz.y), IM_COL32(110, 110, 110, 160));
    // по оси x температура растёт влево, как принято
    auto P = [&](float T, float L) {
        float x = (5.3f - std::log10(T)) / (5.3f - 3.3f), y = (7.0f - std::log10(L)) / 12.5f;
        return ImVec2(o.x + sz.x * std::fmin(std::fmax(x, 0.0f), 1.0f), o.y + sz.y * std::fmin(std::fmax(y, 0.0f), 1.0f));
    };
    ImVec2 prev;
    for (int i = 0; i <= 40; i++) {         // где стоят все молодые звёзды
        float M = 0.08f * std::pow(1500.0f, i / 40.0f), L = life::ZamsL(M);
        ImVec2 q = P(life::TeffOf(L, life::ZamsR(M)), L);
        if (i) d->AddLine(prev, q, IM_COL32(120, 120, 120, 120));
        prev = q;
    }
    const float end = e.Final().type == life::RemnantType::WhiteDwarf ? 1.0f : e.FinalePhase();
    for (int i = 0; i <= 240; i++) {
        float ph = end * i / 240.0f; life::Sample a = e.At(ph);
        ImVec2 q = P(a.T, a.L);
        if (i) d->AddLine(prev, q, ph <= s.life.phase ? IM_COL32(225, 215, 195, 230) : IM_COL32(150, 145, 135, 90), 1.3f);
        prev = q;
    }
    if (s.life.phase <= end) { life::Sample a = e.At(s.life.phase); d->AddCircleFilled(P(a.T, a.L), 3.5f, IM_COL32(255, 240, 210, 255)); }
    const ImU32 c = IM_COL32(170, 170, 170, 170);
    for (float T : {100000.0f, 30000.0f, 10000.0f, 5000.0f, 3000.0f}) {
        ImVec2 q = P(T, 1e-5f); char t[12]; std::snprintf(t, sizeof t, "%g", T);
        d->AddLine(ImVec2(q.x, o.y + sz.y - 4), ImVec2(q.x, o.y + sz.y), c); d->AddText(ImVec2(q.x - 12, o.y + sz.y - 18), c, t);
    }
    for (int k = -4; k <= 6; k += 2) {
        ImVec2 q = P(2000.0f, std::pow(10.0f, (float)k)); char t[12]; std::snprintf(t, sizeof t, "1e%d", k);
        d->AddLine(ImVec2(o.x, q.y), ImVec2(o.x + 4, q.y), c); d->AddText(ImVec2(o.x + 6, q.y - 7), c, t);
    }
}
