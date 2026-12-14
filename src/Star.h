#pragma once
// Звезда-донор рядом с дырой: тесная двойная, как рентгеновские двойные.
// Звезда заполняет свою полость Роша, газ уходит через точку L1 и по баллистике
// (тяготение обоих тел + сила Кориолиса во вращающейся системе) падает на край диска.
// Единицы как в шейдере: G = c = 1, масса дыры M1 = 0.5 * bhSize.
// Вращающаяся система: дыра в начале координат, звезда на оси +x, ось орбиты y.
#include "State.h"
#include <cmath>
#include <vector>

namespace star {

constexpr int kStreamPts = 32;

inline float RocheLobe(float q) {   // Эгглтон (1983), q = масса звезды / масса дыры
    float q23 = std::pow(q, 2.0f / 3.0f);
    return 0.49f * q23 / (0.6f * q23 + std::log(1.0f + std::cbrt(q)));
}

// Во сколько раз время сцены быстрее времени в единицах M (как у двойной).
inline float TimeScale(const SimulationState& s) { return 16.0f * s.starOrbitSpeed; }

struct Derived {
    float m1, m2, a, omega, xcm;
    float xL1;            // точка L1 на оси x
    float phiL1;          // потенциал Роша в L1
    float phiSurf;        // потенциал поверхности звезды
    float rPole;          // радиус звезды на полюсе
    float gSurf;          // ускорение на поверхности (для высоты короны)
    float bound;          // радиус сферы, в которую влезает звезда с короной
    float flow;           // 0..1 сколько газа течёт через L1
    float life;           // сколько звезды осталось
    float stream[kStreamPts][4];   // точки потока (вращающаяся система), w - время пути
    float streamV[kStreamPts][4];  // скорость в покоящейся системе (в осях вращающейся), w - толщина
    float streamC[4];              // сфера вокруг потока
    float hot[4];                  // горячее пятно, где поток врезается в диск (w - радиус)
    // Спираль: газ, врезавшись в край диска, наматывается на него витками до дыры.
    // Радиальная скорость - доля kappa от орбитальной, тогда путь - логарифмическая
    // спираль phi = phiE + ln(rE/r)/kappa (с поправкой на вращение системы).
    float spiral[4];               // rE, phiE (угол atan(-z, x) во вращающейся системе), kappa, сила
    float spiral2[4];              // rIn, толщина у края, 0, 0
};

struct V3 { double x, y, z; };

inline double Phi(const Derived& d, V3 p) {
    double r1 = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
    double dx = p.x - d.a, r2 = std::sqrt(dx * dx + p.y * p.y + p.z * p.z);
    double cx = p.x - d.xcm;
    return -d.m1 / r1 - d.m2 / r2 - 0.5 * d.omega * d.omega * (cx * cx + p.z * p.z);
}

// Сила вдоль оси x (для поиска L1).
inline double ForceX(const Derived& d, double x) {
    return -d.m1 / (x * x) + d.m2 / ((d.a - x) * (d.a - x)) + d.omega * d.omega * (x - d.xcm);
}

inline void Accel(const Derived& d, const V3& r, const V3& v, V3& acc) {
    double r1 = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
    double dx = r.x - d.a, r2 = std::sqrt(dx * dx + r.y * r.y + r.z * r.z);
    double k1 = d.m1 / (r1 * r1 * r1), k2 = d.m2 / (r2 * r2 * r2), w = d.omega;
    acc.x = -k1 * r.x - k2 * dx + w * w * (r.x - d.xcm) - 2.0 * w * v.z;
    acc.y = -k1 * r.y - k2 * r.y;
    acc.z = -k1 * r.z - k2 * r.z + w * w * r.z + 2.0 * w * v.x;
}

// Путь газа от L1 до края диска. Поток неподвижен во вращающейся системе,
// поэтому его достаточно посчитать один раз при смене параметров.
inline void BuildStream(Derived& d, float rEnd) {
    struct S { V3 r, v; double t; };
    std::vector<S> path;
    V3 r{d.xL1 - 0.003 * d.a, 0, 0}, v{-0.03 * d.a * d.omega, 0, 0};
    double t = 0;
    path.push_back({r, v, t});
    double rrPrev = 1e30;
    for (int i = 0; i < 400000; i++) {
        double rr = std::sqrt(r.x * r.x + r.z * r.z);
        if (rr < rEnd) break;
        // Прошёл ближайшую к дыре точку - дальше газ ударился бы о встречный поток
        // и лёг в кольцо. У лёгкой звезды он до диска вообще не долетает, и путь на
        // несколько оборотов раскладывался на 32 точки ломаными петлями через полнеба.
        if (rr > rrPrev * (1.0 + 1e-9) && t > 0.05 * 6.2831853 / d.omega) break;
        rrPrev = rr;
        double dt = 0.004 * std::fmin(std::pow(rr, 1.5) / std::sqrt(d.m1), 2.0 / d.omega);
        auto f = [&](V3 rp, V3 vp, V3& dr, V3& dv) { dr = vp; Accel(d, rp, vp, dv); };
        V3 a1r, a1v, a2r, a2v, a3r, a3v, a4r, a4v;
        f(r, v, a1r, a1v);
        f({r.x + 0.5*dt*a1r.x, r.y + 0.5*dt*a1r.y, r.z + 0.5*dt*a1r.z}, {v.x + 0.5*dt*a1v.x, v.y + 0.5*dt*a1v.y, v.z + 0.5*dt*a1v.z}, a2r, a2v);
        f({r.x + 0.5*dt*a2r.x, r.y + 0.5*dt*a2r.y, r.z + 0.5*dt*a2r.z}, {v.x + 0.5*dt*a2v.x, v.y + 0.5*dt*a2v.y, v.z + 0.5*dt*a2v.z}, a3r, a3v);
        f({r.x + dt*a3r.x, r.y + dt*a3r.y, r.z + dt*a3r.z}, {v.x + dt*a3v.x, v.y + dt*a3v.y, v.z + dt*a3v.z}, a4r, a4v);
        r.x += dt / 6 * (a1r.x + 2*a2r.x + 2*a3r.x + a4r.x); r.y += dt / 6 * (a1r.y + 2*a2r.y + 2*a3r.y + a4r.y); r.z += dt / 6 * (a1r.z + 2*a2r.z + 2*a3r.z + a4r.z);
        v.x += dt / 6 * (a1v.x + 2*a2v.x + 2*a3v.x + a4v.x); v.y += dt / 6 * (a1v.y + 2*a2v.y + 2*a3v.y + a4v.y); v.z += dt / 6 * (a1v.z + 2*a2v.z + 2*a3v.z + a4v.z);
        t += dt;
        path.push_back({r, v, t});
        if (t > 3.0 * 6.2831853 / d.omega) break;
    }
    // равномерно по длине пути
    std::vector<double> L(path.size(), 0.0);
    for (size_t i = 1; i < path.size(); i++) {
        double dx = path[i].r.x - path[i-1].r.x, dz = path[i].r.z - path[i-1].r.z;
        L[i] = L[i-1] + std::sqrt(dx * dx + dz * dz);
    }
    double total = L.back();
    size_t j = 0;
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (int k = 0; k < kStreamPts; k++) {
        double u = (double)k / (kStreamPts - 1);
        // ближе к диску точки гуще: там поток закручивается сильнее
        double target = total * (1.0 - std::pow(1.0 - u, 1.35));
        while (j + 2 < path.size() && L[j + 1] < target) j++;
        double f = (L[j + 1] > L[j]) ? (target - L[j]) / (L[j + 1] - L[j]) : 0.0;
        f = std::fmin(std::fmax(f, 0.0), 1.0);
        const S& A = path[j]; const S& B = path[(j + 1 < path.size()) ? j + 1 : path.size() - 1];
        V3 p{A.r.x + (B.r.x - A.r.x) * f, 0.0, A.r.z + (B.r.z - A.r.z) * f};
        V3 vv{A.v.x + (B.v.x - A.v.x) * f, 0.0, A.v.z + (B.v.z - A.v.z) * f};
        double tt = A.t + (B.t - A.t) * f;
        d.stream[k][0] = (float)p.x; d.stream[k][1] = 0.0f; d.stream[k][2] = (float)p.z; d.stream[k][3] = (float)tt;
        // в покоящейся системе к скорости добавляется вращение: omega x r
        d.streamV[k][0] = (float)(vv.x + d.omega * p.z);
        d.streamV[k][1] = 0.0f;
        d.streamV[k][2] = (float)(vv.z - d.omega * p.x);
        // толщина: у L1 шире (горло), дальше струя сжимается
        float w = d.rPole * (0.2f - 0.15f * (float)std::sqrt(u)) * (0.45f + 0.55f * std::sqrt(d.flow));
        // у диска струя тормозится о газ и расплывается - не втыкается палкой
        float sp = (float)((u - 0.8) / 0.2); sp = sp < 0.0f ? 0.0f : sp;
        w *= 1.0f + 2.2f * sp * sp;
        d.streamV[k][3] = w;
        float pp[3] = {(float)p.x, 0.0f, (float)p.z};
        for (int c = 0; c < 3; c++) { mn[c] = std::fmin(mn[c], pp[c] - 3 * w); mx[c] = std::fmax(mx[c], pp[c] + 3 * w); }
    }
    // Время пути для узора: у L1 газ почти стоит, и честное время там растёт так
    // быстро, что узор сжимается в частые полосы. Скорость снизу ограничиваем.
    {
        float vEnd = 0.0f;
        for (int k = 0; k < kStreamPts; k++) {
            float vx = d.streamV[k][0] - d.omega * d.stream[k][2], vz = d.streamV[k][2] + d.omega * d.stream[k][0];
            vEnd = std::fmax(vEnd, std::sqrt(vx * vx + vz * vz));
        }
        float tt = 0.0f;
        d.stream[0][3] = 0.0f;
        for (int k = 1; k < kStreamPts; k++) {
            float vx = d.streamV[k][0] - d.omega * d.stream[k][2], vz = d.streamV[k][2] + d.omega * d.stream[k][0];
            float dx = d.stream[k][0] - d.stream[k-1][0], dz = d.stream[k][2] - d.stream[k-1][2];
            tt += std::sqrt(dx * dx + dz * dz) / std::fmax(std::sqrt(vx * vx + vz * vz), 0.3f * vEnd);
            d.stream[k][3] = tt;
        }
    }
    for (int c = 0; c < 3; c++) d.streamC[c] = 0.5f * (mn[c] + mx[c]);
    d.streamC[3] = 0.5f * std::sqrt((mx[0]-mn[0])*(mx[0]-mn[0]) + (mx[1]-mn[1])*(mx[1]-mn[1]) + (mx[2]-mn[2])*(mx[2]-mn[2]));
    const float* e = d.stream[kStreamPts - 1];
    d.hot[0] = e[0]; d.hot[1] = 0.0f; d.hot[2] = e[2]; d.hot[3] = 2.2f * d.streamV[kStreamPts - 1][3] / 3.2f;   // без расплыва конца струи
}

inline void BuildSpiral(Derived& d, const SimulationState& s) {
    float rIn = std::fmax(2.2f * s.bhSize, 1.6f);
    float rE, phiE, w;
    if (d.flow > 0.0f) {
        rE = std::sqrt(d.hot[0] * d.hot[0] + d.hot[2] * d.hot[2]);
        phiE = std::atan2(-d.hot[2], d.hot[0]);
        w = 1.3f * d.streamV[kStreamPts - 1][3] / 3.2f;
    } else {
        // звезды уже нет: оставшийся газ докручивается, внешний край уходит внутрь
        rE = std::fmax(s.outerRadiusRs * 0.92f, 3.0f * s.bhSize);
        phiE = 2.5f;
        w = 0.5f * s.bhSize;
    }
    float left = s.spiralLeft;
    rE = rIn + (rE - rIn) * std::sqrt(std::fmax(left, 0.0f));
    d.spiral[0] = rE; d.spiral[1] = phiE; d.spiral[2] = 0.14f; d.spiral[3] = left;
    d.spiral2[0] = rIn; d.spiral2[1] = w; d.spiral2[2] = 0.0f; d.spiral2[3] = 0.0f;
}

inline Derived Compute(const SimulationState& s, bool withStream = true) {
    Derived d{};
    d.life = s.starLife;
    d.m1 = 0.5f * s.bhSize;
    d.m2 = d.m1 * s.starQ * std::fmax(s.starLife, 0.002f);
    d.a = s.starDist;
    float M = d.m1 + d.m2;
    d.omega = std::sqrt(M / (d.a * d.a * d.a));
    d.xcm = d.a * d.m2 / M;
    // L1: между дырой и звездой, где сила вдоль оси равна нулю
    double lo = 0.05 * d.a, hi = 0.999 * d.a;
    for (int i = 0; i < 80; i++) {
        double mid = 0.5 * (lo + hi);
        if (ForceX(d, mid) < 0) lo = mid; else hi = mid;
    }
    d.xL1 = (float)(0.5 * (lo + hi));
    d.phiL1 = (float)Phi(d, {d.xL1, 0, 0});
    // радиус на полюсе у звезды, целиком заполнившей полость
    double plo = 1e-4 * d.a, phi_ = d.a;
    for (int i = 0; i < 80; i++) {
        double mid = 0.5 * (plo + phi_);
        if (Phi(d, {d.a, mid, 0}) < d.phiL1) plo = mid; else phi_ = mid;
    }
    float rPoleCrit = (float)(0.5 * (plo + phi_));
    float fill = std::fmin(std::fmax(s.starFill, 0.3f), 1.0f);
    // Пока звезда теряет массу, она заполняет полость, а полость сжимается вместе
    // с массой (R_L ~ q^1/3). Только самый остаток в конце тихо растворяется.
    float melt = s.starLife < 0.03f ? std::sqrt(s.starLife / 0.03f) : 1.0f;
    // ровно на пределе у поверхности острый конус в L1; чуть ниже - скруглённый нос,
    // а газ всё равно уходит (поток считаем по starFill)
    d.rPole = rPoleCrit * std::fmin(fill, 0.982f) * melt;
    double ps = Phi(d, {d.a, std::fmax(d.rPole, 1e-3f), 0});
    d.phiSurf = (float)std::fmin(ps, (double)d.phiL1 - 1e-7);
    d.gSurf = d.m2 / std::fmax(d.rPole * d.rPole, 1e-6f);
    float back = d.a - d.xL1;   // от центра звезды до L1 - самая длинная сторона
    d.bound = std::fmax(back, d.rPole * 1.25f) * 1.08f + 0.35f * d.rPole;
    // газ течёт, когда звезда почти заполнила полость; в конце поток тоньше
    d.flow = std::fmin(std::fmax((s.starFill - 0.96f) / 0.04f, 0.0f), 1.0f) * std::fmin(1.0f, s.starLife / 0.03f);
    if (withStream && d.flow > 0.0f) BuildStream(d, std::fmax(s.outerRadiusRs * 0.92f, 3.0f * s.bhSize));
    if (withStream) BuildSpiral(d, s);
    return d;
}

// Поворот: звезда стоит на угле phase, точка покоящейся системы = Ry(phase) * точка вращающейся.
inline void Step(SimulationState& s, float dt) {
    if (!s.starOn) { s.spiralLeft = 0.0f; s.feed = 0.0f; return; }
    {
        // спираль набирается за несколько секунд после начала перетекания и
        // докручивается ~25 с после того, как звезда кончилась
        Derived d0 = Compute(s, false);
        float target = d0.flow;
        float k = target > s.spiralLeft ? 0.35f : 0.04f;
        s.spiralLeft += (target - s.spiralLeft) * std::fmin(1.0f, k * dt);
        if (s.starConsume || s.starLife < 1.0f)
            s.feed = std::fmin(1.0f, s.feed + dt * 0.02f * s.spiralLeft * std::fmax(s.starConsumeSpeed, 0.3f));
        if (s.starLife <= 0.0f) s.feed = std::fmax(0.0f, s.feed - dt * 0.004f);
    }
    Derived d = Compute(s, false);
    float ts = TimeScale(s) * dt;
    s.starPhase = std::fmod(s.starPhase + d.omega * ts, 6.2831853f * 64.0f);
    s.starTime = std::fmod(s.starTime + ts, 20000.0f);
    if (s.starConsume && s.starLife > 0.0f) {
        // поглощение: звезда теряет вещество через L1, орбита сжимается, остаток тает
        if (s.starFill < 1.0f) s.starFill = std::fmin(1.0f, s.starFill + 0.05f * dt);
        float rate = 0.006f * s.starConsumeSpeed * (1.0f + 2.0f * (1.0f - s.starLife));
        s.starLife = std::fmax(0.0f, s.starLife - rate * dt);
        float aEnd = std::fmax(1.5f * s.outerRadiusRs, 12.0f * s.bhSize);
        // в статичном поедании орбита стоит, звезда только худеет (полость Роша ~ m^(1/3))
        if (!s.starStatic) s.starDist = aEnd + (s.starDist0 - aEnd) * std::pow(s.starLife, 0.7f);
    } else if (!s.starConsume) {
        s.starDist0 = s.starDist;
    }
}

} // namespace star
