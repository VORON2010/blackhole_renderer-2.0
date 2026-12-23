#include <cstring>
#include "BodiesPanel.h"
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
void BodiesPanel::Draw(SimulationState& state) {
    if (!ImGui::CollapsingHeader(u8"Звёзды, планеты и пульсары", state.bodies.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::Checkbox(u8"Чёрная дыра в сцене", &state.bhOn);
    ImGui::TextDisabled(u8"Готовые сцены:");
    for (int k = 0; k <= bodies::kPresets; k++) {
        const int i = k < bodies::kPresets ? k : bodies::kPulsarCrab;
        if (k % 3 != 0) ImGui::SameLine();
        if (ImGui::Button(bodies::PresetName(i))) {
            // случайная система: каждое нажатие - новая
            if (i == 7) state.addSeed = (int)(((unsigned)state.addSeed * 1103515245u + 12345u) % 1000000u);
            state.bodyPresetRequest = i;
        }
    }
    if (state.realUnits && !state.bodies.empty() && state.bodies[0].type == bodies::Star && std::strcmp(state.bodies[0].name, u8"Солнце") != 0)
        ImGui::TextDisabled(u8"система %s, зерно %d", state.bodies[0].name, state.addSeed);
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
    ImGui::SliderFloat(u8"Высота атмосфер", &state.atmGlow, 1.0f, 5.0f, "x%.1f");
    ImGui::SliderFloat(u8"Глубина кратеров", &state.reliefK, 0.5f, 4.0f, "x%.1f");
    ImGui::SliderFloat(u8"Скорость арок звёзд", &state.plasmaSpeed, 0.0f, 20.0f, "x%.1f");
    if (state.realUnits) {
        ImGui::Checkbox(u8"Пояс астероидов", &state.asteroidBelt);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"влететь в него")) state.sceneViewRequest = 2;
    }
    if (ImGui::SmallButton(u8"Подлететь к кольцам")) state.sceneViewRequest = 1;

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
    ImGui::TextDisabled(u8"Поставить мышью на карте (щелчок - место, тянуть - скорость):");
    for (int t = 0; t < bodies::TypeCount; t++) {
        if (t != 0) ImGui::SameLine();
        bool on = state.placeType == t;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button((std::string(bodies::TypeName(t)) + "##place").c_str())) { state.placeType = on ? -1 : t; state.showMap = true; }
        if (on) ImGui::PopStyleColor();
    }
    if (state.placeType >= 0) { if (ImGui::SmallButton(u8"хватит ставить")) state.placeType = -1; }
    ImGui::TextDisabled(u8"Гравитация: Ньютон + поправки ОТО (1PN - поворот орбит,");
    ImGui::TextDisabled(u8"2.5PN - потеря энергии на волны: пары сходятся и сливаются)");
    if (state.gw2Amp > 0.0f) {
        // волна от самой громкой пары: частота и сколько до слияния по Петерсу
        double fHz = state.gw2Omega / 6.283185307 * (state.realUnits ? bodies::kSecond : 1.0);
        ImGui::Text(u8"Волны: h*R = %.3g, частота %.3g %s", state.gw2Amp, fHz, state.realUnits ? u8"Гц" : u8"1/ед.");
        if (state.gwMergeFlash > 0.0f) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1.0f), u8"звон после слияния"); }
    }
    ImGui::Checkbox(u8"Показывать волны##b", &state.gwShow);
    if (state.gwShow) {
        ImGui::SameLine(); ImGui::SetNextItemWidth(120);
        ImGui::SliderFloat(u8"на листе##gws", &state.gwSheet, 0.0f, 4.0f, "%.1f");
        ImGui::SetNextItemWidth(220);
        ImGui::SliderFloat(u8"усиление для глаза##gwb", &state.gwVisBoost, 1.0f, 400.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        if (state.gridMode != 2) { ImGui::SameLine(); if (ImGui::SmallButton(u8"включить лист")) state.gridMode = 2; }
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
        if (b.type == bodies::Hole) {
            float msun = (float)(b.mass / bodies::kMsun);
            if (ImGui::SliderFloat(u8"Масса, M☉##bh", &msun, 3.0f, 1e10f, "%.4g", ImGuiSliderFlags_Logarithmic)) { b.mass = (float)(msun * bodies::kMsun); b.radius = 2.0f * b.mass; }
            ImGui::TextDisabled(u8"горизонт %.4g км", b.radius * 1000.0f);
        } else if (b.type == bodies::Star || b.type == bodies::WhiteDwarf) {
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
        if (b.type == bodies::Hole) {
            if (ImGui::SliderFloat(u8"Масса (доля массы главной дыры)##bh", &b.mass, 0.005f, 4.0f, "%.3f", ImGuiSliderFlags_Logarithmic)) b.radius = 2.0f * b.mass;
            ImGui::TextDisabled(u8"горизонт %.3f Rs", b.radius);
        } else {
            ImGui::SliderFloat(u8"Масса (доля массы дыры)##b", &b.mass, 0.0002f, 0.6f, "%.4f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat(u8"Радиус, Rs##b", &b.radius, 0.2f, 8.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
        }
    }
    {
        // точная расстановка: положение и скорость числами
        float sp = state.realUnits ? 1000.0f : 0.05f;
        ImGui::DragScalarN(u8"Положение##bp", ImGuiDataType_Double, b.pos, 3, sp, nullptr, nullptr, "%.3f");
        ImGui::DragScalarN(u8"Скорость, c##bv", ImGuiDataType_Double, b.vel, 3, 0.0005f, nullptr, nullptr, "%.4f");
        if (ImGui::SmallButton(u8"скорость круговой орбиты")) bodies::CircularVelocity(state, b.pos, state.bodySel, b.vel);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"остановить")) { for (int k = 0; k < 3; k++) b.vel[k] = 0.0; }
    }
    if (b.type == bodies::Hole) return;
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
            for (int l = 0; l < bodies::kLooks; l++) if (ImGui::Selectable(bodies::LookName(l), b.look == l)) {
                b.look = l;
                if (bodies::Baked(l)) {
                    // поверхность и атмосфера под новый вид, климат - по месту, где тело сейчас
                    b.teqBake = b.teq > 0.0f ? b.teq : 288.0f;
                    bodies::Rng rg((uint32_t)b.seed * 7u + 3u);
                    bodies::Genome(b, b.mass / bodies::kMearth, rg);
                } else { for (float& a : b.atm) a = 0.0f; }
            }
            ImGui::EndCombo();
        }
        if (b.look >= bodies::PRock) {
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"другая")) {
                b.seed = (int)((unsigned)b.seed * 1103515245u + 12345u) & 0x7fffffff;
                if (bodies::Baked(b.look)) { bodies::Rng rg((uint32_t)b.seed * 7u + 3u); bodies::Genome(b, b.mass / bodies::kMearth, rg); }
            }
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
