#pragma once
// Звёзды, которые не тела: донор (дыра перетягивает газ) и звезда, которую рвёт
// приливом. Лист кривизны продавливают и они - иначе на листе их не найти.
#include <cmath>
#include "State.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "Gw.h"

namespace sheet {

// out[i] = x, z (оси дыры), масса, радиус. Возвращает, сколько звёзд.
inline int Stars(const SimulationState& s, float out[2][4]) {
    int n = 0;
    if (!s.bhOn) return 0;
    float m1 = 0.5f * s.bhSize;
    if (s.starOn) {
        star::Derived d = star::Compute(s, false);
        float c = std::cos(s.starPhase), sn = std::sin(s.starPhase);
        out[n][0] = d.a * c; out[n][1] = -d.a * sn;
        // у лёгкой звезды прогиб честный, но не мельче заметного
        out[n][2] = std::fmax(d.m2, 0.02f * m1 * std::sqrt(std::fmax(d.life, 0.0f)));
        out[n][3] = std::fmax(d.rPole, 0.3f);
        n++;
    }
    const tde::Sim& g = tde::G();
    if (s.tdeOn && g.active && g.starFade > 0.03f) {
        // настоящая звезда в миллион раз легче дыры и ямы бы не дала: берём видимую
        out[n][0] = (float)g.sx[0]; out[n][1] = (float)g.sx[2];
        out[n][2] = 0.02f * m1 * g.core * g.starFade;
        out[n][3] = std::fmax(g.ghostR, 0.5f);
        n++;
    }
    return n;
}

inline float Height(const SimulationState& s, float x, float z, float edge) {
    float h = bodies::SheetHeight(s, x, z, edge);
    float st[2][4];
    int n = Stars(s, st);
    for (int i = 0; i < n; i++) h += s.sheetDepth * bodies::Dent(std::hypot(x - st[i][0], z - st[i][1]), st[i][2], st[i][3], edge);
    // рябь гравволн (карта - в осях мира, как и волны)
    h += gw::SheetWave(s, x, s.sheetY * s.bhSize, z);
    return h;
}

} // namespace sheet
