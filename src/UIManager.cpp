#include "UIManager.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <glad/glad.h>
#include <math.h>
#include <cstdio>
#include <cmath>
#include "SingularityMap.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"

void UIManager::Init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // кириллица + греческие буквы (τ) + стрелки и знаки
    static ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder rb;
    rb.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    static const ImWchar extra[] = {0x0370, 0x03FF, 0x2000, 0x209F, 0x2190, 0x22FF, 0};
    rb.AddRanges(extra);
    rb.BuildRanges(&ranges);
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\Arial.ttf", 16.0f, NULL, ranges.Data);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.06f, 0.06f, 0.94f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.16f, 0.17f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.28f, 0.28f, 0.30f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.04f, 0.04f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.04f, 0.04f, 0.04f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.70f, 0.70f, 0.70f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.27f, 0.27f, 0.29f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.33f, 0.33f, 0.35f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.18f, 0.18f, 0.19f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.27f, 0.27f, 0.29f, 1.00f);
}

void UIManager::Shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void UIManager::NewFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

// Время в человеческом виде: от секунд до миллиардов лет.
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
static void DrawClocks(SimulationState& s) {
    if (!s.showClocks || s.tessBlend > 0.5f) return;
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

// Карта: вид сверху и сбоку. Расстояние по логарифму, иначе горизонт и камера
// вдали не помещаются вместе. Центр - центр масс пары (или сама дыра).
namespace {
struct MapView {
    ImVec2 c;       // центр на экране
    float R;        // радиус области, px
    float r0, rMax; // масштаб логарифма
    float Map(float r) const { return R * std::log1p(std::fmax(r, 0.0f) / r0) / std::log1p(rMax / r0); }
    ImVec2 P(float x, float y) const {
        float r = std::sqrt(x * x + y * y);
        if (r < 1e-6f) return c;
        float k = Map(r) / r;
        return ImVec2(c.x + x * k, c.y + y * k);
    }
};

void DashedCircle(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float th = 1.0f) {
    const int n = 48;
    for (int i = 0; i < n; i += 2) {
        float a0 = 6.2831853f * i / n, a1 = 6.2831853f * (i + 1) / n;
        dl->AddLine(ImVec2(c.x + r * std::cos(a0), c.y + r * std::sin(a0)), ImVec2(c.x + r * std::cos(a1), c.y + r * std::sin(a1)), col, th);
    }
}

// Радиус фотонной орбиты Керра в экваторе: прямая и обратная.
float PhotonOrbit(float m, float a, bool prograde) {
    float x = std::fmin(std::fabs(a) / m, 1.0f);
    return 2.0f * m * (1.0f + std::cos(2.0f / 3.0f * std::acos(prograde ? -x : x)));
}
}

static void DrawMap(SimulationState& s) {
    if (!s.showMap) return;
    bool beyond = s.tessBlend > 0.5f;   // камера за сингулярностью - на карте она в кольце
    ImGuiIO& io = ImGui::GetIO();
    const float W = 540.0f, H = 290.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16, io.DisplaySize.y - 16), ImGuiCond_Always, ImVec2(1, 1));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("map", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();

    binary::Derived bd = binary::Compute(s);
    float m1 = 0.5f * s.bhSize, a1 = s.spin * m1;
    float h1[3] = {0, 0, 0}, h2[3] = {0, 0, 0};
    if (s.binary) for (int i = 0; i < 3; i++) { h1[i] = bd.r1[i]; h2[i] = bd.r2[i]; }
    float ring[3] = {h1[0] + 0.5f * s.bhSize * s.spin, h1[1], h1[2]};
    const float* cam = beyond ? ring : s.camPos;
    float camR = std::sqrt(cam[0] * cam[0] + cam[1] * cam[1] + cam[2] * cam[2]);
    float rMax = std::fmax(std::fmax(camR * 1.25f, s.outerRadiusRs * 1.15f), s.binary ? s.bh2Dist * 1.2f : 0.0f);
    rMax = std::fmax(rMax, 6.0f * m1);

    const ImU32 cGrid = IM_COL32(255, 255, 255, 28), cText = IM_COL32(200, 205, 215, 200);
    const ImU32 cDisk = IM_COL32(255, 170, 80, 110), cDisk2 = IM_COL32(255, 140, 60, 110);
    const ImU32 cHor = IM_COL32(255, 90, 80, 255), cErgo = IM_COL32(140, 230, 150, 170);
    const ImU32 cPh = IM_COL32(250, 220, 110, 150), cIsco = IM_COL32(110, 200, 255, 170);
    const ImU32 cJet = IM_COL32(150, 190, 255, 120), cCam = IM_COL32(255, 255, 255, 255);

    for (int side = 0; side < 2; side++) {
        MapView v;
        v.R = H * 0.5f - 26.0f;
        v.c = ImVec2(o.x + W * (side == 0 ? 0.27f : 0.73f), o.y + H * 0.5f + 6.0f);
        v.r0 = m1; v.rMax = rMax;
        dl->AddText(ImVec2(v.c.x - 24, o.y + 6), cText, side == 0 ? u8"сверху" : u8"сбоку");

        // кольца масштаба: 1, 10, 100 Rs
        for (float rs = 1.0f; rs <= rMax / s.bhSize * 1.01f; rs *= 10.0f) {
            float rp = v.Map(rs * s.bhSize);
            dl->AddCircle(v.c, rp, cGrid, 64, 1.0f);
            char t[16]; std::snprintf(t, sizeof(t), "%g", rs);
            dl->AddText(ImVec2(v.c.x + rp * 0.707f + 2, v.c.y - rp * 0.707f - 14), cGrid | IM_COL32(0, 0, 0, 120), t);
        }

        // точка на карте: сверху (x, z), сбоку (x, -y)
        auto at = [&](const float* p) { return side == 0 ? v.P(p[0], p[2]) : v.P(p[0], -p[1]); };
        auto hole = [&](const float* hp, float m, float spin, float rin, float rout, ImU32 dc, bool main) {
            float a = spin * m;
            float rp = m + std::sqrt(std::fmax(m * m - a * a, 0.0f));
            ImVec2 hc = at(hp);
            float d = std::sqrt(hp[0] * hp[0] + hp[1] * hp[1] + hp[2] * hp[2]);
            float base = v.Map(d);
            auto rad = [&](float r) { return std::fmax(v.Map(d + r) - base, 1.5f); };
            if (side == 0) {
                float ri = rad(rin), ro = rad(rout);
                dl->AddCircle(hc, 0.5f * (ri + ro), dc, 64, ro - ri);
            } else {
                float ri = rad(rin), ro = rad(rout);
                dl->AddLine(ImVec2(hc.x - ro, hc.y), ImVec2(hc.x - ri, hc.y), dc, 3.0f);
                dl->AddLine(ImVec2(hc.x + ri, hc.y), ImVec2(hc.x + ro, hc.y), dc, 3.0f);
                if (main ? s.jetBrightmut > 0.0f : s.bh2Jets) {
                    float jl = rad(3.0f * rout * s.jetLength);
                    dl->AddLine(ImVec2(hc.x, hc.y - rad(rp)), ImVec2(hc.x, hc.y - jl), cJet, 2.0f);
                    dl->AddLine(ImVec2(hc.x, hc.y + rad(rp)), ImVec2(hc.x, hc.y + jl), cJet, 2.0f);
                }
            }
            DashedCircle(dl, hc, rad(PhotonOrbit(m, a, true)), cPh);
            DashedCircle(dl, hc, rad(PhotonOrbit(m, a, false)), cPh);
            dl->AddCircle(hc, rad(binary::Isco(m, spin)), cIsco, 48, 1.0f);
            dl->AddCircle(hc, rad(2.0f * m), cErgo, 48, 1.0f);
            dl->AddCircleFilled(hc, rad(rp), IM_COL32(0, 0, 0, 255), 32);
            dl->AddCircle(hc, rad(rp), cHor, 32, 1.5f);
        };

        if (s.binary) {
            // орбиты обеих дыр вокруг центра масс
            float r1 = std::sqrt(h1[0] * h1[0] + h1[2] * h1[2]), r2 = std::sqrt(h2[0] * h2[0] + h2[2] * h2[2]);
            if (side == 0) { DashedCircle(dl, v.c, v.Map(r1), cGrid); DashedCircle(dl, v.c, v.Map(r2), cGrid); }
            else dl->AddLine(ImVec2(v.c.x - v.Map(r2), v.c.y), ImVec2(v.c.x + v.Map(r2), v.c.y), cGrid, 1.0f);
            if (s.bh2Disk) hole(h2, bd.m2, s.bh2Spin, 2.0f * s.bhSize * bd.m2 / m1, bd.disk2Outer, cDisk2, false);
            else hole(h2, bd.m2, s.bh2Spin, 0.0f, 0.0f, 0, false);
            hole(h1, m1, s.spin, 2.0f * s.bhSize, std::fmax(bd.disk1Outer, 3.0f * s.bhSize), cDisk, true);
        } else {
            hole(h1, m1, s.spin, 2.0f * s.bhSize, s.outerRadiusRs, cDisk, true);
        }

        // камера и её поле зрения (60 градусов)
        ImVec2 pc = at(cam);
        float fx = side == 0 ? s.camFwd[0] : s.camFwd[0], fy = side == 0 ? s.camFwd[2] : -s.camFwd[1];
        float fl = std::sqrt(fx * fx + fy * fy);
        if (fl > 1e-3f) {
            fx /= fl; fy /= fl;
            float L = 26.0f, ca = std::cos(0.5236f), sa = std::sin(0.5236f);
            ImVec2 l(pc.x + L * (fx * ca - fy * sa), pc.y + L * (fx * sa + fy * ca));
            ImVec2 r(pc.x + L * (fx * ca + fy * sa), pc.y + L * (-fx * sa + fy * ca));
            dl->AddTriangleFilled(pc, l, r, IM_COL32(255, 255, 255, 40));
            dl->AddLine(pc, l, IM_COL32(255, 255, 255, 120));
            dl->AddLine(pc, r, IM_COL32(255, 255, 255, 120));
        }
        dl->AddCircleFilled(pc, 4.0f, cCam, 12);
    }

    // подписи
    char t[96];
    if (beyond) std::snprintf(t, sizeof(t), u8"камера: за сингулярностью");
    else std::snprintf(t, sizeof(t), u8"камера: r = %.2f Rs", s.readR / (2.0f * m1));
    dl->AddText(ImVec2(o.x + 10, o.y + H - 20), cText, t);
    const char* names[] = {u8"горизонт", u8"эрго", u8"фотоны", "ISCO"};
    float lw = 0.0f;
    for (const char* n : names) lw += 22 + ImGui::CalcTextSize(n).x;
    float lx = o.x + W - 10 - lw, ly = o.y + H - 20;
    auto key = [&](ImU32 c, const char* name) {
        dl->AddRectFilled(ImVec2(lx, ly + 5), ImVec2(lx + 10, ly + 11), c);
        dl->AddText(ImVec2(lx + 13, ly), cText, name);
        lx += 14 + ImGui::CalcTextSize(name).x + 8;
    };
    key(cHor, names[0]); key(cErgo, names[1]); key(cPh, names[2]); key(cIsco, names[3]);
    ImGui::End();
}

void UIManager::Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW) {
    if (state.showSettings) {
        ImGui::Begin(u8"Панель Управления", &state.showSettings, ImGuiWindowFlags_AlwaysAutoResize);

        if (ImGui::Button(u8"Сбросить сцену (Ctrl+R)")) state.resetRequest = true;

        if (ImGui::CollapsingHeader(u8"Физика Черной Дыры", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat(u8"Масса ЧД (размер)", &state.bhSize, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Размер диска", &state.outerRadiusRs, 5.0f, 50.0f);
            ImGui::SliderFloat(u8"Спин (Вращение a)", &state.spin, 0.0f, 0.999f);
            ImGui::SliderFloat(u8"Заряд (Q)", &state.q, 0.0f, 1.0f);
            if (state.spin * state.spin + state.q * state.q > 1.0f)
                ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.45f, 1), u8"a² + Q² > 1: горизонта нет, это голая сингулярность (макс. заряд при этом спине %.3f)",
                                   std::sqrt(std::fmax(1.0f - state.spin * state.spin, 0.0f)));
            ImGui::SliderFloat(u8"Темп аккреции", &state.accretionRate, 0.0f, 0.005f, "%.5f");
            ImGui::SliderFloat(u8"Яркость диска", &state.brightmut, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Яркость джетов", &state.jetBrightmut, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Длина джетов", &state.jetLength, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Ширина джетов", &state.jetWidth, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Плотность (Тьма)", &state.darkmut, 0.0f, 2.0f);
            ImGui::SliderFloat(u8"Доплеровское покраснение", &state.reddening, 0.0f, 1.0f);
            ImGui::Checkbox(u8"Доплер цветом (к нам синее, от нас краснее)", &state.dopplerColor);
            if (state.dopplerColor) ImGui::SliderFloat(u8"Сила доплера", &state.dopplerStrength, 0.1f, 1.0f);
            ImGui::SliderFloat(u8"Насыщенность цвета", &state.saturation, 0.0f, 2.0f);
            ImGui::ColorEdit3(u8"Цвет плазмы", state.diskColor);
            ImGui::SliderFloat(u8"Скорость вращения диска", &state.diskRotSpeed, 0.0f, 60.0f);
        }

        if (ImGui::CollapsingHeader(u8"Двойная система", state.binary ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
            // готовые пары: масса второй, спины, расстояние, сближение
            auto preset = [&](float q, float s1, float s2, float dist, bool insp, float boost) {
                state.binary = true; state.bh2Mass = q; state.spin = s1; state.bh2Spin = s2;
                state.bh2Dist = state.bh2DistStart = dist; state.inspiral = insp; state.gwBoost = boost;
                state.merged.timer = 0.0f;
            };
            if (ImGui::Button(u8"Равные массы")) preset(1.0f, 0.7f, 0.7f, 30.0f, false, 30.0f);
            ImGui::SameLine();
            if (ImGui::Button(u8"Лёгкая спутница")) preset(0.25f, 0.95f, 0.3f, 24.0f, false, 30.0f);
            ImGui::SameLine();
            if (ImGui::Button(u8"Тесная пара")) preset(0.8f, 0.6f, 0.5f, 16.0f, false, 30.0f);
            ImGui::SameLine();
            if (ImGui::Button(u8"Широкая пара")) preset(0.5f, 0.9f, 0.9f, 60.0f, false, 30.0f);

            ImGui::Checkbox(u8"Вторая чёрная дыра", &state.binary);
            if (state.binary) {
                ImGui::SliderFloat(u8"Масса второй (доля)", &state.bh2Mass, 0.05f, 1.0f);
                ImGui::SliderFloat(u8"Спин второй", &state.bh2Spin, 0.0f, 0.99f);
                ImGui::SliderFloat(u8"Расстояние, Rs", &state.bh2Dist, binary::MinDist(state), 80.0f);
                ImGui::SliderFloat(u8"Скорость орбиты", &state.orbitSpeed, 0.0f, 6.0f);
                ImGui::Checkbox(u8"Диск у второй", &state.bh2Disk);
                ImGui::SameLine();
                ImGui::Checkbox(u8"Джеты у второй", &state.bh2Jets);
                if (state.bh2Disk) ImGui::ColorEdit3(u8"Цвет диска второй", state.bh2Tint, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                if (ImGui::Button(u8"Вид на пару сбоку")) state.binViewRequest = true;
                ImGui::Checkbox(u8"Сближение (гравитационные волны, до упора без слияния)", &state.inspiral);
                if (state.inspiral)
                    ImGui::SliderFloat(u8"Ускорение сближения", &state.gwBoost, 1.0f, 100000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);

                binary::Derived bd = binary::Compute(state);
                float ts = binary::TimeScale(state);
                ImGui::TextDisabled(u8"период орбиты: %.1f с   гравволны: %.4f /M", 6.2831853f / (bd.omega * ts), bd.fGw);
                ImGui::TextDisabled(u8"диски обрезаны полостью Роша: %.1f и %.1f Rs", bd.disk1Outer, bd.disk2Outer);
                if (state.inspiral) ImGui::TextDisabled(u8"сближаются, остановятся на %.1f Rs", binary::MinDist(state));
            }
            if (state.binary || state.gwAmp > 0.0f) {
                ImGui::Separator();
                ImGui::Checkbox(u8"Волны на небе", &state.gwShow); ImGui::SameLine();
                ImGui::Checkbox(u8"Звук волн", &state.gwSound);
                if (state.gwShow) ImGui::SliderFloat(u8"Усиление для глаза", &state.gwVisBoost, 1.0f, 400.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
                if (state.gwSound) {
                    ImGui::SliderFloat(u8"Громкость", &state.gwVolume, 0.0f, 1.0f);
                    ImGui::SliderFloat(u8"Высота (во сколько раз)", &state.gwPitch, 2000.0f, 40000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
                }
                ImGui::TextDisabled(u8"h на расстоянии камеры ~ %.1e (без усиления)", state.gwAmp / std::fmax(std::sqrt(state.camPos[0]*state.camPos[0] + state.camPos[1]*state.camPos[1] + state.camPos[2]*state.camPos[2]), 4.0f));
            }
            if (state.merged.timer > 0.0f)
                ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.45f, 1), u8"Слияние: масса %.3f, спин %.2f, ушло в гравволны %.1f%%",
                                   state.merged.mass, state.merged.spin, 100.0f * state.merged.radiated / (state.merged.mass + state.merged.radiated));
        }

        if (ImGui::CollapsingHeader(u8"Дыра ест звезду", state.tdeOn ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
            const tde::Sim& ts = tde::G();
            {
                const char* modes[] = {u8"Кинематографичный", u8"Реалистичный", u8"Статичный"};
                int m = state.tdeMode;
                if (ImGui::Combo(u8"Тип поедания", &m, modes, 3)) {
                    if (m == 2) { state.staticEatRequest = true; }
                    else { state.tdeMode = m; state.tdeOn = true; state.tdeRequest = true; state.starOn = false; }
                }
            }
            if (ImGui::Button(ts.active ? u8"Заново" : u8"Бросить звезду в дыру")) { state.tdeOn = true; state.tdeRequest = true; state.starOn = false; }
            ImGui::SameLine();
            if (ImGui::Button(u8"Вид")) state.tdeViewRequest = true;
            if (state.tdeOn) { ImGui::SameLine(); if (ImGui::Button(u8"Убрать")) state.tdeOn = false; }
            ImGui::Checkbox(u8"Камера следит", &state.tdeFollow);
            ImGui::SliderFloat(u8"Скорость событий", &state.tdeSpeed, 5.0f, 300.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat(u8"Радиус звезды", &state.tdeStarR, 1.0f, 6.0f);
            ImGui::SliderFloat(u8"Глубина пролёта", &state.tdeBeta, 1.0f, 2.5f);
            ImGui::SliderFloat(u8"Наклон орбиты, °", &state.tdeIncl, 0.0f, 80.0f);
            ImGui::SliderFloat(u8"Откуда летит, °", &state.tdeOmega, -180.0f, 180.0f);
            ImGui::SliderFloat(u8"Закручивание в кольцо", &state.tdeCirc, 0.2f, 4.0f);
            ImGui::SliderFloat(u8"Температура звезды, К", &state.starTemp, 3000.0f, 12000.0f, "%.0f");
            ImGui::SliderFloat(u8"Яркость звезды", &state.starBright, 0.2f, 3.0f);
            if (ts.active) {
                if (!ts.disrupted) ImGui::TextDisabled(u8"звезда падает, до дыры %.0f Rs", std::sqrt(ts.sx[0]*ts.sx[0] + ts.sx[1]*ts.sx[1] + ts.sx[2]*ts.sx[2]) / state.bhSize);
                else ImGui::TextDisabled(u8"звезда разорвана, у дыры ещё %d кусков газа из %d", ts.aliveBound, tde::N);
            }
            ImGui::TextDisabled(u8"Изменения орбиты - с кнопки «Заново»");
        }

        if (ImGui::CollapsingHeader(u8"Звезда рядом", state.starOn ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
            if (ImGui::Button(u8"Статичное поедание")) state.staticEatRequest = true;
            ImGui::SameLine(); ImGui::TextDisabled(u8"звезда без конца перетекает в диск");
            ImGui::Checkbox(u8"Звезда", &state.starOn);
            if (state.starOn) {
                ImGui::SameLine();
                if (ImGui::Button(u8"Вид на звезду")) state.starViewRequest = true;
                ImGui::SliderFloat(u8"Расстояние до дыры, Rs", &state.starDist, std::fmax(1.5f * state.outerRadiusRs, 12.0f * state.bhSize), 150.0f);
                ImGui::SliderFloat(u8"Масса звезды (доля дыры)", &state.starQ, 0.02f, 0.6f);
                ImGui::SliderFloat(u8"Заполнение полости Роша", &state.starFill, 0.5f, 1.0f);
                ImGui::SliderFloat(u8"Температура, К", &state.starTemp, 3000.0f, 12000.0f, "%.0f");
                ImGui::SliderFloat(u8"Яркость звезды", &state.starBright, 0.2f, 3.0f);
                ImGui::SliderFloat(u8"Скорость орбиты звезды", &state.starOrbitSpeed, 0.0f, 6.0f);
                ImGui::Checkbox(u8"Поглощение (орбита сжимается, звезда перетекает в диск)", &state.starConsume);
                if (state.starConsume) { ImGui::SameLine(); ImGui::Checkbox(u8"Орбита стоит", &state.starStatic); }
                if (state.starConsume) ImGui::SliderFloat(u8"Скорость поглощения", &state.starConsumeSpeed, 0.1f, 10.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
                if (state.starLife < 1.0f) {
                    ImGui::ProgressBar(state.starLife, ImVec2(-1, 0), u8"осталось звезды");
                    if (ImGui::Button(u8"Новая звезда")) { state.starLife = 1.0f; state.starConsume = false; state.starDist = state.starDist0; }
                }
                star::Derived sd = star::Compute(state, false);
                ImGui::TextDisabled(u8"радиус звезды %.1f Rs, L1 в %.1f Rs от дыры", sd.rPole, sd.xL1);
                ImGui::TextDisabled(u8"период орбиты: %.0f с", 6.2831853f / (sd.omega * star::TimeScale(state)));
                if (sd.flow <= 0.0f) ImGui::TextDisabled(u8"звезда меньше полости - газ не течёт");
            }
        }

        if (ImGui::CollapsingHeader(u8"Полёт и часы", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!state.ff.active) {
                if (ImGui::Button(u8"Свободное падение (G)")) state.ffRequest = 1;
                ImGui::SameLine();
                if (ImGui::Button(u8"Круговая орбита здесь")) state.ffRequest = 2;
                ImGui::SliderFloat(u8"Начальная скорость, c", &state.ffSpeed, 0.0f, 0.9f);
            } else {
                if (ImGui::Button(u8"Включить двигатели и зависнуть (G)")) state.ffRequest = -1;
                ImGui::SliderFloat(u8"Тяга WASD", &state.ffThrust, 0.0f, 0.2f, "%.3f");
            }
            ImGui::SliderFloat(u8"Скорость времени", &state.ffTimeScale, 0.2f, 40.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat(u8"Масса дыры, Солнц", &state.massSun, 10.0f, 1.0e10f, "%.3g", ImGuiSliderFlags_Logarithmic);
            ImGui::Checkbox(u8"Часы на экране", &state.showClocks);
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"обнулить часы")) { state.clockTau = 0; state.clockFar = 0; }
            ImGui::Checkbox(u8"Гул по физике", &state.droneSound);
            if (state.droneSound) {
                ImGui::SameLine();
                ImGui::TextDisabled(u8"тон x%.2f", state.droneShift);
                ImGui::SliderFloat(u8"Громкость гула", &state.droneVolume, 0.0f, 1.0f);
            }
        }

        if (ImGui::CollapsingHeader(u8"За сингулярностью", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::RadioButton(u8"По физике", &state.interiorMode, 2); ImGui::SameLine();
            ImGui::RadioButton(u8"Фрактал", &state.interiorMode, 1); ImGui::SameLine();
            ImGui::RadioButton(u8"Тессеракт", &state.interiorMode, 0);
            if (state.interiorMode == 2)
                ImGui::TextWrapped(u8"Падай клавишей G: дальше всё считает ОТО - внутренний горизонт, кольцо сингулярности, выход в r < 0 или через белую дыру.");
            else
                ImGui::Checkbox(u8"Проваливаться в сингулярности", &state.tessEnabled);
            ImGui::Checkbox(u8"Выход через белую дыру (в r < 0)", &state.exitOtherUniverse);
            if (state.interiorMode == 2) {}
            else if (state.tessBlend < 0.5f) { if (ImGui::Button(u8"Войти сейчас (T)")) state.tessRequest = 1; }
            else { if (ImGui::Button(u8"Выбраться наружу (T)")) state.tessRequest = -1; }
            if (state.interiorMode == 0) ImGui::SliderInt(u8"Измерений", &state.tessDims, 3, 10);
            if (state.interiorMode == 1) ImGui::SliderInt(u8"Измерений у кубов", &state.fracDims, 3, 10);
            if (state.interiorMode != 2)
                ImGui::SliderFloat(state.interiorMode == 0 ? u8"Поворот в высших измерениях" : u8"Скорость изменения фрактала", &state.tessTwist, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Запоминать кадр раз в, с", &state.snapInterval, 1.0f, 20.0f, "%.0f");
            ImGui::Checkbox(u8"Карта сингулярности (K)", &state.showSingMap);
        }

        if (ImGui::CollapsingHeader(u8"Камера", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat(u8"Скорость камеры", &state.moveSpeed, 0.1f, 50.0f);
            ImGui::Checkbox(u8"Карта (M)", &state.showMap);

            ImGui::Separator();
            ImGui::Text(u8"Кинематографическая камера");
            if (ImGui::Button(u8"Сохранить кадр (Keyframe)")) {
                Keyframe kf;
                glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB_id);
                float camData[4];
                glReadPixels(renderW - 3, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
                kf.pos[0] = camData[0]; kf.pos[1] = camData[1]; kf.pos[2] = camData[2];
                glReadPixels(renderW - 4, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
                kf.fwd[0] = camData[0]; kf.fwd[1] = camData[1]; kf.fwd[2] = camData[2];
                glReadPixels(renderW - 2, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
                kf.right[0] = camData[0]; kf.right[1] = camData[1]; kf.right[2] = camData[2];
                glReadPixels(renderW - 1, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
                kf.up[0] = camData[0]; kf.up[1] = camData[1]; kf.up[2] = camData[2];
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

                kf.spin = state.spin; kf.q = state.q; kf.acc = state.accretionRate;
                kf.bright = state.brightmut; kf.dark = state.darkmut; kf.redden = state.reddening;
                kf.sat = state.saturation; kf.jetBright = state.jetBrightmut; kf.jetLength = state.jetLength; kf.jetWidth = state.jetWidth;
                kf.color[0] = state.diskColor[0]; kf.color[1] = state.diskColor[1]; kf.color[2] = state.diskColor[2];
                kf.radius = state.outerRadiusRs; kf.bhSize = state.bhSize; kf.rot = state.diskRotSpeed;
                kf.time = state.keyframes.empty() ? 0.0f : state.keyframes.back().time + 3.0f;
                state.keyframes.push_back(kf);
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"Очистить")) { state.keyframes.clear(); state.playCinematic = false; state.forceCamPos = false; }

            ImGui::SliderFloat(u8"Скорость", &state.cinematicSpeed, 0.1f, 5.0f);

            if (state.keyframes.size() >= 2) {
                if (ImGui::Button(state.playCinematic ? u8"Стоп" : u8"PLAY (Синематик)")) {
                    state.playCinematic = !state.playCinematic;
                    state.cinematicTime = 0.0f;
                    state.forceCamPos = state.playCinematic;
                }
            }
            ImGui::Text(u8"Ключевых кадров: %d", (int)state.keyframes.size());
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), u8"Хоткеи: F6 (добавить), F7 (старт/стоп)");
        }

        if (ImGui::CollapsingHeader(u8"Эффекты и Графика", ImGuiTreeNodeFlags_DefaultOpen)) {
            {
                const char* rl[] = {u8"Авто (без лагов)", "540p", "720p", "1080p", "1440p", u8"4K (2160p)", u8"Своё"};
                const int rh[] = {0, 540, 720, 1080, 1440, 2160, 0};
                int r = state.resPreset;
                if (ImGui::Combo(u8"Разрешение", &r, rl, 7)) {
                    state.resPreset = r;
                    if (r == 0) { state.autoQuality = true; state.renderScale = 1.0f; }
                    else if (r < 6) state.resHeight = rh[r];
                }
                if (state.resPreset == 6) {
                    ImGui::InputInt(u8"Высота кадра", &state.resHeight, 60, 360);
                    state.resHeight = state.resHeight < 120 ? 120 : (state.resHeight > 4320 ? 4320 : state.resHeight);
                }
                if (state.resPreset > 0) {
                    int rw = state.viewH > 0 ? state.resHeight * state.viewW / state.viewH : 0;
                    ImGui::TextDisabled(u8"рендер %d x %d, трассировка %.1f мс%s", rw, state.resHeight, state.gpuTraceMs,
                                        state.resHeight > state.viewH ? u8" (выше экрана - сглаживание)" : "");
                }
            }
            if (state.resPreset == 0) {
                ImGui::SliderFloat(u8"Масштаб рендера", &state.renderScale, 0.1f, 1.0f);
                ImGui::Checkbox(u8"Авто-качество (держать FPS)", &state.autoQuality);
            }
            if (state.resPreset == 0 && state.autoQuality) {
                ImGui::SliderFloat(u8"Целевой FPS", &state.targetFps, 20.0f, 120.0f, "%.0f");
                ImGui::TextDisabled(u8"сейчас рендер в %.0f%% разрешения, трассировка %.1f мс", state.autoScale * 100.0f, state.gpuTraceMs);
            }
            ImGui::Checkbox(u8"Фон (Звезды)", &state.showBackground);
            if (state.showBackground) {
                ImGui::RadioButton(u8"Небо NASA (Gaia)", &state.skyMode, 1); ImGui::SameLine();
                ImGui::RadioButton(u8"Процедурное", &state.skyMode, 0);
                ImGui::SliderFloat(u8"Яркость неба", &state.skyExposure, 0.1f, 8.0f);
                if (state.skyMode == 1) ImGui::SliderFloat(u8"Поворот неба", &state.skyYaw, -180.0f, 180.0f);
            }
            const char* grids[] = {u8"нет", u8"небесная сфера", u8"плоскость экватора", u8"поверхности Керра"};
            ImGui::Combo(u8"Сетка пространства-времени", &state.gridMode, grids, 4);
            ImGui::Checkbox(u8"Оффлайн рендер видео (100% ГПУ)", &state.offlineRender);
            ImGui::Checkbox(u8"Захватывать интерфейс (ImGui)", &state.captureImGui);
            bool bgStopped = (state.stopBackground > 0.5f);
            if (ImGui::Checkbox(u8"Остановка заднего фона", &bgStopped)) {
                state.stopBackground = bgStopped ? 1.0f : 0.0f;
            }
            ImGui::SliderFloat(u8"Качество (Лучи)", &state.quality, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Хроматическая аберрация", &state.chromAb, 0.0f, 0.05f);
            ImGui::Checkbox(u8"Как видит EHT (радио 230 ГГц)", &state.ehtMode);
            if (state.ehtMode) {
                ImGui::SameLine(); ImGui::Checkbox(u8"снимок M87*", &state.ehtCompare);
                // M87* мы видим под ~17 градусов к оси джета
                if (ImGui::Button(u8"Вид как на M87* (17° к оси)")) state.ehtViewRequest = true;
            }
            ImGui::Checkbox(u8"Тепловизор", &state.thermalMode);
            ImGui::Checkbox(u8"Радиотелескоп", &state.telescopeMode);
            ImGui::Checkbox(u8"Пикселизация (8-bit)", &state.pixelateMode);
        }
        ImGui::End();
    }

    singmap::Window(state);
    if (state.ehtMode && state.ehtCompare && ehtTex) {
        ImGui::SetNextWindowSize(ImVec2(360, 260), ImGuiCond_FirstUseEver);
        ImGui::Begin(u8"M87* - Event Horizon Telescope, 2019", &state.ehtCompare);
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::Image((ImTextureID)(intptr_t)ehtTex, ImVec2(w, w * ehtH / (float)ehtW));
        ImGui::TextDisabled(u8"снимок: EHT Collaboration / ESO, CC BY 4.0");
        ImGui::TextDisabled(u8"луч у нас: %.1f px (0.48 диаметра тени)", state.ehtSigmaPx * 2.355f);
        ImGui::End();
    }
    DrawClocks(state);
    DrawMap(state);

    if (state.showMonitor) {
        ImGui::Begin(u8"Монитор ресурсов");
        ImGui::Text("FPS: %.1f", fps);
        ImGui::Text(u8"Лучи: %.1f мс", state.gpuTraceMs);
        ImGui::Text("RAM: %.1f MB", ramMB);
        ImGui::End();
    }

    if (state.recording) {
        ImGui::SetNextWindowPos(ImVec2(20, 20));
        ImGui::Begin("REC", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        if ((currentFrame / 15) % 2 == 0) ImGui::TextColored(ImVec4(1,0,0,1), "* RECORDING F5");
        ImGui::End();
    }

    if (state.videoSavedTimer > 0.0f) {
        ImGui::SetNextWindowPos(ImVec2(20, 20));
        ImGui::Begin("VideoSaved", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::TextColored(ImVec4(0,1,0,1), u8"Видео сохранено: %s", state.lastSavedVideo);
        ImGui::End();
    }

    if (screenshotTimer > 0.0f) {
        ImGui::SetNextWindowPos(ImVec2(10, 10));
        ImGui::Begin("Notif", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::Text(u8"Скриншот сохранён в screenshoots/");
        ImGui::End();
    }
}

void UIManager::EndFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
