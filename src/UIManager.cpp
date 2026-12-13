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
    if (s.ff.hitSingularity) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), u8"сингулярность: здесь ОТО перестаёт работать");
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

void UIManager::Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW) {
    if (state.showSettings) {
        ImGui::Begin(u8"Панель Управления", &state.showSettings, ImGuiWindowFlags_AlwaysAutoResize);

        if (ImGui::Button(u8"Сбросить сцену (Ctrl+R)")) state.resetRequest = true;

        if (ImGui::CollapsingHeader(u8"Физика Черной Дыры", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat(u8"Масса ЧД (размер)", &state.bhSize, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Размер диска", &state.outerRadiusRs, 5.0f, 50.0f);
            ImGui::SliderFloat(u8"Спин (Вращение a)", &state.spin, 0.0f, 0.999f);
            ImGui::SliderFloat(u8"Заряд (Q)", &state.q, 0.0f, 1.0f);
            ImGui::SliderFloat(u8"Темп аккреции", &state.accretionRate, 0.0f, 0.005f, "%.5f");
            ImGui::SliderFloat(u8"Яркость диска", &state.brightmut, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Яркость джетов", &state.jetBrightmut, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Длина джетов", &state.jetLength, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Ширина джетов", &state.jetWidth, 0.1f, 5.0f);
            ImGui::SliderFloat(u8"Плотность (Тьма)", &state.darkmut, 0.0f, 2.0f);
            ImGui::SliderFloat(u8"Доплеровское покраснение", &state.reddening, 0.0f, 1.0f);
            ImGui::SliderFloat(u8"Насыщенность цвета", &state.saturation, 0.0f, 2.0f);
            ImGui::ColorEdit3(u8"Цвет плазмы", state.diskColor);
            ImGui::SliderFloat(u8"Скорость вращения диска", &state.diskRotSpeed, 0.0f, 30.0f);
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
                ImGui::Checkbox(u8"Диск и джеты у второй", &state.bh2Disk);
                if (state.bh2Disk) ImGui::ColorEdit3(u8"Цвет диска второй", state.bh2Tint, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                if (ImGui::Button(u8"Вид на пару сбоку")) state.binViewRequest = true;
                ImGui::Checkbox(u8"Общий диск вокруг пары", &state.cbDisk);
                if (state.cbDisk) ImGui::SliderFloat(u8"Яркость общего диска", &state.cbBright, 0.0f, 4.0f);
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
        }

        if (ImGui::CollapsingHeader(u8"Тессеракт", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox(u8"За сингулярностью - тессеракт", &state.tessEnabled);
            ImGui::Checkbox(u8"Выход через белую дыру (в r < 0)", &state.exitOtherUniverse);
            if (state.tessBlend < 0.5f) { if (ImGui::Button(u8"Войти сейчас (T)")) state.tessRequest = 1; }
            else { if (ImGui::Button(u8"Выбраться наружу (T)")) state.tessRequest = -1; }
            ImGui::SliderInt(u8"Измерений", &state.tessDims, 3, 10);
            ImGui::SliderFloat(u8"Поворот в высших измерениях", &state.tessTwist, 0.0f, 5.0f);
            ImGui::SliderFloat(u8"Запоминать кадр раз в, с", &state.snapInterval, 1.0f, 20.0f, "%.0f");
            ImGui::Checkbox(u8"Карта сингулярности (K)", &state.showSingMap);
        }

        if (ImGui::CollapsingHeader(u8"Камера", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat(u8"Скорость камеры", &state.moveSpeed, 0.1f, 50.0f);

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
            ImGui::SliderFloat(u8"Масштаб рендера", &state.renderScale, 0.1f, 1.0f);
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
