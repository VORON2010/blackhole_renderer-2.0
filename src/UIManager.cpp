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
#include "SkyObjects.h"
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
// Цвет поглощаемой звезды: готовые классы и точная температура
static void StarColorUI(SimulationState& state) {
    struct P { const char* n; float T; ImVec4 c; };
    const P ps[6] = {{u8"Красная", 3100.0f, {0.75f, 0.2f, 0.1f, 1}}, {u8"Оранжевая", 4300.0f, {0.8f, 0.42f, 0.12f, 1}},
                     {u8"Как Солнце", 5400.0f, {0.75f, 0.6f, 0.2f, 1}}, {u8"Белая", 7600.0f, {0.55f, 0.57f, 0.62f, 1}},
                     {u8"Голубая", 11000.0f, {0.25f, 0.45f, 0.8f, 1}}, {u8"Синяя", 22000.0f, {0.18f, 0.28f, 0.85f, 1}}};
    for (int i = 0; i < 6; i++) {
        if (i % 3) ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ps[i].c);
        if (ImGui::Button(ps[i].n)) { state.starTemp = ps[i].T; state.starRandomColor = false; }
        ImGui::PopStyleColor();
    }
    ImGui::SliderFloat(u8"Температура звезды, К", &state.starTemp, 2600.0f, 30000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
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
        if (!tabPicked) { int want = state.openTab >= 0 ? state.openTab : (state.bodies.empty() ? 0 : 1); if (want != uiTab) forceTab = want; }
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
            const char* dm[] = {u8"Тонкий диск", u8"Квазар"};
            if (ImGui::Combo(u8"Вид диска", &state.diskMode, dm, 2)) {
                state.outerRadiusRs = state.diskMode == 1 ? 300.0f : 20.0f;
                state.quasarViewRequest = true;
            }
            ImGui::SliderFloat(u8"Размер диска", &state.outerRadiusRs, state.diskMode == 1 ? 100.0f : 5.0f, state.diskMode == 1 ? 480.0f : 50.0f);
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

        if (uiTab == 1) bodiesPanel.Draw(state);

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
            StarColorUI(state);
            ImGui::Checkbox(u8"Каждая новая звезда другого цвета", &state.starRandomColor);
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
                StarColorUI(state);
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
            if (ImGui::Checkbox(u8"МЕГА ТУРБО ОПТИМИЗОН", &state.turbo) && state.turbo) {
                state.resPreset = 0; state.autoQuality = true; state.renderScale = 1.0f;
            }
            if (state.turbo) ImGui::TextDisabled(u8"туманности плоские, кадр сам подстраивается под FPS");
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
                ImGui::RadioButton(u8"Реликтовое излучение (Planck)", &state.skyMode, 2);
                if (state.skyMode == 2) ImGui::TextDisabled(u8"цвета условные: синее холоднее, рыжее теплее на 0.0002 градуса");
                ImGui::SliderFloat(u8"Яркость неба", &state.skyExposure, 0.1f, 8.0f);
                if (state.skyMode != 0) ImGui::SliderFloat(u8"Поворот неба", &state.skyYaw, -180.0f, 180.0f);
                if (state.skyMode == 0) {
                    ImGui::SliderInt(u8"Номер неба", &state.skySeed, 0, 999);
                    ImGui::SameLine();
                    if (ImGui::Button(u8"Другое")) state.skySeed = (state.skySeed * 7 + 13) % 1000;
                    // телепорт к знаменитым галактикам и туманностям
                    ImGui::Combo(u8"Объект", &state.skyObject,
                        [](void* sd, int i) -> const char* { return skyobj::NameAll(i, *(int*)sd); },
                        &state.skySeed, skyobj::kAll, 24);
                    ImGui::SameLine();
                    if (ImGui::Button(u8"Телепорт")) state.teleportRequest = state.skyObject;
                    ImGui::SameLine();
                    if (ImGui::Button(u8"Долететь")) { state.flyRequest = state.skyObject; state.skyVolumes = true; }
                    if (ImGui::Button(u8"Обзор (угол 60)")) state.fovDeg = 60.0f;
                }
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
    clocks.Draw(state);
    map.Draw(state);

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
