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
    nameFont = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 28.0f, NULL, ranges.Data);
    // знаков Солнца и Земли в обычном шрифте нет
    if (FILE* fs = std::fopen("C:\\Windows\\Fonts\\seguisym.ttf", "rb")) {
        std::fclose(fs);
        static const ImWchar astro[] = {0x2295, 0x2295, 0x2609, 0x2609, 0};
        ImFontConfig mc; mc.MergeMode = true;
        mc.DstFont = io.Fonts->Fonts[0];
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisym.ttf", 17.0f, &mc, astro);
    }

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Тёмно-серая тема в духе Blender: ровные плоскости, тонкие границы, один
    // песочный тон для активного - без свечения и ярких акцентов.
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
    auto g = [](float v, float a = 1.0f) { return ImVec4(v * 1.01f, v, v * 0.975f, a); };
    const ImVec4 acc(0.52f, 0.43f, 0.30f, 1.0f), accHi(0.64f, 0.53f, 0.37f, 1.0f);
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
    c[ImGuiCol_CheckboxSelectedBg] = g(0.27f);
    c[ImGuiCol_CheckMark] = ImVec4(0.90f, 0.80f, 0.62f, 1.0f);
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
    c[ImGuiCol_TabActive] = g(0.235f);
    c[ImGuiCol_TabUnfocused] = g(0.13f);
    c[ImGuiCol_TabUnfocusedActive] = g(0.18f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.52f, 0.43f, 0.30f, 0.45f);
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

void UIManager::Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW) {
    flightPanel.fboB_id = fboB_id; flightPanel.renderW = renderW;
    ControlPanel(state);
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

    Notices(state, fps, ramMB, screenshotTimer, currentFrame);
}

void UIManager::ControlPanel(SimulationState& state) {
    if (state.life.on) lifePanel.Scale(state);
    if (state.nameShow && state.skyPlace > 0 && state.flyT < 0.0f && !state.life.on) {
        // у чего стоим: название внизу справа, с тенью, чтобы читалось и на ярком газе
        const char* n = skyobj::NameAll(state.skyPlace - 1, state.skySeed);
        ImDrawList* d = ImGui::GetForegroundDrawList();
        ImFont* f = nameFont ? nameFont : ImGui::GetFont();
        const ImVec2 D = ImGui::GetIO().DisplaySize, q = f->CalcTextSizeA(28.0f, 4000.0f, 0.0f, n);
        const ImVec2 at(D.x - q.x - 28.0f, D.y - q.y - 22.0f);
        d->AddText(f, 28.0f, ImVec2(at.x + 1.5f, at.y + 1.5f), IM_COL32(0, 0, 0, 200), n);
        d->AddText(f, 28.0f, at, IM_COL32(232, 226, 212, 235), n);
    }
    if (!state.showSettings) return;
    // панель слева, фиксированной ширины, с прокруткой; разделы - вкладками
    ImGuiIO& pio = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520, std::fmin(pio.DisplaySize.y - 24.0f, 860.0f)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(360, 200), ImVec2(900, pio.DisplaySize.y - 24.0f));
    ImGui::Begin(u8"Панель управления", &state.showSettings);
    // пока сам не выбрал вкладку - открыта та, что подходит к сцене
    static int uiTab = 4;
    static bool tabPicked = false;
    int forceTab = -1;
    if (!tabPicked) { int want = state.openTab >= 0 ? state.openTab : 4; if (want != uiTab) forceTab = want; }
    if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
        static const char* tn[] = {u8"Дыра", u8"Звёзды и планеты", u8"Полёт", u8"Графика", u8"Места"};
        static const int order[] = {4, 0, 1, 2, 3};      // номера вкладок старые: на них ссылается ключ tab=
        for (int t : order) {
            ImGuiTabItemFlags fl = (forceTab == t) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(tn[t], nullptr, fl)) {
                if (t != uiTab && forceTab != t) tabPicked = true;
                uiTab = t;
                ImGui::EndTabItem();
            }
        }
        if (ImGui::TabItemButton(u8"Сброс", ImGuiTabItemFlags_Trailing)) state.resetRequest = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ctrl+R");
        ImGui::EndTabBar();
    }
    ImGui::BeginChild("tabbody", ImVec2(0, 0), false);
    ImGui::PushItemWidth(-200.0f);

    Panel* const tabs[] = {&holePanel, &bodiesPanel, &flightPanel, &graphicsPanel, &placesPanel};
    if (uiTab == 1) lifePanel.Draw(state);
    tabs[uiTab]->Draw(state);
    ImGui::PopItemWidth();
    ImGui::EndChild();
    ImGui::End();
}

void UIManager::Notices(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame) {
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
        if ((currentFrame / 15) % 2 == 0) ImGui::TextColored(ImVec4(0.85f, 0.25f, 0.2f, 1), u8"запись, F5 - стоп");
        ImGui::End();
    }

    if (state.videoSavedTimer > 0.0f) {
        ImGui::SetNextWindowPos(ImVec2(20, 20));
        ImGui::Begin("VideoSaved", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::Text(u8"Видео сохранено: %s", state.lastSavedVideo);
        ImGui::End();
    }

    if (screenshotTimer > 0.0f) {
        ImGui::SetNextWindowPos(ImVec2(10, 10));
        ImGui::Begin("Notif", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::Text(u8"Снимок сохранён в папку screenshoots");
        ImGui::End();
    }
}

void UIManager::EndFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
