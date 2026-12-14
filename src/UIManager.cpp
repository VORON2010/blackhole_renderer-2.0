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
#include "Bodies.h"
#include <algorithm>
#include <vector>
#include <string>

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
    // Segoe UI - системный шрифт Windows, ровнее Arial на мелком кегле; нет - Arial
    FILE* f = std::fopen("C:\\Windows\\Fonts\\segoeui.ttf", "rb");
    if (f) { std::fclose(f); io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f, NULL, ranges.Data); }
    else io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\Arial.ttf", 16.0f, NULL, ranges.Data);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Тёмно-серая тема в духе Blender: ровные плоскости, тонкие границы, один
    // приглушённый синий для активного - без свечения и ярких акцентов.
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 3.0f;
    style.ScrollbarRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    style.WindowPadding = ImVec2(12, 10);
    style.FramePadding = ImVec2(8, 4);
    style.ItemSpacing = ImVec2(8, 6);
    style.ItemInnerSpacing = ImVec2(6, 4);
    style.IndentSpacing = 14.0f;
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;

    ImVec4* c = style.Colors;
    auto g = [](float v, float a = 1.0f) { return ImVec4(v, v, v * 1.04f, a); };
    const ImVec4 acc(0.30f, 0.45f, 0.64f, 1.0f), accHi(0.38f, 0.54f, 0.74f, 1.0f);
    c[ImGuiCol_Text] = g(0.87f);
    c[ImGuiCol_TextDisabled] = g(0.53f);
    c[ImGuiCol_WindowBg] = g(0.115f, 0.96f);
    c[ImGuiCol_ChildBg] = g(0.10f, 0.0f);
    c[ImGuiCol_PopupBg] = g(0.10f, 0.98f);
    c[ImGuiCol_Border] = g(0.21f, 1.0f);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = g(0.175f);
    c[ImGuiCol_FrameBgHovered] = g(0.215f);
    c[ImGuiCol_FrameBgActive] = g(0.245f);
    c[ImGuiCol_TitleBg] = g(0.085f);
    c[ImGuiCol_TitleBgActive] = g(0.095f);
    c[ImGuiCol_TitleBgCollapsed] = g(0.085f, 0.8f);
    c[ImGuiCol_MenuBarBg] = g(0.10f);
    c[ImGuiCol_ScrollbarBg] = g(0.10f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = g(0.25f);
    c[ImGuiCol_ScrollbarGrabHovered] = g(0.31f);
    c[ImGuiCol_ScrollbarGrabActive] = g(0.36f);
    c[ImGuiCol_CheckMark] = ImVec4(0.62f, 0.75f, 0.92f, 1.0f);
    c[ImGuiCol_SliderGrab] = acc;
    c[ImGuiCol_SliderGrabActive] = accHi;
    c[ImGuiCol_Button] = g(0.22f);
    c[ImGuiCol_ButtonHovered] = g(0.28f);
    c[ImGuiCol_ButtonActive] = acc;
    c[ImGuiCol_Header] = g(0.165f);
    c[ImGuiCol_HeaderHovered] = g(0.21f);
    c[ImGuiCol_HeaderActive] = g(0.24f);
    c[ImGuiCol_Separator] = g(0.22f);
    c[ImGuiCol_SeparatorHovered] = acc;
    c[ImGuiCol_SeparatorActive] = accHi;
    c[ImGuiCol_ResizeGrip] = g(0.25f, 0.4f);
    c[ImGuiCol_ResizeGripHovered] = acc;
    c[ImGuiCol_ResizeGripActive] = accHi;
    c[ImGuiCol_Tab] = g(0.14f);
    c[ImGuiCol_TabHovered] = g(0.24f);
    c[ImGuiCol_TabActive] = g(0.205f);
    c[ImGuiCol_TabUnfocused] = g(0.13f);
    c[ImGuiCol_TabUnfocusedActive] = g(0.18f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.30f, 0.45f, 0.64f, 0.45f);
    c[ImGuiCol_NavHighlight] = acc;
    c[ImGuiCol_PlotLines] = g(0.6f);
    c[ImGuiCol_PlotHistogram] = acc;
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

// Карта (M): маленький 3D-вид листа кривизны, как в gravity_sim - сетка, которую
// продавливает каждая масса, над ней дыры и тела со следами орбит, камера и её обзор.
// Мышью: тянуть - повернуть, колесо - масштаб, двойной щелчок - снова вслед за камерой.
namespace {
ImU32 KelvinCol(float T, int alpha) {
    // та же формула, что KelvinToRgb в шейдере
    float t = (T - 6500.0f) / (6500.0f * T * 2.2f);
    float r = std::exp(2.05539304e4f * t), g = std::exp(2.63463675e4f * t), b = std::exp(3.30145739e4f * t);
    float k = 1.0f / std::fmax(std::fmax(1.5f * r, g), b);
    auto c = [](float v) { return (int)std::fmin(255.0f, std::fmax(0.0f, std::pow(v, 0.8f) * 255.0f)); };
    return IM_COL32(c(r * k * 1.3f), c(g * k * 1.3f), c(b * k * 1.3f), alpha);
}

ImU32 BodyCol(const Body& b, int alpha) {
    switch (b.type) {
        case bodies::Pulsar: return IM_COL32(170, 205, 255, alpha);
        case bodies::Magnetar: return IM_COL32(200, 170, 255, alpha);
        case bodies::Planet: {
            static const int c[8][3] = {{150, 148, 145}, {200, 110, 70}, {80, 130, 210}, {215, 185, 140}, {225, 205, 150}, {80, 120, 230}, {150, 210, 220}, {230, 205, 150}};
            int l = b.look < 0 ? 0 : (b.look > 7 ? 7 : b.look);
            return IM_COL32(c[l][0], c[l][1], c[l][2], alpha);
        }
        default: return KelvinCol(b.temp, alpha);
    }
}

struct MapProj {
    ImVec2 c; float scale, cy, sy, cp, sp, ext;
    double o3[3] = {0, 0, 0};   // центр карты в координатах сцены
    // экран и глубина (больше - дальше)
    ImVec2 P(const double* q, float* depth = nullptr) const {
        float p[3] = {(float)(q[0] - o3[0]), (float)(q[1] - o3[1]), (float)(q[2] - o3[2])};
        return Pl(p, depth);
    }
    ImVec2 P(const float* q, float* depth = nullptr) const {
        double d[3] = {q[0], q[1], q[2]};
        return P(d, depth);
    }
    // в осях карты (уже без центра)
    ImVec2 Pl(const float* p, float* depth = nullptr) const {
        float vx = p[0] * cy - p[2] * sy, vz = p[0] * sy + p[2] * cy;
        float up = p[1] * cp + vz * sp;
        float dz = vz * cp - p[1] * sp;
        float k = 1.0f / (1.0f + 0.22f * dz / ext);
        if (depth) *depth = dz;
        return ImVec2(c.x + vx * scale * k, c.y - up * scale * k);
    }
    ImVec2 P(float x, float y, float z, float* depth = nullptr) const { double p[3] = {x, y, z}; return P(p, depth); }
};
}

static void DrawMap(SimulationState& s) {
    if (!s.showMap) return;
    ImGuiIO& io = ImGui::GetIO();
    const float W = 470.0f, H = 330.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16, io.DisplaySize.y - 16), ImGuiCond_Always, ImVec2(1, 1));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::SetNextWindowBgAlpha(0.62f);
    ImGui::Begin("map", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();

    // мышь: поворот и масштаб
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("mapdrag", ImVec2(W, H));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
        s.mapYaw -= io.MouseDelta.x * 0.01f;
        s.mapPitch = std::fmin(std::fmax(s.mapPitch + io.MouseDelta.y * 0.008f, 0.05f), 1.5f);
        s.mapFollow = false;
    }
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) s.mapZoom = std::fmin(std::fmax(s.mapZoom * std::pow(1.15f, io.MouseWheel), 0.2f), s.realUnits ? 4000.0f : 8.0f);
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { s.mapFollow = true; s.mapZoom = 1.0f; s.mapCenter = -1; }
    }
    // вслед за камерой: то, куда она смотрит, на карте уходит вглубь
    if (s.mapFollow) s.mapYaw = std::atan2(s.camFwd[0], s.camFwd[2]);

    binary::Derived bd = binary::Compute(s);
    float h1[3] = {0, 0, 0};
    if (s.binary) for (int i = 0; i < 3; i++) h1[i] = bd.r1[i];
    float m1 = bd.m1;

    // размер карты: все тела и диск, камера - если не слишком далеко
    // в реальном масштабе центр карты - главная звезда, лист не рисуем (прогиб там ничтожный)
    MapProj pr;
    bool real = s.realUnits;
    if (s.mapCenter >= (int)s.bodies.size()) s.mapCenter = -1;
    int mapC = -1;
    if (real) {
        int ci = -1; float best = 0.0f;
        for (int i = 0; i < (int)s.bodies.size(); i++) if (bodies::Emits(s.bodies[i]) && s.bodies[i].mass > best) { best = s.bodies[i].mass; ci = i; }
        mapC = s.mapCenter >= 0 ? s.mapCenter : ci;
        if (mapC >= 0) for (int k = 0; k < 3; k++) pr.o3[k] = s.bodies[mapC].pos[k];
    }
    // родитель каждого тела (для орбит и для охвата карты вокруг выбранного тела)
    std::vector<int> par(s.bodies.size(), -1);
    if (real) for (int i = 0; i < (int)s.bodies.size(); i++) par[i] = bodies::OrbitParent(s, i);
    float ext = s.bhOn ? std::fmax(s.outerRadiusRs * 1.3f, 20.0f * s.bhSize) : 12.0f;
    if (s.binary) ext = std::fmax(ext, s.bh2Dist * 1.1f);
    if (real && s.mapCenter >= 0) {
        // вокруг тела: его спутники
        ext = 30.0f * s.bodies[s.mapCenter].radius;
        for (int i = 0; i < (int)s.bodies.size(); i++) if (par[i] == s.mapCenter) {
            double d2 = 0; for (int k = 0; k < 3; k++) d2 += (s.bodies[i].pos[k] - pr.o3[k]) * (s.bodies[i].pos[k] - pr.o3[k]);
            ext = std::fmax(ext, 1.15f * (float)std::sqrt(d2));
        }
    }
    else for (const Body& b : s.bodies) {
        double q[3] = {b.pos[0] - pr.o3[0], b.pos[1] - pr.o3[1], b.pos[2] - pr.o3[2]};
        float d = (float)std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        float reach = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.4f * b.beamLen : 2.0f * b.radius;
        ext = std::fmax(ext, 1.15f * (d + reach));
    }
    double cq[3] = {s.camPos[0] - pr.o3[0], s.camPos[1] - pr.o3[1], s.camPos[2] - pr.o3[2]};
    float camR = (float)std::sqrt(cq[0] * cq[0] + cq[1] * cq[1] + cq[2] * cq[2]);
    if (camR < 2.5f * ext && !(real && s.mapCenter >= 0)) ext = std::fmax(ext, 1.08f * camR);
    ext /= s.mapZoom;

    pr.c = ImVec2(o.x + W * 0.5f, o.y + H * 0.52f);
    pr.ext = ext;
    pr.scale = 0.46f * W / ext;
    pr.cy = std::cos(s.mapYaw); pr.sy = std::sin(s.mapYaw);
    pr.cp = std::cos(s.mapPitch); pr.sp = std::sin(s.mapPitch);
    dl->PushClipRect(o, ImVec2(o.x + W, o.y + H), true);

    // лист: прогиб в том же масштабе, что и в кадре
    float edge = bodies::SheetEdge(s);
    float y0 = s.sheetY * s.bhSize;
    float floorY = y0 - 3.0f * ext;   // горло дыры обрезаем, иначе уходит за край
    const int N = 26, K = 48;
    if (real) {
        // орбиты: оскулирующие эллипсы; мелкие (спутники издалека) не рисуем - каша
        for (int i = 0; i < (int)s.bodies.size(); i++) {
            int p = par[i];
            double nn[3], ev[3], a;
            if (p < 0 || !bodies::Osculating(s, i, p, nn, ev, a)) continue;
            if (a * pr.scale < 5.0) continue;
            double e = std::sqrt(ev[0] * ev[0] + ev[1] * ev[1] + ev[2] * ev[2]);
            double pd[3];
            if (e > 1e-6) for (int k = 0; k < 3; k++) pd[k] = ev[k] / e;
            else {
                double r[3]; for (int k = 0; k < 3; k++) r[k] = s.bodies[i].pos[k] - s.bodies[p].pos[k];
                double l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
                for (int k = 0; k < 3; k++) pd[k] = r[k] / l;
            }
            double qd[3] = {nn[1] * pd[2] - nn[2] * pd[1], nn[2] * pd[0] - nn[0] * pd[2], nn[0] * pd[1] - nn[1] * pd[0]};
            e = std::fmin(e, 0.97);
            ImVec2 pts[129];
            for (int k = 0; k <= 128; k++) {
                double nu = 6.283185307 * k / 128.0, r = a * (1.0 - e * e) / (1.0 + e * std::cos(nu));
                double q[3]; for (int c = 0; c < 3; c++) q[c] = s.bodies[p].pos[c] + r * (std::cos(nu) * pd[c] + std::sin(nu) * qd[c]);
                pts[k] = pr.P(q);
            }
            bool moon = s.bodies[p].type == bodies::Planet;
            ImU32 col = i == s.bodySel ? IM_COL32(150, 190, 240, 150) : (moon ? IM_COL32(150, 160, 175, 55) : IM_COL32(110, 140, 190, 80));
            dl->AddPolyline(pts, 129, col, 0, 1.0f);
        }
    }
    if (!real) for (int dir = 0; dir < 2; dir++)
        for (int i = 0; i <= N; i++) {
            float u = -ext + 2.0f * ext * i / N;
            ImVec2 prev; bool has = false;
            for (int j = 0; j <= K; j++) {
                float v = -ext + 2.0f * ext * j / K;
                float x = dir == 0 ? u : v, z = dir == 0 ? v : u;
                float y = std::fmax(bodies::SheetHeight(s, x, z, edge), floorY);
                float dz;
                ImVec2 q = pr.P(x, y, z, &dz);
                if (has) {
                    // ближе - ярче; глубже в яме - синее
                    float near_ = std::fmin(std::fmax(0.5f - 0.5f * dz / ext, 0.0f), 1.0f);
                    float deep = std::fmin(std::fmax((y0 - y) / (0.25f * ext), 0.0f), 1.0f);
                    int a = (int)(38 + 70 * near_);
                    dl->AddLine(prev, q, IM_COL32((int)(205 - 90 * deep), (int)(215 - 60 * deep), 235, a), (i % 5 == 0) ? 1.3f : 1.0f);
                }
                prev = q; has = true;
            }
        }

    // всё, что над листом, рисуем от дальнего к ближнему
    struct Item { float depth; int kind, idx; };
    std::vector<Item> items;
    float dz;
    if (s.bhOn) {
        pr.P(h1, &dz); items.push_back({dz, 0, 0});
        if (s.binary) { pr.P(bd.r2, &dz); items.push_back({dz, 0, 1}); }
    }
    for (int i = 0; i < (int)s.bodies.size(); i++) { pr.P(s.bodies[i].pos, &dz); items.push_back({dz, 1, i}); }
    pr.P(s.camPos, &dz); items.push_back({dz, 2, 0});
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });
    struct Dot { ImVec2 c; int idx; float r; };
    std::vector<Dot> mapDots;
    std::vector<ImVec4> labels;   // занятые подписями прямоугольники
    // место под подпись выбранного тела занято заранее - остальные её обходят
    if (real && s.bodySel >= 0 && s.bodySel < (int)s.bodies.size()) {
        ImVec2 c = pr.P(s.bodies[s.bodySel].pos);
        ImVec2 ts = ImGui::CalcTextSize(s.bodies[s.bodySel].name);
        labels.push_back(ImVec4(c.x + 8, c.y - 8, c.x + 8 + ts.x, c.y - 8 + ts.y));
    }

    auto dropLine = [&](const auto* p) {
        float ys = real ? (float)pr.o3[1] : std::fmax(bodies::SheetHeight(s, (float)p[0], (float)p[2], edge), floorY);
        ImVec2 a = pr.P(p), b = pr.P((float)p[0], ys, (float)p[2]);
        // пунктир до листа - видно, где тело над сеткой
        float L = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        int n = (int)(L / 6.0f);
        for (int k = 0; k < n; k += 2) {
            float t0 = (float)k / n, t1 = (float)(k + 1) / n;
            dl->AddLine(ImVec2(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0), ImVec2(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1), IM_COL32(255, 255, 255, 50));
        }
        dl->AddCircleFilled(b, 2.0f, IM_COL32(255, 255, 255, 70));
    };

    for (const Item& it : items) {
        if (it.kind == 0) {
            const float* hp = it.idx == 0 ? h1 : bd.r2;
            float m = it.idx == 0 ? m1 : bd.m2;
            float rout = it.idx == 0 ? (s.binary ? std::fmax(bd.disk1Outer, 3.0f * s.bhSize) : s.outerRadiusRs) : bd.disk2Outer;
            bool disk = it.idx == 0 ? s.brightmut > 0.0f : s.bh2Disk;
            dropLine(hp);
            if (disk) {
                ImVec2 pts[49];
                for (int k = 0; k <= 48; k++) {
                    float a = 6.2831853f * k / 48;
                    pts[k] = pr.P(hp[0] + rout * std::cos(a), hp[1], hp[2] + rout * std::sin(a));
                }
                dl->AddPolyline(pts, 49, IM_COL32(255, 170, 90, 140), 0, 2.0f);
                for (int k = 0; k <= 48; k++) {
                    float a = 6.2831853f * k / 48, r = 0.5f * rout;
                    pts[k] = pr.P(hp[0] + r * std::cos(a), hp[1], hp[2] + r * std::sin(a));
                }
                dl->AddPolyline(pts, 49, IM_COL32(255, 200, 120, 90), 0, 1.0f);
            }
            ImVec2 c = pr.P(hp);
            float rp = std::fmax(2.0f * m * pr.scale, 4.0f);
            dl->AddCircleFilled(c, rp, IM_COL32(0, 0, 0, 255), 24);
            dl->AddCircle(c, rp, IM_COL32(255, 120, 80, 220), 24, 1.5f);
        } else if (it.kind == 1) {
            const Body& b = s.bodies[it.idx];
            // след орбиты (в реальном масштабе вместо него - эллипс)
            if (b.trailN > 1 && !real) {
                ImVec2 prev; bool has = false;
                for (int k = 0; k < b.trailN; k++) {
                    int id = (b.trailHead - b.trailN + k + Body::kTrail) % Body::kTrail;
                    ImVec2 q = pr.P(b.trail[id]);
                    if (has) dl->AddLine(prev, q, BodyCol(b, (int)(20 + 110.0f * k / b.trailN)), 1.2f);
                    prev = q; has = true;
                }
            }
            if (!real) dropLine(b.pos);
            ImVec2 c = pr.P(b.pos);
            if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) {
                float sp[3], mg[3];
                bodies::Axes(b, sp, mg);
                float L = 0.35f * b.beamLen;
                for (int sg = -1; sg <= 1; sg += 2) {
                    ImVec2 e = pr.P((float)b.pos[0] + sg * L * mg[0], (float)b.pos[1] + sg * L * mg[1], (float)b.pos[2] + sg * L * mg[2]);
                    dl->AddLine(c, e, BodyCol(b, 150), 2.0f);
                }
            }
            float rp;
            if (real) {
                // точка: размер по логарифму радиуса, без ореола; спутники, чья орбита
                // меньше пары пикселей, не рисуем вовсе
                int pp = par[it.idx];
                if (pp >= 0 && s.bodies[pp].type == bodies::Planet) {
                    double d2 = 0; for (int k = 0; k < 3; k++) d2 += (b.pos[k] - s.bodies[pp].pos[k]) * (b.pos[k] - s.bodies[pp].pos[k]);
                    if (std::sqrt(d2) * pr.scale < 5.0 && it.idx != s.bodySel) continue;
                }
                rp = std::fmax(b.radius * pr.scale, 1.5f + 0.9f * std::log10(std::fmax(b.radius * 1000.0f, 10.0f)) - 1.0f);
                dl->AddCircleFilled(c, rp, BodyCol(b, 235), 16);
            } else {
                rp = std::fmax(b.radius * pr.scale, 3.5f);
                dl->AddCircleFilled(c, rp + 2.5f, BodyCol(b, 50), 20);
                dl->AddCircleFilled(c, rp, BodyCol(b, 255), 20);
            }
            if (it.idx == s.bodySel) dl->AddCircle(c, rp + 4.0f, IM_COL32(255, 255, 255, 150), 24, 1.0f);
            mapDots.push_back({c, it.idx, rp});
            bool show = s.bodies.size() <= 5 || real;
            ImVec2 ts = ImGui::CalcTextSize(b.name);
            ImVec4 r(c.x + rp + 4, c.y - 8, c.x + rp + 4 + ts.x, c.y - 8 + ts.y);
            if (show && real && it.idx != s.bodySel) for (const ImVec4& q : labels)
                if (r.x < q.z && r.z > q.x && r.y < q.w && r.w > q.y) { show = it.idx == s.bodySel; break; }
            if (show) { dl->AddText(ImVec2(r.x, r.y), IM_COL32(205, 210, 218, 165), b.name); labels.push_back(r); }
        } else {
            // камера и её обзор (по горизонтали)
            ImVec2 c = pr.P(s.camPos);
            float L = 0.16f * ext;
            float fx = s.camFwd[0], fz = s.camFwd[2], fy = s.camFwd[1];
            float ca = std::cos(0.5f * s.fovDeg * 0.01745329f), sa = std::sin(0.5f * s.fovDeg * 0.01745329f);
            float lx = fx * ca - fz * sa, lz = fx * sa + fz * ca, rx = fx * ca + fz * sa, rz = -fx * sa + fz * ca;
            ImVec2 l = pr.P(s.camPos[0] + L * lx, s.camPos[1] + L * fy, s.camPos[2] + L * lz);
            ImVec2 r = pr.P(s.camPos[0] + L * rx, s.camPos[1] + L * fy, s.camPos[2] + L * rz);
            dl->AddTriangleFilled(c, l, r, IM_COL32(255, 255, 255, 35));
            dl->AddLine(c, l, IM_COL32(255, 255, 255, 110));
            dl->AddLine(c, r, IM_COL32(255, 255, 255, 110));
            if (!real) dropLine(s.camPos);
            dl->AddCircleFilled(c, real ? 3.0f : 4.0f, IM_COL32(255, 255, 255, 255), 12);
        }
    }
    // камера за краем карты - стрелка у края
    {
        ImVec2 c = pr.P(s.camPos);
        if (c.x < o.x || c.x > o.x + W || c.y < o.y || c.y > o.y + H) {
            float dx = c.x - pr.c.x, dy = c.y - pr.c.y, l = std::sqrt(dx * dx + dy * dy) + 1e-3f;
            ImVec2 tip(pr.c.x + dx / l * (0.42f * H), pr.c.y + dy / l * (0.42f * H));
            ImVec2 b1(tip.x - dx / l * 12 - dy / l * 6, tip.y - dy / l * 12 + dx / l * 6);
            ImVec2 b2(tip.x - dx / l * 12 + dy / l * 6, tip.y - dy / l * 12 - dx / l * 6);
            dl->AddTriangleFilled(tip, b1, b2, IM_COL32(255, 255, 255, 160));
        }
    }
    dl->PopClipRect();
    // щелчок по телу на карте: выбрать его и поставить в центр карты
    if (real && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ImVec2 m = io.MousePos;
        int hit = -1; float bd2 = 1e9f;
        for (const Dot& d : mapDots) {
            float dx = m.x - d.c.x, dy = m.y - d.c.y, r = std::fmax(d.r, 6.0f);
            if (dx * dx + dy * dy < r * r && dx * dx + dy * dy < bd2) { bd2 = dx * dx + dy * dy; hit = d.idx; }
        }
        if (hit >= 0) { s.bodySel = hit; s.mapCenter = bodies::Emits(s.bodies[hit]) ? -1 : hit; s.mapZoom = 1.0f; }
    }

    // подписи
    const ImU32 cText = IM_COL32(200, 205, 215, 190);
    char t[96];
    if (s.tessBlend > 0.5f) std::snprintf(t, sizeof(t), u8"камера: за сингулярностью");
    else if (s.bhOn) std::snprintf(t, sizeof(t), u8"камера: r = %.1f Rs", s.readR / (2.0f * m1));
    else if (real) {
        double au = camR / bodies::kAU;
        if (au >= 0.01) std::snprintf(t, sizeof(t), u8"камера: %.2f а.е. от центра", au);
        else std::snprintf(t, sizeof(t), u8"камера: %.0f тыс. км от центра", camR);
    }
    else std::snprintf(t, sizeof(t), u8"камера: %.1f от центра", camR);
    dl->AddText(ImVec2(o.x + 10, o.y + H - 20), cText, t);
    const char* hint = s.mapFollow ? u8"тянуть - повернуть" : u8"двойной щелчок - за камерой";
    dl->AddText(ImVec2(o.x + W - 10 - ImGui::CalcTextSize(hint).x, o.y + H - 20), IM_COL32(200, 205, 215, 110), hint);
    if (real) {
        // линейка масштаба: круглое число а.е. или км, около четверти ширины
        double want = 0.25 * W / pr.scale;
        double au = want / bodies::kAU;
        char lab[48]; double len;
        if (au >= 0.05) {
            double p10 = std::pow(10.0, std::floor(std::log10(au)));
            double v = au / p10 >= 5 ? 5 * p10 : (au / p10 >= 2 ? 2 * p10 : p10);
            len = v * bodies::kAU; std::snprintf(lab, sizeof(lab), u8"%g а.е.", v);
        } else {
            double km = want * 1000.0, p10 = std::pow(10.0, std::floor(std::log10(km)));
            double v = km / p10 >= 5 ? 5 * p10 : (km / p10 >= 2 ? 2 * p10 : p10);
            len = v / 1000.0; std::snprintf(lab, sizeof(lab), u8"%g тыс. км", v / 1000.0);
        }
        float x0 = o.x + 12, y0b = o.y + H - 36, x1 = x0 + (float)(len * pr.scale);
        dl->AddLine(ImVec2(x0, y0b), ImVec2(x1, y0b), IM_COL32(200, 205, 215, 150));
        dl->AddLine(ImVec2(x0, y0b - 3), ImVec2(x0, y0b + 3), IM_COL32(200, 205, 215, 150));
        dl->AddLine(ImVec2(x1, y0b - 3), ImVec2(x1, y0b + 3), IM_COL32(200, 205, 215, 150));
        dl->AddText(ImVec2(x1 + 6, y0b - 7), IM_COL32(200, 205, 215, 150), lab);
        const char* cn = mapC >= 0 ? s.bodies[mapC].name : "";
        char hd[80]; std::snprintf(hd, sizeof(hd), u8"система: %s", cn);
        dl->AddText(ImVec2(o.x + 10, o.y + 8), IM_COL32(200, 205, 215, 150), hd);
    } else dl->AddText(ImVec2(o.x + 10, o.y + 8), IM_COL32(200, 205, 215, 150), u8"кривизна пространства");
    ImGui::End();
}

// Юлианская дата -> число, месяц, год, часы, минуты (Меес).
static void JdToDate(double jd, int& d, int& m, int& y, int& hh, int& mm) {
    double z = std::floor(jd + 0.5), f = jd + 0.5 - z;
    double A = z;
    if (z >= 2299161.0) { double al = std::floor((z - 1867216.25) / 36524.25); A = z + 1 + al - std::floor(al / 4); }
    double B = A + 1524, C = std::floor((B - 122.1) / 365.25), D = std::floor(365.25 * C), E = std::floor((B - D) / 30.6001);
    d = (int)(B - D - std::floor(30.6001 * E));
    m = (int)(E < 14 ? E - 1 : E - 13);
    y = (int)(m > 2 ? C - 4716 : C - 4715);
    double h = f * 24.0;
    hh = (int)h; mm = (int)((h - hh) * 60.0);
}

// Раздел «Звёзды и пульсары»: готовые сцены, добавить тело, правка выбранного.
static void DrawBodiesPanel(SimulationState& state) {
    if (!ImGui::CollapsingHeader(u8"Звёзды, планеты и пульсары", state.bodies.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::Checkbox(u8"Чёрная дыра в сцене", &state.bhOn);
    ImGui::TextDisabled(u8"Готовые сцены:");
    for (int i = 0; i < bodies::kPresets; i++) {
        if (i % 3 != 0) ImGui::SameLine();
        if (ImGui::Button(bodies::PresetName(i))) state.bodyPresetRequest = i;
    }
    if (state.realUnits) {
        // реальный масштаб: дата, ускорение времени, кто в кадре
        int d, m, y, hh, mm;
        JdToDate(state.jd, d, m, y, hh, mm);
        ImGui::Text(u8"%02d.%02d.%d  %02d:%02d UTC", d, m, y, hh, mm);
        ImGui::SameLine();
        ImGui::Checkbox(u8"Пауза##bodies", &state.bodiesPause);
        float lw = (float)std::log10(std::fmax(state.timeWarp, 1.0));
        const char* unit; double show;
        if (state.timeWarp < 120.0) { unit = u8"с"; show = state.timeWarp; }
        else if (state.timeWarp < 7200.0) { unit = u8"мин"; show = state.timeWarp / 60.0; }
        else if (state.timeWarp < 172800.0) { unit = u8"ч"; show = state.timeWarp / 3600.0; }
        else if (state.timeWarp < 6e7) { unit = u8"сут"; show = state.timeWarp / 86400.0; }
        else { unit = u8"лет"; show = state.timeWarp / 3.15576e7; }
        char fmt[48]; std::snprintf(fmt, sizeof(fmt), u8"%.3g %s в секунду", show, unit);
        if (ImGui::SliderFloat(u8"Время##warp", &lw, 0.0f, 8.0f, fmt)) state.timeWarp = std::pow(10.0, (double)lw);
        static const struct { const char* n; double w; } wp[] = {{u8"как есть", 1.0}, {u8"минута/с", 60.0}, {u8"час/с", 3600.0},
                                                                 {u8"сутки/с", 86400.0}, {u8"месяц/с", 2.6e6}, {u8"год/с", 3.156e7}};
        for (int i = 0; i < 6; i++) { if (i) ImGui::SameLine(); if (ImGui::SmallButton(wp[i].n)) state.timeWarp = wp[i].w; }
        if (state.timeWarp > 1e6) ImGui::TextDisabled(u8"на большом ускорении у Луны мало шагов на оборот - орбита плывёт");
        const char* fol = (state.followBody >= 0 && state.followBody < (int)state.bodies.size()) ? state.bodies[state.followBody].name : u8"никого";
        ImGui::TextDisabled(u8"камера летит вместе с: %s", fol);
        if (state.followBody >= 0) { ImGui::SameLine(); if (ImGui::SmallButton(u8"отцепиться")) state.followBody = -1; }
        ImGui::Checkbox(u8"Скорость камеры по расстоянию", &state.autoCamSpeed);
    }
    ImGui::Checkbox(u8"Экспозиция как у глаза", &state.autoExposure);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140);
    ImGui::SliderFloat(u8"поправка, ступени", &state.exposureBias, -4.0f, 4.0f, "%.1f");
    ImGui::Checkbox(u8"Орбиты", &state.showOrbits);

    ImGui::Separator();
    ImGui::TextDisabled(u8"Новое тело по массе (вид - по массе и температуре там, где окажется):");
    ImGui::SetNextItemWidth(120);
    ImGui::InputFloat(u8"##addmass", &state.addMass, 0.0f, 0.0f, "%.4g");
    if (state.addMass < 1e-4f) state.addMass = 1e-4f;
    ImGui::SameLine();
    const char* mu[] = {u8"масс Земли", u8"масс Юпитера", u8"масс Солнца"};
    ImGui::SetNextItemWidth(140);
    ImGui::Combo(u8"##addunit", &state.addMassUnit, mu, 3);
    bool hasSel = state.bodySel >= 0 && state.bodySel < (int)state.bodies.size();
    if (hasSel) {
        char lbl[96]; std::snprintf(lbl, sizeof(lbl), u8"на орбите вокруг: %s", state.bodies[state.bodySel].name);
        ImGui::Checkbox(lbl, &state.addAroundSel);
        if (state.addAroundSel) {
            ImGui::SetNextItemWidth(220);
            ImGui::SliderFloat(state.realUnits ? u8"расстояние, а.е." : u8"расстояние, Rs", &state.addDist,
                               state.realUnits ? 0.001f : 3.0f, state.realUnits ? 60.0f : 120.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
            if (state.realUnits) { ImGui::SameLine(); ImGui::TextDisabled(u8"(Луна 0.00257)"); }
        }
    }
    ImGui::BeginDisabled((int)state.bodies.size() >= bodies::kMax);
    if (ImGui::Button(u8"Добавить##bymass")) state.bodyAddByMass = true;
    ImGui::SameLine();
    if (ImGui::Button(u8"Другое случайное")) state.addSeed += 7;
    ImGui::SameLine();
    ImGui::TextDisabled(u8"зерно %d", state.addSeed);
    ImGui::EndDisabled();
    ImGui::TextDisabled(u8"Добавить перед камерой:");
    for (int t = 0; t < bodies::TypeCount; t++) {
        if (t != 0) ImGui::SameLine();
        ImGui::BeginDisabled((int)state.bodies.size() >= bodies::kMax);
        if (ImGui::Button((std::string(bodies::TypeName(t)) + "##add").c_str())) state.bodyAddRequest = t;
        ImGui::EndDisabled();
    }
    if (state.bodies.empty()) return;
    if (!state.realUnits) {
        ImGui::SliderFloat(u8"Скорость орбит", &state.bodiesSpeed, 0.0f, 6.0f);
        ImGui::SameLine();
        ImGui::Checkbox(u8"Пауза##bodies", &state.bodiesPause);
    }
    ImGui::BeginChild("bodylist", ImVec2(0, std::fmin(22.0f * state.bodies.size() + 6.0f, 200.0f)), true);
    for (int i = 0; i < (int)state.bodies.size(); i++) {
        const Body& b = state.bodies[i];
        char lbl[96];
        std::snprintf(lbl, sizeof(lbl), "%s##body%d", b.name, i);
        if (ImGui::Selectable(lbl, state.bodySel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
            state.bodySel = i;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) state.bodyViewRequest = i;
        }
    }
    ImGui::EndChild();
    ImGui::TextDisabled(u8"двойной щелчок - лететь к телу");
    if (state.bodySel < 0 || state.bodySel >= (int)state.bodies.size()) return;
    Body& b = state.bodies[state.bodySel];
    ImGui::Separator();
    ImGui::Text(u8"%s - %s", b.name, b.type == bodies::Planet ? bodies::LookName(b.look) : bodies::TypeName(b.type));
    if (ImGui::Button(u8"Камера к телу")) state.bodyViewRequest = state.bodySel;
    ImGui::SameLine();
    if (ImGui::Button(u8"Удалить")) {
        if (state.followBody == state.bodySel) state.followBody = -1;
        else if (state.followBody > state.bodySel) state.followBody--;
        state.bodies.erase(state.bodies.begin() + state.bodySel); state.bodySel = (int)state.bodies.size() - 1; return;
    }
    ImGui::SameLine();
    if (ImGui::Button(u8"Убрать все")) { state.bodies.clear(); state.bodySel = -1; state.followBody = -1; return; }
    bool compact = b.type == bodies::Pulsar || b.type == bodies::Magnetar;
    if (state.realUnits) {
        // в привычных единицах
        double me = b.mass / bodies::kMearth;
        float rk = b.radius * 1000.0f;
        if (b.type == bodies::Star || b.type == bodies::WhiteDwarf) {
            float msun = (float)(b.mass / bodies::kMsun);
            if (ImGui::SliderFloat(u8"Масса, M☉##b", &msun, 0.01f, 60.0f, "%.3f", ImGuiSliderFlags_Logarithmic)) b.mass = (float)(msun * bodies::kMsun);
            float rs = b.radius / (float)bodies::kRsun;
            if (ImGui::SliderFloat(u8"Радиус, R☉##b", &rs, 0.005f, 100.0f, "%.3f", ImGuiSliderFlags_Logarithmic)) b.radius = (float)(rs * bodies::kRsun);
        } else {
            float mf = (float)me;
            if (ImGui::SliderFloat(u8"Масса, M⊕##b", &mf, 1e-4f, 4000.0f, "%.4g", ImGuiSliderFlags_Logarithmic)) b.mass = (float)(mf * bodies::kMearth);
            if (ImGui::SliderFloat(u8"Радиус, км##b", &rk, 100.0f, 200000.0f, "%.0f", ImGuiSliderFlags_Logarithmic)) b.radius = rk / 1000.0f;
        }
        float ph = std::fabs(b.period) / 3600.0f;
        if (!compact && ImGui::SliderFloat(u8"Сутки, ч##b", &ph, 0.5f, 6000.0f, "%.2f", ImGuiSliderFlags_Logarithmic)) b.period = std::copysign(ph * 3600.0f, b.period);
        double v = std::sqrt(b.vel[0] * b.vel[0] + b.vel[1] * b.vel[1] + b.vel[2] * b.vel[2]) * 299792.458;
        ImGui::TextDisabled(u8"скорость %.2f км/с", v);
        if (b.type == bodies::Planet) ImGui::TextDisabled(u8"равновесная температура %.0f К (%.0f °C)", b.teq, b.teq - 273.15f);
    } else {
        ImGui::SliderFloat(u8"Масса (доля массы дыры)##b", &b.mass, 0.0002f, 0.6f, "%.4f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat(u8"Радиус, Rs##b", &b.radius, 0.2f, 8.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    }
    ImGui::SliderFloat(u8"Яркость##b", &b.bright, 0.1f, 4.0f);
    if (b.type == bodies::Star || b.type == bodies::WhiteDwarf) {
        ImGui::SliderFloat(u8"Температура, К##b", &b.temp, 800.0f, 40000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat(u8"Корона##b", &b.corona, 0.0f, 2.0f);
        if (b.type == bodies::Star) {
            // look у звезды: 0 - узкий фильтр H-альфа (как снимки Солнца), 1 - глазом
            static const char* sv[] = {u8"в телескоп с фильтром H-альфа", u8"глазом (белый диск)"};
            int v = b.look == 1 ? 1 : 0;
            if (ImGui::Combo(u8"Как смотреть##bs", &v, sv, 2)) b.look = v;
        }
    }
    if (compact) {
        ImGui::SliderFloat(u8"Период вращения, с##b", &b.period, 0.0014f, 12.0f, "%.4f", ImGuiSliderFlags_Logarithmic);
        {
            // точное значение в миллисекундах
            float ms = b.period * 1000.0f;
            ImGui::SetNextItemWidth(140);
            if (ImGui::InputFloat(u8"точно, мс##bpms", &ms, 0.0f, 0.0f, "%.2f")) b.period = std::fmin(std::fmax(ms / 1000.0f, 0.0014f), 30.0f);
        }
        ImGui::SliderFloat(u8"Замедлить показ, раз##b", &state.pulsarSlow, 1.0f, 1000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        if (state.pulsarSlow > 1.0f) ImGui::TextDisabled(u8"на экране оборот за %.3f с (как в замедленной съёмке)", b.period * state.pulsarSlow);
        if (ImGui::SmallButton(u8"медленный, 2 с")) b.period = 2.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"Краб, 33 мс")) b.period = 0.0335f;
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"миллисекундный, 1.6 мс")) b.period = 0.0016f;
        if (b.period < 0.3f) ImGui::TextDisabled(u8"вращается быстрее, чем видит глаз: луч размазан в конус");
        ImGui::SliderFloat(u8"Изгиб лучей (запаздывание света)##b", &b.bend, 0.0f, 4.0f);
        ImGui::SliderFloat(u8"Угол магнитной оси, °##b", &b.magTilt, 0.0f, 90.0f, "%.0f");
        ImGui::SliderFloat(u8"Длина лучей##b", &b.beamLen, 3.0f, 80.0f, "%.0f");
        ImGui::SliderFloat(u8"Ширина лучей##b", &b.beamWidth, 0.2f, 4.0f);
        ImGui::SliderFloat(u8"Магнитосфера##b", &b.magneto, 0.0f, 2.0f);
        ImGui::SliderFloat(u8"Туманность ветра##b", &b.nebula, 0.0f, 2.0f);
    } else if (!state.realUnits) {
        ImGui::SliderFloat(u8"Период вращения, с##b", &b.period, 1.0f, 2000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    }
    ImGui::ColorEdit3(u8"Оттенок##b", b.tint, ImGuiColorEditFlags_NoInputs);
    ImGui::SameLine();
    if (ImGui::SmallButton(u8"как в природе")) { b.tint[0] = b.tint[1] = b.tint[2] = 1.0f; }
    if (b.type == bodies::Planet) ImGui::SliderFloat(u8"Отражает света##b", &b.albedo, 0.1f, 2.0f, "%.2f");
    if (b.type == bodies::Planet) {
        if (ImGui::BeginCombo(u8"Вид##b", bodies::LookName(b.look))) {
            for (int l = 0; l < bodies::kLooks; l++) if (ImGui::Selectable(bodies::LookName(l), b.look == l)) b.look = l;
            ImGui::EndCombo();
        }
        if (b.look >= bodies::PRock) {
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"другая")) b.seed = (int)((unsigned)b.seed * 1103515245u + 12345u) & 0x7fffffff;
        }
    }
    ImGui::SliderFloat(u8"Наклон оси, °##b", &b.axisTilt, 0.0f, 180.0f, "%.0f");
    ImGui::SliderFloat(u8"Поворот оси, °##b", &b.axisYaw, -180.0f, 180.0f, "%.0f");
    if (!state.realUnits) {
        float v = (float)std::sqrt(b.vel[0] * b.vel[0] + b.vel[1] * b.vel[1] + b.vel[2] * b.vel[2]);
        ImGui::TextDisabled(u8"скорость %.3f c, радиус = %.1f своих Rs", v, b.radius / std::fmax(2.0f * b.mass, 1e-6f));
    }
    if (compact) ImGui::TextDisabled(u8"свет у поверхности краснеет в %.2f раза", 1.0f / std::sqrt(std::fmax(1.0f - 2.0f * b.mass / b.radius, 0.02f)));
}

void UIManager::Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW) {
    if (state.showSettings) {
        // панель слева, фиксированной ширины, с прокруткой; разделы - вкладками
        ImGuiIO& pio = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(460, std::fmin(pio.DisplaySize.y - 24.0f, 860.0f)), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(360, 200), ImVec2(900, pio.DisplaySize.y - 24.0f));
        ImGui::Begin(u8"Панель Управления", &state.showSettings);
        // пока сам не выбрал вкладку - открыта та, что подходит к сцене
        static int uiTab = 0;
        static bool tabPicked = false;
        int forceTab = -1;
        if (!tabPicked) { int want = state.bodies.empty() ? 0 : 1; if (want != uiTab) forceTab = want; }
        if (ImGui::Button(u8"Сбросить сцену")) state.resetRequest = true;
        ImGui::SameLine();
        ImGui::TextDisabled("Ctrl+R");
        ImGui::Spacing();
        if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
            static const char* tn[] = {u8"Дыра", u8"Звёзды и планеты", u8"Полёт", u8"Графика"};
            for (int t = 0; t < 4; t++) {
                ImGuiTabItemFlags fl = (forceTab == t) ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(tn[t], nullptr, fl)) {
                    if (t != uiTab && forceTab != t) tabPicked = true;
                    uiTab = t;
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        ImGui::BeginChild("tabbody", ImVec2(0, 0), false);
        ImGui::PushItemWidth(-200.0f);

        if (uiTab == 0 && ImGui::CollapsingHeader(u8"Физика Черной Дыры", ImGuiTreeNodeFlags_DefaultOpen)) {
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

        if (uiTab == 1) DrawBodiesPanel(state);

        if (uiTab == 0 && ImGui::CollapsingHeader(u8"Двойная система", state.binary ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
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

        if (uiTab == 0 && ImGui::CollapsingHeader(u8"Дыра ест звезду", state.tdeOn ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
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

        if (uiTab == 0 && ImGui::CollapsingHeader(u8"Звезда рядом", state.starOn ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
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

        if (uiTab == 2 && ImGui::CollapsingHeader(u8"Полёт и часы", ImGuiTreeNodeFlags_DefaultOpen)) {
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

        if (uiTab == 0 && ImGui::CollapsingHeader(u8"За сингулярностью", ImGuiTreeNodeFlags_DefaultOpen)) {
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

        if (uiTab == 2 && ImGui::CollapsingHeader(u8"Камера", ImGuiTreeNodeFlags_DefaultOpen)) {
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

        if (uiTab == 3 && ImGui::CollapsingHeader(u8"Эффекты и Графика", ImGuiTreeNodeFlags_DefaultOpen)) {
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
            const char* grids[] = {u8"нет", u8"небесная сфера", u8"лист кривизны", u8"поверхности Керра"};
            ImGui::Combo(u8"Сетка пространства-времени", &state.gridMode, grids, 4);
            if (state.gridMode == 2) {
                ImGui::SliderFloat(u8"Высота листа, Rs", &state.sheetY, -40.0f, 0.0f, "%.1f");
                ImGui::SliderFloat(u8"Глубина прогиба", &state.sheetDepth, 0.0f, 2.0f);
                ImGui::SliderFloat(u8"Размер клетки, Rs", &state.sheetStep, 0.5f, 8.0f, "%.1f");
                ImGui::SliderFloat(u8"Яркость сетки", &state.sheetBright, 0.2f, 3.0f);
                ImGui::TextDisabled(u8"прогиб по Фламму: z = 2 sqrt(rs (r - rs)) от каждой массы");
            }
            ImGui::Checkbox(u8"Оффлайн рендер видео (100% ГПУ)", &state.offlineRender);
            ImGui::Checkbox(u8"Захватывать интерфейс (ImGui)", &state.captureImGui);
            bool bgStopped = (state.stopBackground > 0.5f);
            if (ImGui::Checkbox(u8"Остановка заднего фона", &bgStopped)) {
                state.stopBackground = bgStopped ? 1.0f : 0.0f;
            }
            ImGui::SliderFloat(u8"Качество (Лучи)", &state.quality, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Хроматическая аберрация", &state.chromAb, 0.0f, 0.05f);
            if (!state.bhOn) {
                // ширина луча EHT считается от тени дыры: без дыры это бессмысленно
                state.ehtMode = false;
                ImGui::TextDisabled(u8"EHT - только с дырой (размер луча от её тени)");
            } else ImGui::Checkbox(u8"Как видит EHT (радио 230 ГГц)", &state.ehtMode);
            if (state.ehtMode && state.telescopeMode) state.telescopeMode = false;
            if (state.ehtMode) {
                ImGui::SameLine(); ImGui::Checkbox(u8"снимок M87*", &state.ehtCompare);
                // M87* мы видим под ~17 градусов к оси джета
                if (ImGui::Button(u8"Вид как на M87* (17° к оси)")) state.ehtViewRequest = true;
            }
            ImGui::Checkbox(u8"Тепловизор", &state.thermalMode);
            if (ImGui::Checkbox(u8"Радиотелескоп (карта в децибелах)", &state.telescopeMode) && state.telescopeMode) state.ehtMode = false;
            ImGui::Checkbox(u8"Пикселизация (8-bit)", &state.pixelateMode);
        }
        ImGui::PopItemWidth();
        ImGui::EndChild();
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
