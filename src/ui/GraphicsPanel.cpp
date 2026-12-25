#include "GraphicsPanel.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <string>
#include "SingularityMap.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "SkyObjects.h"

void GraphicsPanel::Draw(SimulationState& state) {
    if (ImGui::CollapsingHeader(u8"Скорость и качество", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Checkbox(u8"МЕГА ТУРБО ОПТИМИЗОН", &state.turbo) && state.turbo) {
            state.resPreset = 0; state.autoQuality = true; state.renderScale = 1.0f;
        }
        if (state.turbo) ImGui::TextDisabled(u8"туманности плоские, кадр сам подстраивается под FPS");
        ImGui::SliderInt(u8"Предел FPS", &state.fpsCap, 0, 240, state.fpsCap > 0 ? "%d" : u8"без предела");
        ImGui::SliderInt(u8"FPS, когда камера стоит", &state.fpsIdle, 0, 60, state.fpsIdle > 0 ? "%d" : u8"как обычно");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"чем меньше, тем тише кулеры");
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
    }
    if (ImGui::CollapsingHeader(u8"Небо", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox(u8"Звёзды и туманности", &state.showBackground);
        if (state.showBackground) {
            ImGui::RadioButton(u8"Небо NASA (Gaia)", &state.skyMode, 1); ImGui::SameLine();
            ImGui::RadioButton(u8"Процедурное", &state.skyMode, 0); ImGui::SameLine();
            ImGui::RadioButton(u8"Туманности", &state.skyMode, 3);
            ImGui::RadioButton(u8"Глубокий космос", &state.skyMode, 4); ImGui::SameLine();
            ImGui::RadioButton(u8"Реликтовое излучение (Planck)", &state.skyMode, 2);
            if (state.skyMode == 2) ImGui::TextDisabled(u8"цвета условные: синее холоднее, рыжее теплее на 0.0002 градуса");
            ImGui::SliderFloat(u8"Яркость неба", &state.skyExposure, 0.1f, 8.0f);
            if (state.skyMode == 1 || state.skyMode == 2) ImGui::SliderFloat(u8"Поворот неба", &state.skyYaw, -180.0f, 180.0f);
            if (state.skyMode == 0 || state.skyMode >= 3) {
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
                ImGui::Checkbox(u8"Название в кадре", &state.nameShow);
                ImGui::Checkbox(u8"Кошачий Глаз: ледяная кромка", &state.catRim);
                ImGui::Checkbox(u8"Улитка: кометные узлы", &state.helixKnots);
                if (ImGui::Button(u8"Обзор (угол 60)")) state.fovDeg = 60.0f;
            }
        }
    }
    if (ImGui::CollapsingHeader(u8"Сетка")) {
        const char* grids[] = {u8"нет", u8"небесная сфера", u8"лист кривизны", u8"поверхности Керра"};
        ImGui::Combo(u8"Вид сетки", &state.gridMode, grids, 4);
        if (state.gridMode == 2) {
            ImGui::SliderFloat(u8"Высота листа, Rs", &state.sheetY, -40.0f, 0.0f, "%.1f");
            ImGui::SliderFloat(u8"Глубина прогиба", &state.sheetDepth, 0.0f, 2.0f);
            ImGui::SliderFloat(u8"Размер клетки, Rs", &state.sheetStep, 0.5f, 8.0f, "%.1f");
            ImGui::SliderFloat(u8"Яркость сетки", &state.sheetBright, 0.2f, 3.0f);
            ImGui::TextDisabled(u8"прогиб по Фламму: z = 2 sqrt(rs (r - rs)) от каждой массы");
        }
    }
    if (ImGui::CollapsingHeader(u8"Чем смотрим и запись")) {
        ImGui::Checkbox(u8"Видео в полном качестве (медленно)", &state.offlineRender);
        ImGui::Checkbox(u8"Панель попадает в видео", &state.captureImGui);
        bool bgStopped = (state.stopBackground > 0.5f);
        if (ImGui::Checkbox(u8"Остановить фон", &bgStopped)) {
            state.stopBackground = bgStopped ? 1.0f : 0.0f;
        }
        ImGui::SliderFloat(u8"Точность лучей", &state.quality, 0.1f, 5.0f);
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
        const char* scopes[] = {u8"глаз", u8"рентген (как Чандра)", u8"дешёвый телескоп 70 мм", u8"Sky-Watcher 200 мм с камерой", u8"Хаббл"};
        if (ImGui::Combo(u8"Чем смотрим", &state.viewMode, scopes, 5) && state.viewMode > 0) { state.ehtMode = false; state.telescopeMode = false; }
        if (state.viewMode == 4) { ImGui::SameLine(); ImGui::Checkbox(u8"палитра SHO", &state.hubbleSho); }
        ImGui::Checkbox(u8"Тепловизор", &state.thermalMode);
        if (ImGui::Checkbox(u8"Радиотелескоп (карта в децибелах)", &state.telescopeMode) && state.telescopeMode) state.ehtMode = false;
        ImGui::Checkbox(u8"Крупные пиксели", &state.pixelateMode);
    }
}
