#pragma once
// Гравитационные волны от тел сцены. Двойная главной дыры считается в Binary.h; здесь -
// самая «громкая» пара среди тел (две дыры, дыра и нейтронная звезда...). Квадрупольная
// формула для круговой орбиты:
//   h R = 4 eta M (M omega)^(2/3),  частота волны 2 omega,  фаза 2 * угол орбиты.
// После слияния двух дыр - звон основной моды l = m = 2 (Berti 2006):
//   M omega ~ 0.53, затухание tau ~ 12 M (для итогового спина ~0.7).
#include <cmath>
#include "State.h"
#include "Bodies.h"

// Насколько поднять волну на листе: настоящая h ~ 1e-21, на глаз её усиливаем
// (вместе с «усилением для глаза» из панели).
static const float kGwSheetGain = 40.0f;

namespace gw {

// Базис в плоскости орбиты: e1, e2 = n x e1 (правая тройка с осью n).
inline void Basis(const float n[3], float e1[3], float e2[3]) {
    float t[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(n[2]) > 0.9f) { t[0] = 1.0f; t[2] = 0.0f; }
    float d = t[0] * n[0] + t[1] * n[1] + t[2] * n[2];
    for (int k = 0; k < 3; k++) e1[k] = t[k] - d * n[k];
    float l = std::sqrt(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]) + 1e-20f;
    for (int k = 0; k < 3; k++) e1[k] /= l;
    e2[0] = n[1] * e1[2] - n[2] * e1[1];
    e2[1] = n[2] * e1[0] - n[0] * e1[2];
    e2[2] = n[0] * e1[1] - n[1] * e1[0];
}

// История волны у источника: волна идёт со скоростью света, поэтому на расстоянии R
// видно то, что пара излучала R единиц времени назад (G = c = 1). Отсчёт k - k * kDt
// назад. Так видно и «чирп» (волны всё короче к центру), и всплеск слияния,
// который кольцом бежит наружу.
static const int kHist = 256;
static const float kDt = 1.0f;
struct Hist {
    float A[kHist] = {}, P[kHist] = {};   // 0 - сейчас
    double acc = 0.0, lastRaw = 0.0, Pcur = 0.0;
    float lastA = 0.0f; double lastP = 0.0;
    bool has = false;
};
inline Hist& H() { static Hist h; return h; }

inline void Push(Hist& h, float A, double P, double dtSim) {
    h.acc += dtSim;
    int n = (int)std::floor(h.acc / kDt);
    if (n <= 0) { h.A[0] = A; h.P[0] = (float)P; return; }
    if (n > kHist) n = kHist;
    double tot = h.acc;
    for (int j = 1; j <= n; j++) {
        double f = j * kDt / tot;
        for (int k = kHist - 1; k > 0; k--) { h.A[k] = h.A[k - 1]; h.P[k] = h.P[k - 1]; }
        h.A[0] = (float)(h.lastA + (A - h.lastA) * f);
        h.P[0] = (float)(h.lastP + (P - h.lastP) * f);
    }
    h.acc -= n * kDt;
    if (h.acc > kDt) h.acc = 0.0;
    h.lastA = A; h.lastP = P;
    h.A[0] = A; h.P[0] = (float)P;
    // фаза растёт без конца - сдвигаем всю историю на целые обороты
    if (std::fabs(h.P[0]) > 2e3f) {
        float sh = 6.2831853f * std::floor(h.P[0] / 6.2831853f);
        for (int k = 0; k < kHist; k++) h.P[k] -= sh;
        h.lastP -= sh; h.Pcur -= sh;
    }
}

// Отсчёт истории на расстоянии R (с интерполяцией).
inline void Sample(const Hist& h, float R, float& A, float& P) {
    float u = std::fmax(R / kDt, 0.0f);
    int k = (int)u;
    if (k >= kHist - 1) { A = h.A[kHist - 1]; P = h.P[kHist - 1]; return; }
    float f = u - k;
    A = h.A[k] + (h.A[k + 1] - h.A[k]) * f;
    P = h.P[k] + (h.P[k + 1] - h.P[k]) * f;
}

inline bool Compact(const Body& b) { return b.type == bodies::Hole || b.type == bodies::Pulsar || b.type == bodies::Magnetar || b.type == bodies::WhiteDwarf; }

// dtSim - сколько времени симуляции прошло за кадр (для звона после слияния).
inline void Update(SimulationState& s, double dtSim) {
    const std::vector<Body>& bs = s.bodies;
    double best = 0.0;
    int bi = -1, bj = -1;
    for (int i = 0; i < (int)bs.size(); i++)
        for (int j = i + 1; j < (int)bs.size(); j++) {
            if (!Compact(bs[i]) && !Compact(bs[j])) continue;
            double M = (double)bs[i].mass + bs[j].mass;
            double x[3], v[3];
            for (int k = 0; k < 3; k++) { x[k] = bs[i].pos[k] - bs[j].pos[k]; v[k] = bs[i].vel[k] - bs[j].vel[k]; }
            double r = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
            double v2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            if (r <= 0.0 || 0.5 * v2 - M / r >= 0.0) continue;   // не связаны - не пара
            double om = std::sqrt(M / (r * r * r));
            double eta = (double)bs[i].mass * bs[j].mass / (M * M);
            double A = 4.0 * eta * M * std::pow(M * om, 2.0 / 3.0);
            if (A > best) { best = A; bi = i; bj = j; }
        }
    if (bi >= 0) {
        const Body& a = bs[bi]; const Body& b = bs[bj];
        double M = (double)a.mass + b.mass;
        double x[3], v[3];
        for (int k = 0; k < 3; k++) {
            x[k] = a.pos[k] - b.pos[k]; v[k] = a.vel[k] - b.vel[k];
            s.gw2Pos[k] = (float)((a.pos[k] * a.mass + b.pos[k] * b.mass) / M);
        }
        double L[3] = {x[1] * v[2] - x[2] * v[1], x[2] * v[0] - x[0] * v[2], x[0] * v[1] - x[1] * v[0]};
        double Ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        double r2 = x[0] * x[0] + x[1] * x[1] + x[2] * x[2];
        if (Ll > 0.0) for (int k = 0; k < 3; k++) s.gw2Axis[k] = (float)(L[k] / Ll);
        float e1[3], e2[3];
        Basis(s.gw2Axis, e1, e2);
        double ph = std::atan2(x[0] * e2[0] + x[1] * e2[1] + x[2] * e2[2], x[0] * e1[0] + x[1] * e1[1] + x[2] * e1[2]);
        s.gw2Phase = (float)(2.0 * ph);
        // непрерывная фаза для истории
        Hist& hh = H();
        double raw = 2.0 * ph;
        if (!hh.has) { hh.Pcur = raw; hh.lastP = raw; hh.has = true; }
        else { double d = raw - hh.lastRaw; d -= 6.283185307 * std::floor(d / 6.283185307 + 0.5); hh.Pcur += d; }
        hh.lastRaw = raw;
        s.gw2Omega = (float)(2.0 * Ll / std::fmax(r2, 1e-30));
        s.gw2Amp = (float)best;
        s.gw2M = (float)M;
        s.gwMergeFlash = 0.0f;
        if (dtSim > 0.0) Push(hh, (float)best, hh.Pcur, dtSim);
        return;
    }
    if (s.gwMergeFlash > 0.0f && s.gw2M > 0.0f) {
        // звон новой дыры: та же ось и центр, частота основной моды, амплитуда гаснет
        float Mf = s.gw2M * 0.95f;
        s.gw2Omega = 0.53f / Mf;
        s.gw2Phase = std::fmod(s.gw2Phase + s.gw2Omega * (float)dtSim, 6.2831853f * 64.0f);
        s.gw2Amp *= (float)std::exp(-dtSim / (11.7 * Mf));
        if (s.gw2Amp < 1e-7f) { s.gw2Amp = 0.0f; s.gwMergeFlash = 0.0f; }
        Hist& hh = H();
        hh.Pcur += s.gw2Omega * dtSim;
        if (dtSim > 0.0) Push(hh, s.gw2Amp, hh.Pcur, dtSim);
        return;
    }
    s.gw2Amp = 0.0f;
    // источника нет, но уже излучённое ещё летит: дописываем нули
    Hist& hh = H();
    if (dtSim > 0.0 && hh.has) Push(hh, 0.0f, hh.Pcur, dtSim);
}

// Есть ли волна хоть где-то в истории (её надо рисовать, даже когда пары уже нет).
inline bool Active() {
    const Hist& h = H();
    if (!h.has) return false;
    for (int k = 0; k < kHist; k++) if (h.A[k] > 1e-7f) return true;
    return false;
}

// h+ в точке (x, y, z) сцены - для листа кривизны: на сколько волна приподнимает лист.
// Запаздывание: волна идёт от источника со скоростью света, поэтому узор - спираль.
inline float SheetWave(const SimulationState& s, float x, float y, float z) {
    float h = 0.0f;
    auto one = [&](const float c[3], const float n[3], float A, float ph0, float om, float M) {
        if (A <= 0.0f) return;
        float d[3] = {x - c[0], y - c[1], z - c[2]};
        float R = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float e1[3], e2[3];
        Basis(n, e1, e2);
        float ci = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / std::fmax(R, 1e-6f);
        float phi = std::atan2(d[0] * e2[0] + d[1] * e2[1] + d[2] * e2[2], d[0] * e1[0] + d[1] * e1[1] + d[2] * e1[2]);
        float ph = ph0 - om * R - 2.0f * phi;
        // ближе пары волн ещё нет (там ближняя зона) - плавно гасим
        float near_ = 1.0f - std::exp(-R * om);
        h += A * s.gwVisBoost * 0.5f * (1.0f + ci * ci) * std::cos(ph) / std::fmax(R, 4.0f * M) * near_;
    };
    if (s.gwAmp > 0.0f) {
        // двойная главной дыры: центр масс в начале, орбита по часовой сверху (ось -y);
        // угол орбиты - в том же базисе, что и у тел
        float c[3] = {0, 0, 0}, n[3] = {0, -1, 0};
        float ph0 = s.binary ? 2.0f * std::atan2(-std::cos(s.bh2Phase), -std::sin(s.bh2Phase)) : s.gwPhase;
        one(c, n, s.gwAmp, ph0, s.gwOmega, 0.5f * s.bhSize);
    }
    if (Active()) {
        // пара тел: амплитуда и фаза - из истории, с запаздыванием на R
        float d[3] = {x - s.gw2Pos[0], y - s.gw2Pos[1], z - s.gw2Pos[2]};
        float R = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float A, P; Sample(H(), R, A, P);
        float e1[3], e2[3]; Basis(s.gw2Axis, e1, e2);
        const float* n = s.gw2Axis;
        float ci = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / std::fmax(R, 1e-6f);
        float phi = std::atan2(d[0] * e2[0] + d[1] * e2[1] + d[2] * e2[2], d[0] * e1[0] + d[1] * e1[1] + d[2] * e1[2]);
        float M = std::fmax(s.gw2M, 1e-6f);
        h += A * s.gwVisBoost * 0.5f * (1.0f + ci * ci) * std::cos(P - 2.0f * phi) / std::fmax(R, 12.0f * M) * (1.0f - std::exp(-R / (6.0f * M)));
    }
    return s.gwShow ? h * s.gwSheet * kGwSheetGain : 0.0f;
}

} // namespace gw
