#include "HolePanel.h"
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

void HolePanel::Draw(SimulationState& state) {
    if (ImGui::CollapsingHeader(u8"Физика Черной Дыры", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat(u8"Масса ЧД (размер)", &state.bhSize, 0.1f, 5.0f);
        ImGui::Checkbox(u8"Аккреционный диск", &state.diskOn);
        ImGui::SameLine(); ImGui::Checkbox(u8"Струи", &state.jetsOn);
        if (ImGui::Button(u8"Накормить газом")) state.feedRequest = true;
        ImGui::SameLine();
        if (ImGui::Button(u8"Накормить звездой")) { state.tdeOn = true; state.tdeRequest = true; }
        if (state.meal > 0.0f) ImGui::TextDisabled(u8"ест: осталось %.0f%% порции", 100.0f * state.meal);
        else if (!state.diskOn) ImGui::TextDisabled(u8"голодная: ни диска, ни струй, пока что-нибудь не упадёт");
        const char* dm[] = {u8"Тонкий диск", u8"Квазар", u8"Интерстеллар"};
        int mode = state.diskMode;
        if (ImGui::Combo(u8"Вид диска", &mode, dm, 3)) {
            SetDiskMode(state, mode);
        }
        ImGui::SliderFloat(u8"Размер диска", &state.outerRadiusRs, state.diskMode == 1 ? 100.0f : 5.0f, state.diskMode == 1 ? 480.0f : 50.0f);
        if (ImGui::Button(u8"Показать диск целиком")) state.quasarViewRequest = true;
        if (state.diskMode == 2) {
            FilmLook& f = state.film;
            ImGui::SliderFloat(u8"Тёплый оттенок", &f.warm, 0.0f, 2.5f);
            ImGui::SliderFloat(u8"Сияние вокруг", &f.haze, 0.0f, 3.0f);
            ImGui::SliderFloat(u8"Толщина диска", &f.thick, 0.3f, 3.0f);
            ImGui::SliderFloat(u8"Рваность краёв", &f.ragged, 0.3f, 2.0f);
            ImGui::SliderFloat(u8"Внутренний край", &f.inner, 0.6f, 1.8f);
            ImGui::SliderFloat(u8"Внешние полосы", &f.outer, 0.02f, 1.0f);
            ImGui::SliderFloat(u8"Звёзды за диском", &f.sky, 0.0f, 1.0f);
            ImGui::SliderFloat(u8"Ореол", &f.bloom, 0.0f, 1.5f);
            if (ImGui::Button(u8"Сбросить вид диска")) f = FilmLook();
        }
        ImGui::SliderFloat(u8"Спин (Вращение a)", &state.spin, 0.0f, 0.999f);
        ImGui::SliderFloat(u8"Заряд (Q)", &state.q, 0.0f, 1.0f);
        if (state.spin * state.spin + state.q * state.q > 1.0f)
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.45f, 1), u8"a² + Q² > 1: горизонта нет, это голая сингулярность (макс. заряд при этом спине %.3f)",
                               std::sqrt(std::fmax(1.0f - state.spin * state.spin, 0.0f)));
        ImGui::SliderFloat(u8"Темп аккреции", &state.accretionRate, 0.0f, 0.005f, "%.5f");
        ImGui::SliderFloat(u8"Яркость диска", &state.brightmut, 0.0f, 5.0f);
        const char* jm[] = {u8"Первые (ровные)", u8"С волокнами"};
        ImGui::Combo(u8"Вид джетов", &state.jetMode, jm, 2);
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
        StarColorUI(state);
        ImGui::Checkbox(u8"Каждая новая звезда другого цвета", &state.starRandomColor);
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
            ImGui::SliderFloat(u8"Расстояние до дыры, Rs", &state.starDist, std::fmax(1.5f * state.outerRadiusRs, 12.0f * state.bhSize), std::fmax(150.0f, 4.0f * state.outerRadiusRs));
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
}
