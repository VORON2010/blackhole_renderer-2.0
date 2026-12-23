#pragma once
// Двойная чёрная дыра: орбита вокруг общего центра масс, сближение из-за
// гравитационных волн и слияние. Единицы как в шейдере: G = c = 1,
// масса главной M1 = 0.5 * bhSize (тогда её радиус Шварцшильда = bhSize).
#include "State.h"
#include <cmath>

namespace binary {

inline float Horizon(float m, float spin) {
    float a = spin * m;
    return m + std::sqrt(std::fmax(m * m - a * a, 0.0f));
}

// Радиус ISCO для прямой орбиты в Керре (Бардин, Пресс, Тьюколски 1972).
inline float Isco(float m, float spin) {
    float a = std::fmin(std::fabs(spin), 0.999f);
    float z1 = 1.0f + std::cbrt(1.0f - a * a) * (std::cbrt(1.0f + a) + std::cbrt(1.0f - a));
    float z2 = std::sqrt(3.0f * a * a + z1 * z1);
    return m * (3.0f + z2 - std::sqrt((3.0f - z1) * (3.0f + z1 + 2.0f * z2)));
}

// Радиус полости Роша по Эгглтону (1983), в долях расстояния.
inline float RocheLobe(float q) {
    float q23 = std::pow(q, 2.0f / 3.0f);
    return 0.49f * q23 / (0.6f * q23 + std::log(1.0f + std::cbrt(q)));
}

// Во сколько раз игровое время быстрее времени в единицах M (орбита на 26 Rs
// длится минуты реального счёта, без ускорения её не видно).
inline float TimeScale(const SimulationState& s) { return 16.0f * s.orbitSpeed; }

struct Derived {
    float m1, m2, M;
    float omega;      // угловая скорость относительной орбиты
    float r1[3], r2[3];
    float v2[3];
    float disk1Outer, disk2Outer;
    float tMergeSec;  // сколько секунд игры до слияния при текущем ускорении
    float fGw;        // частота гравволн в единицах 1/M
};

inline Derived Compute(const SimulationState& s) {
    Derived d{};
    d.m1 = 0.5f * s.bhSize;
    d.m2 = d.m1 * s.bh2Mass;
    d.M = d.m1 + d.m2;
    float a = s.bh2Dist;
    d.omega = std::sqrt(d.M / (a * a * a));
    float ph = s.bh2Phase;
    float rel[3] = {a * std::cos(ph), 0.0f, -a * std::sin(ph)};
    float vrel[3] = {-d.omega * a * std::sin(ph), 0.0f, -d.omega * a * std::cos(ph)};
    for (int i = 0; i < 3; i++) {
        d.r1[i] = -d.m2 / d.M * rel[i];
        d.r2[i] = d.m1 / d.M * rel[i];
        d.v2[i] = d.m1 / d.M * vrel[i];
    }
    // приливная обрезка дисков: ~0.8 радиуса полости Роша каждой дыры
    float q = d.m2 / d.m1;
    d.disk1Outer = std::fmin(s.outerRadiusRs, 0.8f * RocheLobe(1.0f / q) * a);
    d.disk2Outer = std::fmin(s.outerRadiusRs * q, 0.8f * RocheLobe(q) * a);   // как у главной, в её масштабе
    // время до слияния по Петерсу (1964) для круговой орбиты
    float tM = 5.0f / 256.0f * a * a * a * a / (d.m1 * d.m2 * d.M);
    d.tMergeSec = tM / (TimeScale(s) * std::fmax(s.gwBoost, 1.0f));
    d.fGw = d.omega / 3.14159265f;
    return d;
}

// Ближе этого дыры не подходят: пара остаётся парой, без слияния.
inline float MinDist(const SimulationState& s) {
    float m1 = 0.5f * s.bhSize, m2 = m1 * s.bh2Mass, M = m1 + m2;
    float r1 = Horizon(m1, s.spin), r2 = Horizon(m2, s.bh2Spin);
    float dMerge = std::fmax(5.0f * M, 1.6f * (r1 + r2));
    return std::fmax(14.0f * M, 1.3f * dMerge);
}

// Шаг орбиты. Слияния нет: сближение останавливается на MinDist.
inline bool Step(SimulationState& s, float dt) {
    if (!s.binary) return false;
    if (!s.inspiral) s.bh2DistStart = s.bh2Dist;   // откуда начинать сближение заново
    Derived d = Compute(s);
    float ts = TimeScale(s) * dt;
    s.bh2Phase = std::fmod(s.bh2Phase + d.omega * ts, 6.2831853f * 64.0f);
    if (s.inspiral) {
        float a = s.bh2Dist;
        float dadt = -64.0f / 5.0f * d.m1 * d.m2 * d.M / (a * a * a);
        s.bh2Dist = a + dadt * ts * s.gwBoost;
    }
    float dMin = MinDist(s);
    if (s.bh2Dist < dMin) { s.bh2Dist = dMin; s.inspiral = false; }
    return false;
}

// Волна в текущий момент: квадрупольная формула для круговой орбиты (h * R),
// после слияния - затухающий звон остатка.
inline void UpdateGw(SimulationState& s, float dt) {
    if (s.binary) {
        Derived d = Compute(s);
        float eta = d.m1 * d.m2 / (d.M * d.M);
        s.gwAmp = 4.0f * eta * d.M * std::pow(d.M * d.omega, 2.0f / 3.0f);
        s.gwPhase = 2.0f * s.bh2Phase;
        s.gwOmega = 2.0f * d.omega;
        return;
    }
    if (s.merged.ringAmp > 0.0f) {
        float tu = dt * TimeScale(s);
        s.merged.ringT += tu;
        s.gwOmega = s.merged.ringOmega;
        s.gwPhase = std::fmod(s.gwPhase + s.gwOmega * tu, 6.2831853f * 64.0f);
        s.gwAmp = s.merged.ringAmp * std::exp(-s.merged.ringT / s.merged.ringTau);
        if (s.gwAmp < 1e-6f) { s.gwAmp = 0.0f; s.merged.ringAmp = 0.0f; }
        return;
    }
    s.gwAmp = 0.0f;
}

} // namespace binary
