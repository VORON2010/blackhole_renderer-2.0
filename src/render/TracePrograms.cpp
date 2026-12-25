#include "TracePrograms.h"
#include "SkyVolumes.h"
#include "Tde.h"
#include "Gw.h"
#include <chrono>
#include <iostream>

static int Ms(std::chrono::steady_clock::time_point t0) {
    return (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}

void TracePrograms::Load(const std::string& code) {
    source = code;
    if (!wait) Common();          // при съёмке - только если понадобится
}

// Внутри тессеракта снаружи ничего не видно: дыру, тела и туманности выкидываем целиком
static const char* kTessOnly = "#define TESS_ONLY\n#define g_binary 0\n#define g_starOn 0\n#define g_spiralOn 0\n#define g_tdeOn 0\n#define g_ehtMode 0\n"
                               "#define g_tessBlend 1.0\n#define g_bhOn 0.0\n#define g_diskMode 0\n#define g_jetMode 0\n#define g_gwAmpR 0.0\n#define g_gw2A vec4(0.0)\n"
                               "#define g_bodyN 0\n#define g_grid 0\n#define g_volN 0\n";

static const char* kFarVol = "#define FAR_VOLUMES\n";

std::string TracePrograms::Defines(const SimulationState& s) {
    if (s.variants && s.tessBlend >= 0.999f) return kTessOnly;
    const char* farVol = SkyVolumes::NoneInView(s) ? kFarVol : "";
    bool waves = s.gwShow && (s.gwAmp * s.gwVisBoost > 0.0f || gw::Active());
    bool plain = s.variants && s.bhOn && !s.binary && !s.starOn && !(s.tdeOn && tde::G().active) && s.bodies.empty()
                 && s.gridMode == 0 && !s.ehtMode && !waves && s.tessBlend <= 0.0f;
    if (!plain) {
        // Дыры в сцене нет: диск, струи, приливы и волны выкидываем. Освободившееся место
        // занимает мелкая структура туманностей, в общий шейдер она не влезает.
        bool open = s.variants && !s.bhOn && !s.binary && !s.starOn && !(s.tdeOn && tde::G().active) && !s.ehtMode && s.tessBlend <= 0.0f;
        // Дыра и что-то ещё: вторая дыра, тела, звезда, прилив, волны, сетка. Чего нет - выкидываем.
        if (!open && s.variants && s.bhOn && s.tessBlend <= 0.0f && !s.life.on) {
            std::string d = "#define g_tessBlend 0.0\n#define g_bhOn 1.0\n";
            d += s.binary ? "#define g_binary 1\n" : "#define g_binary 0\n";
            if (!s.starOn) d += "#define g_starOn 0\n#define g_spiralOn 0\n";
            if (!(s.tdeOn && tde::G().active)) d += "#define g_tdeOn 0\n";
            if (s.bodies.empty()) d += "#define g_bodyN 0\n";
            if (!s.ehtMode) d += "#define g_ehtMode 0\n";
            if (!waves && !s.binary) d += "#define g_gwAmpR 0.0\n#define g_gw2A vec4(0.0)\n";
            d += "#define g_grid " + std::to_string(s.gridMode) + "\n";
            d += "#define g_diskMode " + std::to_string(s.diskMode) + "\n";
            d += "#define g_jetMode " + std::to_string(s.jetMode) + "\n";
            return d + (s.skyVolumes ? farVol : "#define g_volN 0\n");
        }
        if (!open) return "";
        std::string d = "#define g_binary 0\n#define g_starOn 0\n#define g_spiralOn 0\n#define g_tdeOn 0\n#define g_ehtMode 0\n"
                        "#define g_tessBlend 0.0\n#define g_bhOn 0.0\n#define g_diskMode 0\n#define g_jetMode 0\n#define NEB_FINE\n";
        // волны бывают только от пары тел; их след живёт и после смены сцены
        if (!waves && s.bodies.size() < 2) d += "#define g_gwAmpR 0.0\n#define g_gw2A vec4(0.0)\n";
        d += "#define g_grid " + std::to_string(s.gridMode) + "\n";
        if (s.bodies.empty()) d += "#define g_bodyN 0\n";
        if (s.life.on) d += "#define STAR_LIFE\n#define g_volN 0\n";
        else d += farVol;
        return d;
    }
    std::string d = "#define g_binary 0\n#define g_starOn 0\n#define g_spiralOn 0\n#define g_tdeOn 0\n#define g_bodyN 0\n"
                    "#define g_grid 0\n#define g_ehtMode 0\n#define g_gwAmpR 0.0\n#define g_gw2A vec4(0.0)\n#define g_tessBlend 0.0\n#define g_bhOn 1.0\n";
    d += "#define g_diskMode " + std::to_string(s.diskMode) + "\n";
    d += "#define g_jetMode " + std::to_string(s.jetMode) + "\n";
    if (!s.skyVolumes || s.life.on) d += "#define g_volN 0\n";
    else d += farVol;
    if (s.life.on) d += "#define STAR_LIFE\n";
    // у квазара самый длинный шейдер: чужие небеса в него не влезают
    if (s.diskMode == 1 && s.skyMode != 1 && s.skyMode != 2) d += "#define g_skyMode 0\n";
    return d;
}

GLuint TracePrograms::Common() {
    if (!common) common = createProgram(source);
    return common;
}

// Тот же вариант с облаками неба или без них: пока нужный собирается, рисуем этим
static std::string Sibling(std::string d) {
    const size_t at = d.find(kFarVol);
    if (at != std::string::npos) return d.erase(at, std::string(kFarVol).size());
    return d.find("#define g_volN 0") == std::string::npos ? d + kFarVol : std::string();
}

GLuint TracePrograms::Pick(const SimulationState& state) {
    std::string d = Defines(state);
    // проваливаемся в тессеракт: его вариант начинаем собирать заранее
    if (!wait && state.variants && state.tessBlend > 0.0f && state.tessBlend < 0.999f && !variants.count(kTessOnly))
        variants.emplace(kTessOnly, Variant{}).first->second.job = beginProgram(kTessOnly + source);
    // звезда кончит дырой: шейдер дыры собираем заранее, чтобы взрыв не моргнул
    if (!wait && state.life.on && state.life.finalHole && !state.bhOn && !d.empty() && variants.count(d) && variants[d].done) {
        SimulationState h = state;
        h.bhOn = true; h.bodies.clear();
        std::string hd = Defines(h);
        if (!hd.empty() && !variants.count(hd)) variants.emplace(hd, Variant{}).first->second.job = beginProgram(hd + source);
    }
    if (d.empty()) return Common();
    const std::string sib = Sibling(d);
    auto spare = [&]() -> GLuint {
        auto s = variants.find(sib);
        return s != variants.end() && s->second.done && s->second.prog ? s->second.prog : Common();
    };
    auto busy = [&]() {
        for (auto& v : variants) if (!v.second.done && !programReady(v.second.job)) return true;
        return false;
    };
    auto it = variants.find(d);
    if (it == variants.end()) {
        // по одному за раз: вторая сборка рядом только греет процессор
        if (!wait && busy()) return spare();
        it = variants.emplace(d, Variant{}).first;
        auto t0 = std::chrono::steady_clock::now();
        it->second.job = beginProgram(d + source);
        if (log) std::cerr << "variant start took " << Ms(t0) << " ms\n";
    }
    Variant& v = it->second;
    if (!v.done && (wait || programReady(v.job))) {
        auto t0 = std::chrono::steady_clock::now();
        v.prog = finishProgram(v.job); v.done = true;
        if (log) std::cerr << "shader variant: disk " << state.diskMode << (state.skyVolumes ? "" : ", flat sky") << (v.prog ? "" : " FAILED") << ", finish took " << Ms(t0) << " ms\n";
    }
    // сосед понадобится, как только камера повернётся к туманности: собираем заранее
    if (!wait && v.done && v.prog && !sib.empty() && !variants.count(sib) && !busy())
        variants.emplace(sib, Variant{}).first->second.job = beginProgram(sib + source);
    return v.done && v.prog ? v.prog : spare();
}
