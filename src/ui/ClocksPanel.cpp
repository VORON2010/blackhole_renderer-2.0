#include "ClocksPanel.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>
#include "../SingularityMap.h"
#include "../Binary.h"
#include "../Star.h"
#include "../Tde.h"
#include "../Bodies.h"

static void FormatTime(double sec, char* out, size_t n) {
    double a = sec < 0 ? -sec : sec;
    if (a < 120) std::snprintf(out, n, u8"%.1f с", sec);
    else if (a < 7200) std::snprintf(out, n, u8"%.1f мин", sec / 60);
    else if (a < 172800) std::snprintf(out, n, u8"%.1f ч", sec / 3600);
    else if (a < 3.156e7 * 2) std::snprintf(out, n, u8"%.1f сут", sec / 86400);
    else if (a < 3.156e10) std::snprintf(out, n, u8"%.1f лет", sec / 3.156e7);
    else if (a < 3.156e13) std::snprintf(out, n, u8"%.2f тыс. лет", sec / 3.156e10);
    else std::snprintf(out, n, u8"%.3g лет", sec / 3.156e7);
}

// Окошко с часами и приборами поверх кадра.
void ClocksPanel::Draw(SimulationState& s) {
    if (!s.showClocks || s.tessBlend > 0.5f || !s.bhOn) return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16, 16), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("clocks", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    char a[48], b[48];
    FormatTime(s.clockTau, a, sizeof(a));
    FormatTime(s.clockFar, b, sizeof(b));
    ImGui::Text(u8"твои часы       %s", a);
    ImGui::Text(u8"вдали прошло    %s", b);

    float m = 0.5f * s.bhSize, sp = s.spin * m;
    float rp = m + std::sqrt(std::fmax(m*m - sp*sp, 0.0f)), rm = m - std::sqrt(std::fmax(m*m - sp*sp, 0.0f));
    float r = s.readR;
    if (s.ff.whiteHoleTimer > 0) { s.ff.whiteHoleTimer -= io.DeltaTime;
        ImGui::TextColored(ImVec4(0.9f, 0.95f, 1, 1), u8"вылет из белой дыры: следующая вселенная №%d", s.ff.universe); }
    if (s.ff.hitSingularity) {
        ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), u8"сингулярность: здесь ОТО перестаёт работать");
        ImGui::TextDisabled(u8"в кольцо попадают только по экватору, Ctrl+R - заново");
    }
    else if (r < 0) ImGui::TextColored(ImVec4(0.6f, 0.8f, 1, 1), u8"вселенная r < 0: масса здесь отталкивает");
    else if (r < rm) ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.45f, 1), u8"под внутренним горизонтом, рядом кольцо");
    else if (r < rp) ImGui::TextColored(ImVec4(0.95f, 0.6f, 0.4f, 1), u8"под горизонтом: r стало временем, назад нельзя");
    else if (!s.readCanHover) ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.5f, 1), u8"эргосфера: стоять на месте нельзя");
    else if (s.readDtdtau > 0) ImGui::Text(u8"время вдали идёт в %.2f раза быстрее", s.readDtdtau);
    if (s.ff.active && r > 0) ImGui::Text(u8"dt/dτ = %.2f", s.readDtdtau);
    ImGui::Text(u8"r = %.3f Rs   (горизонт %.3f)", r / (2.0f * m), rp / (2.0f * m));
    if (s.readTidalG > 1e-3f) ImGui::Text(u8"прилив на тело 2 м: %.3g g%s", s.readTidalG, s.readTidalG > 10 ? u8"  - разрывает" : "");
    ImGui::TextDisabled(s.ff.active ? u8"свободное падение (G - зависнуть)" : u8"на месте (G - отпустить двигатели)");
    ImGui::End();
}
