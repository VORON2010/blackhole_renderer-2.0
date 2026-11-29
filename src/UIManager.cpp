#include "UIManager.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <glad/glad.h>
#include <cstdio>
#include <cmath>
#include "SingularityMap.h"
#include "Binary.h"

// Интерфейс как у рабочей программы: меню сверху, панель свойств слева с вкладками,
// строка состояния снизу. Плоские серые цвета, один приглушённый акцент.

static const float kPanelW = 340.0f;

void UIManager::Init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();

    // кириллица + греческие буквы (τ, Ω) + знаки вроде ≈, ⁻¹
    static ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder rb;
    rb.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    static const ImWchar extra[] = {0x0370, 0x03FF, 0x2000, 0x209F, 0x2190, 0x22FF, 0};
    rb.AddRanges(extra);
    rb.BuildRanges(&ranges);
    ImFont* f = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 15.0f, nullptr, ranges.Data);
    if (!f) io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\Arial.ttf", 15.0f, nullptr, ranges.Data);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0.0f;  st.ChildRounding = 0.0f; st.PopupRounding = 2.0f;
    st.FrameRounding = 2.0f;   st.GrabRounding = 2.0f;  st.TabRounding = 0.0f;
    st.ScrollbarRounding = 0.0f;
    st.WindowBorderSize = 1.0f; st.FrameBorderSize = 0.0f; st.TabBorderSize = 0.0f;
    st.WindowPadding = ImVec2(8, 8);
    st.FramePadding = ImVec2(6, 3);
    st.ItemSpacing = ImVec2(6, 4);
    st.ItemInnerSpacing = ImVec2(5, 4);
    st.IndentSpacing = 14.0f;
    st.ScrollbarSize = 11.0f;
    st.GrabMinSize = 8.0f;
    st.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    st.SeparatorTextPadding = ImVec2(0, 4);
    st.SeparatorTextBorderSize = 1.0f;

    auto rgb = [](int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); };
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text]              = rgb(214, 214, 214);
    c[ImGuiCol_TextDisabled]      = rgb(128, 128, 128);
    c[ImGuiCol_WindowBg]          = rgb(43, 43, 43, 0.97f);
    c[ImGuiCol_ChildBg]           = rgb(43, 43, 43, 0.0f);
    c[ImGuiCol_PopupBg]           = rgb(36, 36, 36, 0.98f);
    c[ImGuiCol_Border]            = rgb(24, 24, 24);
    c[ImGuiCol_FrameBg]           = rgb(29, 29, 29);
    c[ImGuiCol_FrameBgHovered]    = rgb(38, 38, 38);
    c[ImGuiCol_FrameBgActive]     = rgb(48, 48, 48);
    c[ImGuiCol_TitleBg]           = rgb(36, 36, 36);
    c[ImGuiCol_TitleBgActive]     = rgb(40, 40, 40);
    c[ImGuiCol_TitleBgCollapsed]  = rgb(36, 36, 36);
    c[ImGuiCol_MenuBarBg]         = rgb(35, 35, 35);
    c[ImGuiCol_ScrollbarBg]       = rgb(35, 35, 35);
    c[ImGuiCol_ScrollbarGrab]     = rgb(70, 70, 70);
    c[ImGuiCol_CheckMark]         = rgb(220, 220, 220);
    c[ImGuiCol_SliderGrab]        = rgb(84, 110, 150);
    c[ImGuiCol_SliderGrabActive]  = rgb(104, 136, 182);
    c[ImGuiCol_Button]            = rgb(58, 58, 58);
    c[ImGuiCol_ButtonHovered]     = rgb(70, 70, 70);
    c[ImGuiCol_ButtonActive]      = rgb(74, 98, 136);
    c[ImGuiCol_Header]            = rgb(58, 58, 58);
    c[ImGuiCol_HeaderHovered]     = rgb(66, 66, 66);
    c[ImGuiCol_HeaderActive]      = rgb(74, 98, 136);
    c[ImGuiCol_Separator]         = rgb(60, 60, 60);
    c[ImGuiCol_Tab]               = rgb(36, 36, 36);
    c[ImGuiCol_TabHovered]        = rgb(58, 58, 58);
    c[ImGuiCol_TabActive]         = rgb(52, 52, 52);
    c[ImGuiCol_TabUnfocused]      = rgb(36, 36, 36);
    c[ImGuiCol_TabUnfocusedActive]= rgb(48, 48, 48);
    c[ImGuiCol_ResizeGrip]        = rgb(0, 0, 0, 0.0f);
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

// Короткая строка «где мы» - для часов и строки состояния.
static const char* WhereText(const SimulationState& s, ImVec4& col) {
    float m = 0.5f * s.bhSize, sp = s.spin * m;
    float rp = m + std::sqrt(std::fmax(m*m - sp*sp, 0.0f)), rm = m - std::sqrt(std::fmax(m*m - sp*sp, 0.0f));
    float r = s.readR;
    col = ImVec4(0.78f, 0.78f, 0.78f, 1);
    if (s.tessBlend > 0.5f) { col = ImVec4(0.9f, 0.72f, 0.48f, 1); return u8"тессеракт"; }
    if (s.ff.hitSingularity) { col = ImVec4(0.9f, 0.5f, 0.45f, 1); return u8"сингулярность"; }
    if (r < 0) { col = ImVec4(0.6f, 0.75f, 0.95f, 1); return u8"вселенная r < 0"; }
    if (r < rm) { col = ImVec4(0.9f, 0.72f, 0.48f, 1); return u8"под внутренним горизонтом"; }
    if (r < rp) { col = ImVec4(0.9f, 0.6f, 0.45f, 1); return u8"под горизонтом"; }
    if (!s.readCanHover) { col = ImVec4(0.85f, 0.78f, 0.5f, 1); return u8"эргосфера"; }
    return u8"снаружи";
}

// Часы - небольшой блок в правом верхнем углу кадра.
static void DrawClocks(SimulationState& s, float top) {
    if (!s.showClocks || s.tessBlend > 0.5f) return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 10, top + 10), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("##clocks", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    char a[48], b[48];
    FormatTime(s.clockTau, a, sizeof(a));
    FormatTime(s.clockFar, b, sizeof(b));
    ImGui::TextDisabled(u8"своё время"); ImGui::SameLine(110); ImGui::Text("%s", a);
    ImGui::TextDisabled(u8"вдали");      ImGui::SameLine(110); ImGui::Text("%s", b);
    if (s.readDtdtau > 0) { ImGui::TextDisabled("dt/dτ"); ImGui::SameLine(110); ImGui::Text("%.3f", s.readDtdtau); }
    float m = 0.5f * s.bhSize;
    ImGui::TextDisabled(u8"r");          ImGui::SameLine(110); ImGui::Text(u8"%.3f Rs", s.readR / (2.0f * m));
    if (s.readTidalG > 1e-3f) { ImGui::TextDisabled(u8"прилив, 2 м"); ImGui::SameLine(110); ImGui::Text("%.3g g", s.readTidalG); }
    ImVec4 col; const char* w = WhereText(s, col);
    ImGui::TextColored(col, "%s", w);
    if (s.ff.whiteHoleTimer > 0) {
        s.ff.whiteHoleTimer -= io.DeltaTime;
        ImGui::TextColored(ImVec4(0.8f, 0.88f, 0.98f, 1), u8"вылет из белой дыры, вселенная %d", s.ff.universe);
    }
    ImGui::End();
}

static void Hint(const char* t) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(300); ImGui::TextUnformatted(t); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); }
}

static void ApplyBinaryPreset(SimulationState& s, float q, float s1, float s2, float dist, bool insp, float boost) {
    s.binary = true; s.bh2Mass = q; s.spin = s1; s.bh2Spin = s2;
    s.bh2Dist = s.bh2DistStart = dist; s.inspiral = insp; s.gwBoost = boost;
    s.merged.timer = 0.0f;
}

static void AddKeyframe(SimulationState& state, unsigned int fboB_id, int renderW) {
    Keyframe kf;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB_id);
    float d[4];
    glReadPixels(renderW - 3, 0, 1, 1, GL_RGBA, GL_FLOAT, d); kf.pos[0] = d[0]; kf.pos[1] = d[1]; kf.pos[2] = d[2];
    glReadPixels(renderW - 4, 0, 1, 1, GL_RGBA, GL_FLOAT, d); kf.fwd[0] = d[0]; kf.fwd[1] = d[1]; kf.fwd[2] = d[2];
    glReadPixels(renderW - 2, 0, 1, 1, GL_RGBA, GL_FLOAT, d); kf.right[0] = d[0]; kf.right[1] = d[1]; kf.right[2] = d[2];
    glReadPixels(renderW - 1, 0, 1, 1, GL_RGBA, GL_FLOAT, d); kf.up[0] = d[0]; kf.up[1] = d[1]; kf.up[2] = d[2];
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    kf.spin = state.spin; kf.q = state.q; kf.acc = state.accretionRate;
    kf.bright = state.brightmut; kf.dark = state.darkmut; kf.redden = state.reddening;
    kf.sat = state.saturation; kf.jetBright = state.jetBrightmut; kf.jetLength = state.jetLength; kf.jetWidth = state.jetWidth;
    kf.color[0] = state.diskColor[0]; kf.color[1] = state.diskColor[1]; kf.color[2] = state.diskColor[2];
    kf.radius = state.outerRadiusRs; kf.bhSize = state.bhSize; kf.rot = state.diskRotSpeed;
    kf.time = state.keyframes.empty() ? 0.0f : state.keyframes.back().time + 3.0f;
    state.keyframes.push_back(kf);
}

static void TabHole(SimulationState& s) {
    ImGui::SeparatorText(u8"Дыра");
    ImGui::SliderFloat(u8"Масса", &s.bhSize, 0.1f, 5.0f);
    ImGui::SliderFloat(u8"Спин a/M", &s.spin, 0.0f, 0.999f);
    ImGui::SliderFloat(u8"Заряд Q/M", &s.q, 0.0f, 1.0f);
    ImGui::SeparatorText(u8"Диск");
    ImGui::SliderFloat(u8"Внешний край, Rs", &s.outerRadiusRs, 5.0f, 50.0f);
    ImGui::SliderFloat(u8"Темп аккреции", &s.accretionRate, 0.0f, 0.005f, "%.5f");
    ImGui::SliderFloat(u8"Вращение", &s.diskRotSpeed, 0.0f, 30.0f);
    ImGui::SliderFloat(u8"Яркость", &s.brightmut, 0.0f, 5.0f);
    ImGui::SliderFloat(u8"Плотность", &s.darkmut, 0.0f, 2.0f);
    ImGui::SliderFloat(u8"Покраснение", &s.reddening, 0.0f, 1.0f);
    ImGui::SliderFloat(u8"Насыщенность", &s.saturation, 0.0f, 2.0f);
    ImGui::ColorEdit3(u8"Оттенок", s.diskColor, ImGuiColorEditFlags_NoInputs);
    ImGui::SeparatorText(u8"Джеты");
    ImGui::SliderFloat(u8"Яркость##jet", &s.jetBrightmut, 0.0f, 5.0f);
    ImGui::SliderFloat(u8"Длина", &s.jetLength, 0.1f, 5.0f);
    ImGui::SliderFloat(u8"Ширина", &s.jetWidth, 0.1f, 5.0f);
}

static void TabBinary(SimulationState& s) {
    ImGui::Checkbox(u8"Вторая дыра", &s.binary);
    if (s.binary) {
        ImGui::SliderFloat(u8"Масса, доля", &s.bh2Mass, 0.05f, 1.0f);
        ImGui::SliderFloat(u8"Спин", &s.bh2Spin, 0.0f, 0.99f);
        ImGui::SliderFloat(u8"Расстояние, Rs", &s.bh2Dist, 6.0f, 80.0f);
        ImGui::SliderFloat(u8"Ход орбиты", &s.orbitSpeed, 0.0f, 6.0f);
        ImGui::Checkbox(u8"Диск и джеты у второй", &s.bh2Disk);
        ImGui::SeparatorText(u8"Сближение");
        ImGui::Checkbox(u8"Излучение волн", &s.inspiral);
        Hint(u8"Орбита сжимается по формуле Петерса. Без ускорения слияния пришлось бы ждать годы.");
        if (s.inspiral) ImGui::SliderFloat(u8"Ускорение", &s.gwBoost, 1.0f, 100000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        binary::Derived bd = binary::Compute(s);
        float ts = binary::TimeScale(s);
        ImGui::TextDisabled(u8"период %.1f с · полость Роша %.1f / %.1f Rs", 6.2831853f / (bd.omega * ts), bd.disk1Outer, bd.disk2Outer);
        if (s.inspiral) ImGui::TextDisabled(u8"до слияния %.0f с", bd.tMergeSec);
    }
    if (s.merged.timer > 0.0f)
        ImGui::TextColored(ImVec4(0.9f, 0.72f, 0.48f, 1), u8"слияние: M %.3f, a %.2f, в волны %.1f%%",
                           s.merged.mass, s.merged.spin, 100.0f * s.merged.radiated / (s.merged.mass + s.merged.radiated));
    if (s.binary || s.gwAmp > 0.0f) {
        ImGui::SeparatorText(u8"Гравитационные волны");
        ImGui::Checkbox(u8"На небе", &s.gwShow); ImGui::SameLine(120); ImGui::Checkbox(u8"Звук", &s.gwSound);
        if (s.gwShow) ImGui::SliderFloat(u8"Усиление", &s.gwVisBoost, 1.0f, 400.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        if (s.gwSound) {
            ImGui::SliderFloat(u8"Громкость", &s.gwVolume, 0.0f, 1.0f);
            ImGui::SliderFloat(u8"Высота", &s.gwPitch, 2000.0f, 40000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        }
        float R = std::fmax(std::sqrt(s.camPos[0]*s.camPos[0] + s.camPos[1]*s.camPos[1] + s.camPos[2]*s.camPos[2]), 4.0f);
        ImGui::TextDisabled(u8"h у камеры %.1e (без усиления)", s.gwAmp / R);
    }
}

static void TabFlight(SimulationState& s, unsigned int fboB_id, int renderW) {
    ImGui::SeparatorText(u8"Падение");
    if (!s.ff.active) {
        if (ImGui::Button(u8"Отпустить (G)")) s.ffRequest = 1;
        ImGui::SameLine();
        if (ImGui::Button(u8"Круговая орбита")) s.ffRequest = 2;
        Hint(u8"Ставит камеру на круговую орбиту на текущем радиусе в плоскости диска. Ближе фотонной сферы таких орбит нет.");
        ImGui::SliderFloat(u8"Нач. скорость, c", &s.ffSpeed, 0.0f, 0.9f);
    } else {
        if (ImGui::Button(u8"Зависнуть (G)")) s.ffRequest = -1;
        ImGui::SliderFloat(u8"Тяга", &s.ffThrust, 0.0f, 0.2f, "%.3f");
    }
    ImGui::SliderFloat(u8"Ход времени", &s.ffTimeScale, 0.2f, 40.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat(u8"Масса, M☉", &s.massSun, 10.0f, 1.0e10f, "%.3g", ImGuiSliderFlags_Logarithmic);
    Hint(u8"Только для перевода часов и приливов в секунды и метры.");
    ImGui::Checkbox(u8"Часы", &s.showClocks); ImGui::SameLine();
    if (ImGui::SmallButton(u8"обнулить")) { s.clockTau = 0; s.clockFar = 0; }

    ImGui::SeparatorText(u8"Камера");
    ImGui::SliderFloat(u8"Скорость", &s.moveSpeed, 0.1f, 50.0f);
    if (ImGui::Button(u8"+ ключ (F6)")) AddKeyframe(s, fboB_id, renderW);
    ImGui::SameLine();
    if (s.keyframes.size() >= 2 && ImGui::Button(s.playCinematic ? u8"стоп" : u8"пролёт (F7)")) {
        s.playCinematic = !s.playCinematic; s.cinematicTime = 0.0f; s.forceCamPos = s.playCinematic;
    }
    ImGui::SameLine();
    if (ImGui::Button(u8"очистить")) { s.keyframes.clear(); s.playCinematic = false; s.forceCamPos = false; }
    ImGui::SliderFloat(u8"Темп пролёта", &s.cinematicSpeed, 0.1f, 5.0f);
    ImGui::TextDisabled(u8"ключей: %d", (int)s.keyframes.size());
}

static void TabTess(SimulationState& s) {
    if (s.tessBlend < 0.5f) { if (ImGui::Button(u8"Войти (T)")) s.tessRequest = 1; }
    else { if (ImGui::Button(u8"Выйти (T)")) s.tessRequest = -1; }
    ImGui::SameLine();
    if (ImGui::Button(u8"Карта (K)")) s.showSingMap = !s.showSingMap;
    ImGui::Checkbox(u8"За сингулярностью", &s.tessEnabled);
    Hint(u8"Включать тессеракт, когда камера попадает в кольцо. Дальше ОТО ничего не говорит, так что это уже фантазия.");
    ImGui::Checkbox(u8"Выход через белую дыру", &s.exitOtherUniverse);
    Hint(u8"При выходе камера оказывается во вселенной r < 0, где масса отталкивает. Иначе возвращается домой.");
    ImGui::SeparatorText(u8"Решётка");
    ImGui::SliderInt(u8"Измерений", &s.tessDims, 3, 10);
    ImGui::SliderFloat(u8"Поворот", &s.tessTwist, 0.0f, 5.0f);
    ImGui::SliderFloat(u8"Снимок раз в, с", &s.snapInterval, 1.0f, 20.0f, "%.0f");
}

static void TabView(SimulationState& s) {
    ImGui::SeparatorText(u8"Небо");
    ImGui::Checkbox(u8"Фон", &s.showBackground);
    if (s.showBackground) {
        ImGui::RadioButton(u8"карта NASA", &s.skyMode, 1); ImGui::SameLine();
        ImGui::RadioButton(u8"процедурное", &s.skyMode, 0);
        ImGui::SliderFloat(u8"Яркость##sky", &s.skyExposure, 0.1f, 8.0f);
        if (s.skyMode == 1) ImGui::SliderFloat(u8"Поворот##sky", &s.skyYaw, -180.0f, 180.0f);
    }
    ImGui::SeparatorText(u8"Сетка");
    const char* grids[] = {u8"нет", u8"небесная сфера", u8"плоскость экватора", u8"поверхности Керра"};
    ImGui::Combo(u8"Сетка", &s.gridMode, grids, 4);
    ImGui::SeparatorText(u8"Как смотреть");
    ImGui::Checkbox(u8"Глазами EHT", &s.ehtMode);
    Hint(u8"Радио 230 ГГц: размытие лучом телескопа, шум, палитра как на снимках M87* и Sgr A*.");
    if (s.ehtMode) {
        ImGui::SameLine(); if (ImGui::SmallButton(u8"вид M87*")) s.ehtViewRequest = true;
        ImGui::SameLine(); ImGui::Checkbox(u8"снимок", &s.ehtCompare);
    }
    ImGui::Checkbox(u8"Тепловизор", &s.thermalMode); ImGui::SameLine(150);
    ImGui::Checkbox(u8"Пиксели", &s.pixelateMode);
    ImGui::SliderFloat(u8"Аберрация", &s.chromAb, 0.0f, 0.05f);
    ImGui::SeparatorText(u8"Рендер");
    ImGui::SliderFloat(u8"Масштаб", &s.renderScale, 0.1f, 1.0f);
    ImGui::SliderFloat(u8"Качество", &s.quality, 0.1f, 5.0f);
    ImGui::Checkbox(u8"Видео без лагов", &s.offlineRender);
    Hint(u8"Во время записи кадры считаются с постоянным шагом времени и в полном разрешении, даже если FPS падает.");
    ImGui::Checkbox(u8"Видео с интерфейсом", &s.captureImGui);
}

void UIManager::Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW) {
    ImGuiIO& io = ImGui::GetIO();
    float menuH = 0.0f;

    // --- меню
    if (state.showSettings && ImGui::BeginMainMenuBar()) {
        menuH = ImGui::GetWindowSize().y;
        this->menuH = menuH;
        if (ImGui::BeginMenu(u8"Сцена")) {
            if (ImGui::MenuItem(u8"Сбросить сцену", "Ctrl+R")) state.resetRequest = true;
            ImGui::Separator();
            if (ImGui::MenuItem(u8"Скриншот", "F12")) state.takeScreenshot = true;
            if (ImGui::MenuItem(state.recording ? u8"Остановить запись" : u8"Запись видео", "F5")) state.recording = !state.recording;
            ImGui::Separator();
            if (ImGui::MenuItem(u8"Выход", "Alt+F4")) state.quitRequest = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(u8"Вид")) {
            ImGui::MenuItem(u8"Панель", "B", &state.showSettings);
            ImGui::MenuItem(u8"Карта сингулярности", "K", &state.showSingMap);
            ImGui::MenuItem(u8"Мини-карта горизонтов", "M", &state.showMap);
            ImGui::MenuItem(u8"Часы", nullptr, &state.showClocks);
            ImGui::MenuItem(u8"Память в строке состояния", "N", &state.showMonitor);
            ImGui::Separator();
            if (ImGui::MenuItem(u8"Полный экран", "F11")) state.fullscreenRequest = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(u8"Режим")) {
            if (ImGui::MenuItem(state.ff.active ? u8"Зависнуть" : u8"Свободное падение", "G")) state.ffRequest = state.ff.active ? -1 : 1;
            if (ImGui::MenuItem(state.tessBlend > 0.5f ? u8"Выйти из тессеракта" : u8"В тессеракт", "T")) state.tessRequest = state.tessBlend > 0.5f ? -1 : 1;
            ImGui::MenuItem(u8"Глазами EHT", nullptr, &state.ehtMode);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(u8"Пресеты")) {
            if (ImGui::MenuItem(u8"Одна дыра")) { state.binary = false; state.inspiral = false; }
            ImGui::Separator();
            if (ImGui::MenuItem(u8"Равные массы")) ApplyBinaryPreset(state, 1.0f, 0.7f, 0.7f, 30.0f, false, 30.0f);
            if (ImGui::MenuItem(u8"Лёгкая спутница")) ApplyBinaryPreset(state, 0.25f, 0.95f, 0.3f, 24.0f, false, 30.0f);
            if (ImGui::MenuItem(u8"Слияние")) ApplyBinaryPreset(state, 0.8f, 0.6f, 0.5f, 22.0f, true, 40.0f);
            if (ImGui::MenuItem(u8"Широкая пара")) ApplyBinaryPreset(state, 0.5f, 0.9f, 0.9f, 60.0f, false, 30.0f);
            ImGui::Separator();
            if (ImGui::MenuItem(u8"M87* глазами EHT")) { state.ehtMode = true; state.ehtViewRequest = true; state.binary = false; }
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    // --- строка состояния
    float statusH = ImGui::GetFrameHeight() + 2.0f;
    this->statusH = statusH;
    this->panelW = kPanelW;
    if (state.showSettings) {
        ImGui::SetNextWindowPos(ImVec2(0, io.DisplaySize.y - statusH));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, statusH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 3));
        ImGui::Begin("##status", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImVec4 col; const char* where = WhereText(state, col);
        ImGui::TextColored(col, "%s", where);
        ImGui::SameLine(0, 18); ImGui::TextDisabled(u8"r %.2f Rs", state.readR / state.bhSize);
        ImGui::SameLine(0, 18); ImGui::TextDisabled(state.ff.active ? u8"падение" : u8"двигатели");
        if (state.binary) { ImGui::SameLine(0, 18); ImGui::TextDisabled(u8"двойная, %.1f Rs", state.bh2Dist); }
        if (state.ff.universe > 0) { ImGui::SameLine(0, 18); ImGui::TextDisabled(u8"вселенная %d", state.ff.universe); }
        if (state.recording && (currentFrame / 15) % 2 == 0) { ImGui::SameLine(0, 18); ImGui::TextColored(ImVec4(0.85f, 0.3f, 0.3f, 1), u8"● запись"); }
        if (screenshotTimer > 0.0f) { ImGui::SameLine(0, 18); ImGui::TextDisabled(u8"скриншот сохранён в screenshoots/"); }
        if (state.videoSavedTimer > 0.0f) { ImGui::SameLine(0, 18); ImGui::TextDisabled(u8"видео: %s", state.lastSavedVideo); }
        char right[96];
        if (state.showMonitor) std::snprintf(right, sizeof(right), u8"%.0f FPS · лучи %.1f мс · %.0f МБ", fps, state.gpuTraceMs, ramMB);
        else std::snprintf(right, sizeof(right), u8"%.0f FPS · лучи %.1f мс", fps, state.gpuTraceMs);
        ImGui::SameLine(io.DisplaySize.x - ImGui::CalcTextSize(right).x - 12);
        ImGui::TextDisabled("%s", right);
        ImGui::End();
        ImGui::PopStyleVar();
    }

    // --- панель свойств слева
    if (state.showSettings) {
        ImGui::SetNextWindowPos(ImVec2(0, menuH));
        ImGui::SetNextWindowSize(ImVec2(kPanelW, io.DisplaySize.y - menuH - statusH));
        ImGui::Begin("##props", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoMove);
        ImGui::PushItemWidth(-128.0f);
        if (ImGui::BeginTabBar("##tabs")) {
            if (ImGui::BeginTabItem(u8"Дыра")) { TabHole(state); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(u8"Пара")) { TabBinary(state); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(u8"Полёт")) { TabFlight(state, fboB_id, renderW); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(u8"10D")) { TabTess(state); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(u8"Вид")) { TabView(state); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }
        ImGui::PopItemWidth();
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::Separator();
        if (ImGui::Button(u8"Сбросить сцену", ImVec2(-1, 0))) state.resetRequest = true;
        ImGui::End();
    }

    singmap::Window(state);
    if (state.ehtMode && state.ehtCompare && ehtTex) {
        ImGui::SetNextWindowSize(ImVec2(360, 260), ImGuiCond_FirstUseEver);
        ImGui::Begin(u8"M87*, EHT 2019", &state.ehtCompare);
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::Image((ImTextureID)(intptr_t)ehtTex, ImVec2(w, w * ehtH / (float)ehtW));
        ImGui::TextDisabled(u8"EHT Collaboration / ESO, CC BY 4.0");
        ImGui::TextDisabled(u8"наш луч %.0f px, 0.48 диаметра тени", state.ehtSigmaPx * 2.355f);
        ImGui::End();
    }
    DrawClocks(state, menuH);

    // без панели - только короткие уведомления
    if (!state.showSettings) {
        if (state.recording && (currentFrame / 15) % 2 == 0) {
            ImGui::SetNextWindowPos(ImVec2(12, 10));
            ImGui::Begin("##rec", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
            ImGui::TextColored(ImVec4(0.85f, 0.3f, 0.3f, 1), u8"● запись");
            ImGui::End();
        }
    }
}

void UIManager::EndFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
