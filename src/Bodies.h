#pragma once
// Тела сцены: звёзды, белые карлики, пульсары, магнетары, планеты.
// Тянут друг друга и дыру по Ньютону (как в gravity_sim), у дыр - потенциал
// Пачинского-Виты, чтобы орбиты у дыры прецессировали и тело могло упасть.
// Каждое тело ещё и гнёт свет: в трассировке у него своя добавка
// Шварцшильда к метрике (как у второй дыры в двойной). У обычных звёзд и планет
// она ничтожна (Солнце отклоняет луч на 1.75"), её шейдер пропускает.
//
// Реальный масштаб (Солнечная система, своя система): G = c = 1, 1 единица = 1000 км,
// масса - GM/c^2 в тех же единицах, единица времени - 1000 км / c = 3.3356 мс.
#include "State.h"
#include "Binary.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>

namespace bodies {

enum Type { Star = 0, WhiteDwarf = 1, Pulsar = 2, Magnetar = 3, Planet = 4, TypeCount = 5 };
static const int kMax = 24;

// Виды планет: 0-9 - настоящие тела (карты Solar System Scope), дальше - процедурные.
enum Look {
    LMoon = 0, LMars = 1, LEarth = 2, LJupiter = 3, LSaturn = 4, LNeptune = 5, LUranus = 6, LVenus = 7,
    LMercury = 8, LPluto = 9,
    PRock = 10, PDesert = 11, PTerra = 12, PIce = 13, PLava = 14, PGas = 15, PIceGiant = 16,
    // спутники (рисуются в шейдере по снимкам «Вояджеров», «Галилео», «Кассини», «Новых горизонтов»)
    LIo = 17, LEuropa = 18, LGanymede = 19, LCallisto = 20, LTitan = 21, LEnceladus = 22, LTriton = 23,
    LCharon = 24, LIcyMoon = 25,
    kLooks = 26
};

// единицы реального масштаба
static const double kUnitKm = 1000.0;
static const double kAU = 149597.8707;            // а.е. в единицах
static const double kMsun = 1.47662e-3;           // GM/c^2 Солнца
static const double kMearth = 4.43502e-9;         // Земли
static const double kMjup = 1.41027e-6;           // Юпитера
static const double kSecond = 299.792458;         // секунда в единицах времени
static const double kRsun = 695.7, kRearth = 6.371, kRjup = 69.911;

inline const char* TypeName(int t) {
    switch (t) {
        case Star: return u8"Звезда";
        case WhiteDwarf: return u8"Белый карлик";
        case Pulsar: return u8"Пульсар";
        case Magnetar: return u8"Магнетар";
        default: return u8"Планета";
    }
}

inline const char* LookName(int l) {
    static const char* n[kLooks] = {u8"Луна", u8"Марс", u8"Земля", u8"Юпитер", u8"Сатурн", u8"Нептун", u8"Уран", u8"Венера",
                                    u8"Меркурий", u8"Плутон",
                                    u8"каменная без воздуха", u8"пустынная", u8"с океанами и жизнью", u8"ледяная", u8"лавовая",
                                    u8"газовый гигант", u8"ледяной гигант",
                                    u8"Ио", u8"Европа", u8"Ганимед", u8"Каллисто", u8"Титан", u8"Энцелад", u8"Тритон",
                                    u8"Харон", u8"ледяной спутник"};
    return (l >= 0 && l < kLooks) ? n[l] : "";
}

// Сколько единиц времени симуляции проходит за секунду на экране.
inline double TimeScale(const SimulationState& s) {
    return s.realUnits ? s.timeWarp * kSecond : 16.0 * s.bodiesSpeed;
}

// Тело с настройками по умолчанию для своего типа.
inline Body Make(int type) {
    Body b;
    b.type = type;
    switch (type) {
        case Star:
            b.mass = 0.06f; b.radius = 2.6f; b.temp = 5800.0f; b.corona = 0.5f; b.period = 40.0f; break;
        case WhiteDwarf:
            b.mass = 0.04f; b.radius = 0.6f; b.temp = 24000.0f; b.corona = 0.35f; b.period = 8.0f; break;
        case Pulsar:
            // компактность как у настоящей нейтронной звезды: R ~ 3 Rs своей массы
            b.mass = 0.08f; b.radius = 0.5f; b.temp = 1.0e6f; b.period = 1.6f; b.magTilt = 45.0f;
            b.beamLen = 34.0f; b.beamWidth = 1.0f; b.magneto = 0.5f; b.nebula = 0.6f; break;
        case Magnetar:
            b.mass = 0.08f; b.radius = 0.5f; b.temp = 3.0e6f; b.period = 5.0f; b.magTilt = 20.0f;
            b.beamLen = 16.0f; b.beamWidth = 1.4f; b.magneto = 1.0f; b.nebula = 0.0f; break;
        default:
            b.mass = 0.002f; b.radius = 1.1f; b.temp = 0.0f; b.period = 600.0f; b.corona = 0.0f; b.look = LEarth; b.axisTilt = 23.0f; break;
    }
    std::snprintf(b.name, sizeof(b.name), "%s", TypeName(type));
    return b;
}

// Сколько света даёт звезда с единицы поверхности (так же, как StarSurface в шейдере).
inline float StarRadiance(const Body& b) {
    float t = b.temp / 5800.0f;
    t = t < 0.4f ? 0.4f : (t > 5.0f ? 5.0f : t);
    return std::pow(t, 0.35f) * 0.85f * b.bright;
}
inline bool Emits(const Body& b) { return b.type == Star || b.type == WhiteDwarf; }

// Есть ли у планеты кольца.
inline bool HasRings(const Body& b) {
    return b.type == Planet && (b.look == LSaturn || ((b.look == PGas || b.look == PIceGiant) && b.seed % 3 == 0));
}

// Притягивающие центры, кроме самих тел: дыры.
struct Attractor { double p[3], v[3], m; bool hole; };
inline int Holes(const SimulationState& s, Attractor* out) {
    int n = 0;
    if (!s.bhOn) return 0;
    binary::Derived bd = binary::Compute(s);
    Attractor a{};
    a.m = bd.m1; a.hole = true;
    if (s.binary) for (int i = 0; i < 3; i++) a.p[i] = bd.r1[i];
    out[n++] = a;
    if (s.binary) {
        Attractor b{};
        b.m = bd.m2; b.hole = true;
        for (int i = 0; i < 3; i++) { b.p[i] = bd.r2[i]; b.v[i] = bd.v2[i]; }
        out[n++] = b;
    }
    return n;
}

// Кто сильнее всех тянет в этой точке: индекс тела (-1 - дыра, -2 - никто).
inline int Dominant(const SimulationState& s, const double p[3], int skip, double ap[3], double av[3], double& am, bool& hole) {
    Attractor hs[2]; int nh = Holes(s, hs);
    double best = -1.0; int who = -2;
    auto consider = [&](const double* q, const double* qv, double m, bool h, int idx) {
        double d2 = 0; for (int i = 0; i < 3; i++) d2 += (p[i] - q[i]) * (p[i] - q[i]);
        double pull = m / std::fmax(d2, 1e-8);
        if (pull > best) { best = pull; am = m; hole = h; who = idx; for (int i = 0; i < 3; i++) { ap[i] = q[i]; av[i] = qv ? qv[i] : 0.0; } }
    };
    for (int i = 0; i < nh; i++) consider(hs[i].p, hs[i].v, hs[i].m, true, -1);
    for (int i = 0; i < (int)s.bodies.size(); i++) if (i != skip) consider(s.bodies[i].pos, s.bodies[i].vel, s.bodies[i].mass, false, i);
    return who;
}

// Вокруг кого тело обращается: самое близкое более тяжёлое тело, в чьей сфере Хилла
// оно сидит (Луна - вокруг Земли, хотя Солнце тянет её сильнее), иначе самая
// тяжёлая звезда. -1 - ни вокруг кого.
inline int OrbitParent(const SimulationState& s, int i) {
    const std::vector<Body>& bs = s.bodies;
    int star = -1;
    for (int j = 0; j < (int)bs.size(); j++) if (star < 0 || bs[j].mass > bs[star].mass) star = j;
    if (star < 0 || star == i) return -1;
    int best = star; double bestD = 1e300;
    for (int j = 0; j < (int)bs.size(); j++) {
        if (j == i || j == star || bs[j].mass <= bs[i].mass) continue;
        double dj = 0, dij = 0;
        for (int k = 0; k < 3; k++) { dj += (bs[j].pos[k] - bs[star].pos[k]) * (bs[j].pos[k] - bs[star].pos[k]); dij += (bs[i].pos[k] - bs[j].pos[k]) * (bs[i].pos[k] - bs[j].pos[k]); }
        double hill = std::sqrt(dj) * std::cbrt((double)bs[j].mass / (3.0 * bs[star].mass));
        dij = std::sqrt(dij);
        if (dij < hill && dij < bestD) { bestD = dij; best = j; }
    }
    return best;
}

// Оскулирующий эллипс: нормаль плоскости, вектор эксцентриситета, большая полуось.
// false - орбиты нет (гипербола, падение).
inline bool Osculating(const SimulationState& s, int i, int p, double n[3], double ev[3], double& a) {
    const Body& b = s.bodies[i]; const Body& P = s.bodies[p];
    double r[3], v[3];
    for (int k = 0; k < 3; k++) { r[k] = b.pos[k] - P.pos[k]; v[k] = b.vel[k] - P.vel[k]; }
    double mu = (double)P.mass + b.mass;
    double rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    double v2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    double h[3] = {r[1] * v[2] - r[2] * v[1], r[2] * v[0] - r[0] * v[2], r[0] * v[1] - r[1] * v[0]};
    double hl = std::sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
    double en = 0.5 * v2 - mu / rl;
    if (hl <= 0.0 || en >= 0.0) return false;
    a = -mu / (2.0 * en);
    double vxh[3] = {v[1] * h[2] - v[2] * h[1], v[2] * h[0] - v[0] * h[2], v[0] * h[1] - v[1] * h[0]};
    for (int k = 0; k < 3; k++) { n[k] = h[k] / hl; ev[k] = vxh[k] / mu - r[k] / rl; }
    return true;
}

// Скорость круговой орбиты вокруг того, кто сильнее всех тянет в этой точке.
inline void CircularVelocity(const SimulationState& s, const double p[3], int skip, double v[3]) {
    double ap[3], av[3], am = 0; bool hole = false;
    if (Dominant(s, p, skip, ap, av, am, hole) == -2) { v[0] = v[1] = v[2] = 0.0; return; }
    double d[3] = {p[0] - ap[0], p[1] - ap[1], p[2] - ap[2]};
    double r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    double rho = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    // вдоль орбиты против часовой сверху - как крутится диск (v = Omega (z, -x))
    double t[3] = {d[2] / std::fmax(rho, 1e-9), 0.0, -d[0] / std::fmax(rho, 1e-9)};
    if (rho < 1e-6 * r) { t[0] = 1; t[2] = 0; }
    double sp = hole ? std::sqrt(am * r) / std::fmax(r - 2.0 * am, 0.1 * r) : std::sqrt(am / std::fmax(r, 1e-9));
    for (int i = 0; i < 3; i++) v[i] = av[i] + sp * t[i];
}

inline void PushTrail(Body& b) {
    for (int i = 0; i < 3; i++) b.trail[b.trailHead][i] = (float)b.pos[i];
    b.trailHead = (b.trailHead + 1) % Body::kTrail;
    if (b.trailN < Body::kTrail) b.trailN++;
}

inline void Accel(const Attractor* hs, int nh, const std::vector<Body>& bs, int i, const double p[3], double a[3]) {
    a[0] = a[1] = a[2] = 0.0;
    for (int k = 0; k < nh; k++) {
        double d[3] = {hs[k].p[0] - p[0], hs[k].p[1] - p[1], hs[k].p[2] - p[2]};
        double r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-9;
        double rs = 2.0 * hs[k].m;
        double g = hs[k].m / ((r - rs) * (r - rs) + 1e-4);   // Пачинский-Вита
        for (int j = 0; j < 3; j++) a[j] += g * d[j] / r;
    }
    for (int k = 0; k < (int)bs.size(); k++) {
        if (k == i) continue;
        double d[3] = {bs[k].pos[0] - p[0], bs[k].pos[1] - p[1], bs[k].pos[2] - p[2]};
        double r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        double soft = 0.25 * (bs[k].radius + bs[i].radius);
        r2 += soft * soft;
        double g = bs[k].mass / (r2 * std::sqrt(r2));
        for (int j = 0; j < 3; j++) a[j] += g * d[j];
    }
}

// Сдвиг начала координат: все тела, следы и камера разом. Картинка не меняется,
// зато у камеры числа остаются маленькими и точными (в Солнечной системе до 4.5e6).
inline void Rebase(SimulationState& s, const double sh[3]) {
    for (Body& b : s.bodies) {
        for (int j = 0; j < 3; j++) b.pos[j] -= sh[j];
        for (int k = 0; k < Body::kTrail; k++) for (int j = 0; j < 3; j++) b.trail[k][j] -= (float)sh[j];
    }
    for (int j = 0; j < 3; j++) {
        s.camPos[j] -= (float)sh[j];
        s.overridePos[j] -= (float)sh[j];
        s.originShift[j] += sh[j];
    }
}

// Равновесная температура планеты от самой яркой звезды (альбедо 0.3).
inline float Teq(const SimulationState& s, const double p[3], int skip) {
    double best = 0.0; float t = 0.0f;
    for (int j = 0; j < (int)s.bodies.size(); j++) {
        const Body& st = s.bodies[j];
        if (j == skip || !Emits(st)) continue;
        double d = std::sqrt((p[0] - st.pos[0]) * (p[0] - st.pos[0]) + (p[1] - st.pos[1]) * (p[1] - st.pos[1]) + (p[2] - st.pos[2]) * (p[2] - st.pos[2]));
        double L = (double)st.radius * st.radius * std::pow((double)st.temp, 4.0);
        double e = L / (d * d + 1e-9);
        if (e > best) { best = e; t = (float)(st.temp * std::sqrt(st.radius / (2.0 * std::fmax(d, (double)st.radius))) * 0.915); }
    }
    return t;
}

// Шаг: Верле с подшагами по самому быстрому телу. Возвращает число съеденных дырой.
inline int Step(SimulationState& s, float dt) {
    std::vector<Body>& bs = s.bodies;
    int eaten = 0;
    bool run = !s.bodiesPause;
    double simDt = run ? dt * TimeScale(s) : 0.0;
    if (s.realUnits && run) s.jd += dt * s.timeWarp / 86400.0;
    for (Body& b : bs) {
        // пульсары крутятся в настоящем времени экрана, остальные - со временем симуляции
        double per = std::fabs(b.period) < 1e-4 ? 1e-4 : (double)b.period;
        double turn;
        if (b.type == Pulsar || b.type == Magnetar) per *= std::fmax(s.pulsarSlow, 1.0f);
        if (b.type == Pulsar || b.type == Magnetar || !s.realUnits) turn = dt / std::copysign(std::fmax(std::fabs(per), 0.02), per);
        else turn = run ? dt * s.timeWarp / per : 0.0;
        double ph = std::fmod(b.rotPhase + 6.283185307 * std::fmod(turn, 1.0), 6.283185307);
        b.rotPhase = (float)(ph < 0.0 ? ph + 6.283185307 : ph);
        b.age += dt;
    }
    for (int i = 0; i < (int)bs.size(); i++) if (bs[i].type == Planet) bs[i].teq = Teq(s, bs[i].pos, i);
    if (bs.empty() || !run) return 0;
    Attractor hs[2]; int nh = Holes(s, hs);
    double tu = simDt;
    // самое короткое характерное время: r^1.5 / sqrt(M) по всем парам
    double tdyn = 1e30;
    for (int i = 0; i < (int)bs.size(); i++) {
        for (int k = 0; k < nh; k++) {
            double d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - hs[k].p[j]) * (bs[i].pos[j] - hs[k].p[j]);
            double r = std::sqrt(d2);
            tdyn = std::fmin(tdyn, std::sqrt(r * r * r / hs[k].m));
        }
        for (int k = i + 1; k < (int)bs.size(); k++) {
            double d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - bs[k].pos[j]) * (bs[i].pos[j] - bs[k].pos[j]);
            double r = std::sqrt(d2) + 0.25 * (bs[i].radius + bs[k].radius);
            tdyn = std::fmin(tdyn, std::sqrt(r * r * r / ((double)bs[i].mass + bs[k].mass)));
        }
    }
    int nmax = s.realUnits ? 3000 : 600;
    int n = (int)std::ceil(tu / std::fmax(0.02 * tdyn, 1e-6));
    n = n < 1 ? 1 : (n > nmax ? nmax : n);
    double h = tu / n;
    // камера летит вместе с телом: после шага сдвигаем мир так, чтобы оно осталось на месте
    int fb = (!s.bhOn && s.followBody >= 0 && s.followBody < (int)bs.size()) ? s.followBody : -1;
    double fb0[3] = {0, 0, 0};
    if (fb >= 0) for (int j = 0; j < 3; j++) fb0[j] = bs[fb].pos[j];
    std::vector<double> acc(bs.size() * 3);
    for (int i = 0; i < (int)bs.size(); i++) Accel(hs, nh, bs, i, bs[i].pos, &acc[i * 3]);
    for (int it = 0; it < n; it++) {
        for (int i = 0; i < (int)bs.size(); i++)
            for (int j = 0; j < 3; j++) { bs[i].vel[j] += 0.5 * h * acc[i * 3 + j]; bs[i].pos[j] += h * bs[i].vel[j]; }
        // дыра двигается по своей орбите - берём её положение на этом подшаге
        nh = Holes(s, hs);
        for (int i = 0; i < (int)bs.size(); i++) Accel(hs, nh, bs, i, bs[i].pos, &acc[i * 3]);
        for (int i = 0; i < (int)bs.size(); i++)
            for (int j = 0; j < 3; j++) bs[i].vel[j] += 0.5 * h * acc[i * 3 + j];
    }
    if (fb >= 0) {
        double d[3] = {bs[fb].pos[0] - fb0[0], bs[fb].pos[1] - fb0[1], bs[fb].pos[2] - fb0[2]};
        for (Body& b : bs) {
            for (int j = 0; j < 3; j++) b.pos[j] -= d[j];
            for (int k = 0; k < Body::kTrail; k++) for (int j = 0; j < 3; j++) b.trail[k][j] -= (float)d[j];
        }
    }
    // упало в дыру - исчезает; столкнулись - сливаются (тип у тяжёлого)
    for (int i = (int)bs.size() - 1; i >= 0; i--) {
        bool gone = false;
        for (int k = 0; k < nh && !gone; k++) {
            double d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - hs[k].p[j]) * (bs[i].pos[j] - hs[k].p[j]);
            if (std::sqrt(d2) < 2.4 * hs[k].m + 0.3 * bs[i].radius) gone = true;
        }
        if (gone) { bs.erase(bs.begin() + i); eaten++; continue; }
    }
    for (int i = 0; i < (int)bs.size(); i++)
        for (int k = (int)bs.size() - 1; k > i; k--) {
            double d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - bs[k].pos[j]) * (bs[i].pos[j] - bs[k].pos[j]);
            if (std::sqrt(d2) > 0.8 * (bs[i].radius + bs[k].radius)) continue;
            Body& a = bs[i]; Body& b = bs[k];
            double M = (double)a.mass + b.mass;
            Body keep = a.mass >= b.mass ? a : b;
            for (int j = 0; j < 3; j++) {
                keep.pos[j] = (a.pos[j] * a.mass + b.pos[j] * b.mass) / M;
                keep.vel[j] = (a.vel[j] * a.mass + b.vel[j] * b.mass) / M;
            }
            keep.radius = std::cbrt(a.radius * a.radius * a.radius + (keep.type == Planet || keep.type == Star ? b.radius * b.radius * b.radius : 0.0f));
            keep.mass = (float)M;
            bs[i] = keep;
            bs.erase(bs.begin() + k);
            if (s.followBody == k) s.followBody = i;
            else if (s.followBody > k) s.followBody--;
        }
    if (s.bodySel >= (int)bs.size()) s.bodySel = (int)bs.size() - 1;
    if (s.followBody >= (int)bs.size()) s.followBody = -1;
    for (Body& b : bs) {
        b.trailTimer += dt;
        if (b.trailTimer > 0.08f) { b.trailTimer = 0.0f; PushTrail(b); }
    }
    return eaten;
}

// Ось вращения и магнитная ось (для пульсара) в осях сцены.
inline void Axes(const Body& b, float spin[3], float mag[3]) {
    float t = b.axisTilt * 0.01745329f, y = b.axisYaw * 0.01745329f;
    spin[0] = std::sin(t) * std::cos(y); spin[1] = std::cos(t); spin[2] = std::sin(t) * std::sin(y);
    // два перпендикуляра к оси
    float ref[3] = {std::fabs(spin[1]) < 0.9f ? 0.0f : 1.0f, std::fabs(spin[1]) < 0.9f ? 1.0f : 0.0f, 0.0f};
    float e1[3] = {spin[1] * ref[2] - spin[2] * ref[1], spin[2] * ref[0] - spin[0] * ref[2], spin[0] * ref[1] - spin[1] * ref[0]};
    float l = std::sqrt(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
    for (float& c : e1) c /= l;
    float e2[3] = {spin[1] * e1[2] - spin[2] * e1[1], spin[2] * e1[0] - spin[0] * e1[2], spin[0] * e1[1] - spin[1] * e1[0]};
    float a = b.magTilt * 0.01745329f, ph = b.rotPhase;
    for (int i = 0; i < 3; i++)
        mag[i] = std::cos(a) * spin[i] + std::sin(a) * (std::cos(ph) * e1[i] + std::sin(ph) * e2[i]);
}

// Нулевой меридиан при rotPhase = 0, перпендикулярно оси.
inline void Meridian(const Body& b, const float spin[3], float e1[3]) {
    float m[3] = {b.meridian[0], b.meridian[1], b.meridian[2]};
    float d = m[0] * spin[0] + m[1] * spin[1] + m[2] * spin[2];
    for (int i = 0; i < 3; i++) m[i] -= d * spin[i];
    float l = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    if (l < 1e-3f) {
        float ref[3] = {std::fabs(spin[1]) < 0.9f ? 0.0f : 1.0f, std::fabs(spin[1]) < 0.9f ? 1.0f : 0.0f, 0.0f};
        m[0] = spin[1] * ref[2] - spin[2] * ref[1]; m[1] = spin[2] * ref[0] - spin[0] * ref[2]; m[2] = spin[0] * ref[1] - spin[1] * ref[0];
        l = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    }
    for (int i = 0; i < 3; i++) e1[i] = m[i] / l;
}

// Ось вращения задать вектором.
inline void SetAxis(Body& b, const double s[3]) {
    double l = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    b.axisTilt = (float)(std::acos(std::fmax(-1.0, std::fmin(1.0, s[1] / l))) * 57.29577951);
    b.axisYaw = (float)(std::atan2(s[2], s[0]) * 57.29577951);
}

// Лист кривизны (как в gravity_sim): ровная сетка, которую каждая масса продавливает
// по параболоиду Фламма z = 2 sqrt(rs (r - rs)). Внутри звезды - чаша, которая
// плавно продолжает воронку; у дыры воронка уходит в горло на r = rs.
inline float Dent(float rho, float m, float R, float edge) {
    if (m <= 0.0f) return 0.0f;
    float rs = 2.0f * m;
    float zE = 2.0f * std::sqrt(rs * std::fmax(edge - rs, 0.0f));
    float z;
    if (rho >= R) z = 2.0f * std::sqrt(rs * std::fmax(rho - rs, 0.0f));
    else if (R - rs < 0.02f * rs) z = 0.0f;   // дыра: дно горла
    else {
        float zR = 2.0f * std::sqrt(rs * std::fmax(R - rs, 0.0f));
        float slope = std::sqrt(rs / std::fmax(R - rs, 1e-3f));
        z = zR - slope * (R * R - rho * rho) / (2.0f * R);
    }
    return std::fmin(z - zE, 0.0f);
}

// Высота листа в точке (x, z) системы центра масс.
inline float SheetEdge(const SimulationState& s) {
    float e = std::fmax(80.0f, 1.2f * s.outerRadiusRs);
    for (const Body& b : s.bodies) e = std::fmax(e, 1.4f * (float)std::sqrt(b.pos[0] * b.pos[0] + b.pos[2] * b.pos[2]) + 10.0f);
    return std::fmin(e, 400.0f);
}

inline float SheetHeight(const SimulationState& s, float x, float z, float edge) {
    float h = 0.0f;
    if (s.bhOn) {
        binary::Derived bd = binary::Compute(s);
        float c1[3] = {0, 0, 0};
        if (s.binary) for (int i = 0; i < 3; i++) c1[i] = bd.r1[i];
        h += Dent(std::hypot(x - c1[0], z - c1[2]), bd.m1, 2.0f * bd.m1, edge);
        if (s.binary) h += Dent(std::hypot(x - bd.r2[0], z - bd.r2[2]), bd.m2, 2.0f * bd.m2, edge);
    }
    for (const Body& b : s.bodies) h += Dent(std::hypot(x - (float)b.pos[0], z - (float)b.pos[2]), b.mass, b.radius, edge);
    return s.sheetY * s.bhSize + s.sheetDepth * h;
}

// ---------- случайные числа для генератора ----------
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 747796405u + 2891336453u) { if (!s) s = 1; Next(); }
    uint32_t Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double U() { return (Next() >> 8) * (1.0 / 16777216.0); }
    double R(double a, double b) { return a + (b - a) * U(); }
    double LogR(double a, double b) { return std::exp(R(std::log(a), std::log(b))); }
};

// Радиус планеты по массе (Chen & Kipping 2017, с привязкой к Юпитеру), в радиусах Земли.
inline double PlanetRadiusRe(double me) {
    if (me < 2.04) return std::pow(me, 0.279);
    if (me < 30.0) return 0.808 * std::pow(me, 0.589);
    double nep30 = 0.808 * std::pow(30.0, 0.589);
    if (me < 130.0) {
        double t = std::log(me / 30.0) / std::log(130.0 / 30.0);
        return std::exp((1.0 - t) * std::log(nep30) + t * std::log(11.2 * std::pow(130.0 / 318.0, -0.04)));
    }
    return 11.2 * std::pow(me / 318.0, -0.04);
}

// Тело по одной массе (в массах Земли): звезда главной последовательности, коричневый
// карлик или планета, вид - по массе и температуре там, где она окажется.
inline Body MakeByMass(double me, uint32_t seed, float teq) {
    Rng r(seed);
    Body b = Make(Planet);
    b.seed = (int)(seed & 0x7fffffff);
    double msun = me / 332946.0;
    b.axisTilt = (float)(r.U() < 0.1 ? r.R(60.0, 100.0) : r.R(0.0, 32.0));
    b.axisYaw = (float)r.R(-180.0, 180.0);
    if (msun >= 0.08) {
        // главная последовательность: R ~ M^0.8 (до Солнца) и M^0.57 (выше), L ~ M^2.3-4
        double R = msun < 1.0 ? std::pow(msun, 0.8) : std::pow(msun, 0.57);
        double L = msun < 0.43 ? 0.23 * std::pow(msun, 2.3) : (msun < 2.0 ? std::pow(msun, 4.0) : 1.4 * std::pow(msun, 3.5));
        b = Make(Star);
        b.seed = (int)(seed & 0x7fffffff);
        b.mass = (float)(msun * kMsun);
        b.radius = (float)(R * kRsun);
        b.temp = (float)(5772.0 * std::pow(L / (R * R), 0.25));
        b.corona = 0.35f;
        b.period = (float)(r.R(8.0, 35.0) * 86400.0);
        b.axisTilt = (float)r.R(0.0, 20.0);
        std::snprintf(b.name, sizeof(b.name), u8"Звезда %.2f M☉", msun);
        return b;
    }
    if (me >= 4000.0) {
        // коричневый карлик: размером с Юпитер, светится сам, тускло-красный
        b = Make(Star);
        b.seed = (int)(seed & 0x7fffffff);
        b.mass = (float)(me * kMearth);
        b.radius = (float)(kRjup * r.R(0.85, 1.1));
        b.temp = (float)(900.0 + 1700.0 * std::fmin((me - 4000.0) / 21000.0, 1.0));
        b.corona = 0.0f;
        b.bright = 0.6f;
        b.period = (float)(r.R(2.0, 8.0) * 3600.0);
        std::snprintf(b.name, sizeof(b.name), u8"Коричневый карлик");
        return b;
    }
    b.mass = (float)(me * kMearth);
    b.radius = (float)(PlanetRadiusRe(me) * kRearth * r.R(0.93, 1.07));
    int look;
    if (me < 0.02) look = teq < 130.0f ? PIce : PRock;
    else if (me < 0.5) look = teq > 700.0f ? PLava : (teq < 150.0f ? PIce : (r.U() < 0.45 ? PDesert : PRock));
    else if (me < 8.0) {
        if (teq > 700.0f) look = PLava;
        else if (teq > 200.0f && teq < 340.0f) look = r.U() < 0.75 ? PTerra : PDesert;
        else if (teq < 170.0f) look = PIce;
        else look = PDesert;
    } else if (me < 40.0) look = PIceGiant;
    else look = PGas;
    b.look = look;
    b.teq = teq;
    bool giant = look == PGas || look == PIceGiant;
    b.period = (float)((giant ? r.R(9.0, 18.0) : r.R(14.0, 40.0)) * 3600.0);
    std::snprintf(b.name, sizeof(b.name), u8"Планета %.3g M⊕", me);
    return b;
}

// ---------- Солнечная система ----------
// Элементы орбит: JPL, "Keplerian Elements for Approximate Positions of the Major
// Planets" (1800-2050): a [а.е.], e, I, L, долгота перигелия, долгота узла [град]
// на J2000 и их изменения за столетие. Плоскость - эклиптика.
struct Elem { double a, e, I, L, w, O, da, de, dI, dL, dw, dO; };

// эклиптика (x, y, z) -> сцена: эклиптика в плоскости xz, север вверх (+y)
inline void EclToScene(const double e[3], double o[3]) { o[0] = e[0]; o[1] = e[2]; o[2] = -e[1]; }

// экватор (J2000) -> эклиптика
inline void EquToEcl(const double q[3], double o[3]) {
    const double eps = 23.4392911 * 0.017453292519943;
    o[0] = q[0];
    o[1] = q[1] * std::cos(eps) + q[2] * std::sin(eps);
    o[2] = -q[1] * std::sin(eps) + q[2] * std::cos(eps);
}

// Положение и скорость по элементам (углы в градусах), mu = G(M + m).
inline void Kepler(double a, double e, double I, double O, double w, double M, double mu, double p[3], double v[3]) {
    const double D = 0.017453292519943;
    M = std::fmod(M, 360.0) * D;
    double E = M + e * std::sin(M);
    for (int k = 0; k < 30; k++) E -= (E - e * std::sin(E) - M) / (1.0 - e * std::cos(E));
    double n = std::sqrt(mu / (a * a * a));
    double xp = a * (std::cos(E) - e), yp = a * std::sqrt(1.0 - e * e) * std::sin(E);
    double Ed = n / (1.0 - e * std::cos(E));
    double vxp = -a * std::sin(E) * Ed, vyp = a * std::sqrt(1.0 - e * e) * std::cos(E) * Ed;
    double cw = std::cos(w * D), sw = std::sin(w * D), cO = std::cos(O * D), sO = std::sin(O * D), ci = std::cos(I * D), si = std::sin(I * D);
    double m11 = cw * cO - sw * sO * ci, m12 = -sw * cO - cw * sO * ci;
    double m21 = cw * sO + sw * cO * ci, m22 = -sw * sO + cw * cO * ci;
    double m31 = sw * si, m32 = cw * si;
    double pe[3] = {m11 * xp + m12 * yp, m21 * xp + m22 * yp, m31 * xp + m32 * yp};
    double ve[3] = {m11 * vxp + m12 * vyp, m21 * vxp + m22 * vyp, m31 * vxp + m32 * vyp};
    EclToScene(pe, p); EclToScene(ve, v);
}

// Ориентация тела по МАС: полюс (прямое восхождение, склонение) и угол нулевого
// меридиана W = W0 + Wd * d (d - дни от J2000).
inline void Orient(Body& b, double ra, double dec, double W0, double Wd, double d) {
    const double D = 0.017453292519943;
    double pq[3] = {std::cos(dec * D) * std::cos(ra * D), std::cos(dec * D) * std::sin(ra * D), std::sin(dec * D)};
    double nq[3] = {-std::sin(ra * D), std::cos(ra * D), 0.0};   // узел экватора тела на экваторе Земли
    double pe[3], ne[3], ps[3], ns[3];
    EquToEcl(pq, pe); EquToEcl(nq, ne);
    EclToScene(pe, ps); EclToScene(ne, ns);
    SetAxis(b, ps);
    for (int i = 0; i < 3; i++) b.meridian[i] = (float)ns[i];
    double ph = std::fmod((W0 + Wd * d) * D, 6.283185307179586);
    b.rotPhase = (float)(ph < 0.0 ? ph + 6.283185307179586 : ph);
    b.period = (float)(86400.0 * 360.0 / Wd);
}

inline void SolarSystem(SimulationState& s) {
    s.bodies.clear();
    s.bhOn = false; s.binary = false; s.realUnits = true;
    double d = s.jd - 2451545.0, T = d / 36525.0;
    struct P { const char* name; int look; double massKg, Rkm; Elem el; double ra, dec, W0, Wd; };
    static const P ps[] = {
        {u8"Меркурий", LMercury, 3.3011e23, 2439.7, {0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593,
            0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081}, 281.0103, 61.4155, 329.5988, 6.1385108},
        {u8"Венера", LVenus, 4.8675e24, 6051.8, {0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255,
            0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418}, 272.76, 67.16, 160.20, -1.4813688},
        {u8"Земля", LEarth, 5.97237e24, 6371.0, {1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0,
            0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0}, 0.0, 90.0, 190.147, 360.9856235},
        {u8"Марс", LMars, 6.4171e23, 3389.5, {1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891,
            0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343}, 317.681, 52.887, 176.630, 350.89198226},
        {u8"Юпитер", LJupiter, 1.89819e27, 69911.0, {5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909,
            -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106}, 268.056595, 64.495303, 284.95, 870.5360000},
        {u8"Сатурн", LSaturn, 5.6834e26, 58232.0, {9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448,
            -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794}, 40.589, 83.537, 38.90, 810.7939024},
        {u8"Уран", LUranus, 8.6810e25, 25362.0, {19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503,
            -0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589}, 257.311, -15.175, 203.81, -501.1600928},
        {u8"Нептун", LNeptune, 1.02413e26, 24622.0, {30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574,
            0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664}, 299.36, 43.46, 249.978, 541.1397757},
        {u8"Плутон", LPluto, 1.303e22, 1188.3, {39.48211675, 0.24882730, 17.14001206, 238.92903833, 224.06891629, 110.30393684,
            -0.00031596, 0.00005170, 0.00004818, 145.20780515, -0.04062942, -0.01183482}, 132.993, -6.163, 302.695, 56.3625225},
    };
    const double kg = 7.42616e-34;   // G/c^2 на 1000 км: масса в единицах длины
    Body sun = Make(Star);
    sun.mass = (float)kMsun; sun.radius = (float)kRsun; sun.temp = 5772.0f; sun.corona = 0.35f;
    Orient(sun, 286.13, 63.87, 84.176, 14.1844000, d);
    std::snprintf(sun.name, sizeof(sun.name), u8"Солнце");
    s.bodies.push_back(sun);
    int earthIdx = -1;
    double emb[3] = {0, 0, 0}, embv[3] = {0, 0, 0};
    for (const P& p : ps) {
        Body b = Make(Planet);
        b.look = p.look; b.mass = (float)(p.massKg * kg); b.radius = (float)(p.Rkm / kUnitKm);
        std::snprintf(b.name, sizeof(b.name), "%s", p.name);
        const Elem& e = p.el;
        double a = (e.a + e.da * T) * kAU, ec = e.e + e.de * T, I = e.I + e.dI * T, L = e.L + e.dL * T, w = e.w + e.dw * T, O = e.O + e.dO * T;
        double mu = kMsun + b.mass;
        if (p.look == LEarth) mu += 7.342e22 * kg;
        Kepler(a, ec, I, O, w - O, L - w, mu, b.pos, b.vel);
        Orient(b, p.ra, p.dec, p.W0, p.Wd, d);
        if (p.look == LEarth) { earthIdx = (int)s.bodies.size(); for (int i = 0; i < 3; i++) { emb[i] = b.pos[i]; embv[i] = b.vel[i]; } }
        s.bodies.push_back(b);
    }
    // Луна (средние элементы, П. Шлайтер): относительно Земли; Земля и Луна - вокруг их центра масс
    {
        Body m = Make(Planet);
        m.look = LMoon; m.mass = (float)(7.342e22 * kg); m.radius = 1.7374f;
        std::snprintf(m.name, sizeof(m.name), u8"Луна");
        double d0 = s.jd - 2451543.5;
        double O = 125.1228 - 0.0529538083 * d0, w = 318.0634 + 0.1643573223 * d0, M = 115.3654 + 13.0649929509 * d0;
        double pr[3], vr[3];
        Body& E = s.bodies[earthIdx];
        Kepler(384.400, 0.0549, 5.1454, O, w, M, (double)E.mass + m.mass, pr, vr);
        double fm = m.mass / ((double)E.mass + m.mass), fe = 1.0 - fm;
        for (int i = 0; i < 3; i++) {
            m.pos[i] = emb[i] + fe * pr[i]; m.vel[i] = embv[i] + fe * vr[i];
            E.pos[i] = emb[i] - fm * pr[i]; E.vel[i] = embv[i] - fm * vr[i];
        }
        Orient(m, 269.9949, 66.5392, 38.3213, 13.17635815, d);
        s.bodies.push_back(m);
    }
    // Спутники: средние элементы JPL (эпоха J2000), орбиты почти круглые и лежат в
    // плоскости экватора планеты (у Тритона - обратная, наклон 157°). Отсчёт долготы - от
    // узла экватора планеты на экваторе Земли, как в таблицах. Все обращены к планете
    // одной стороной.
    struct Mn { const char* name; int parent; double aKm, n, L, kgM, Rkm; int look; int seed; float alb; double inc; };
    static const Mn mns[] = {
        {u8"Ио", 5, 421800.0, 203.48895390, 342.021, 8.9319e22, 1821.6, LIo, 11, 1.0f, 0.0},
        {u8"Европа", 5, 671100.0, 101.37472450, 171.016, 4.7998e22, 1560.8, LEuropa, 12, 1.0f, 0.0},
        {u8"Ганимед", 5, 1070400.0, 50.31760800, 317.540, 1.4819e23, 2634.1, LGanymede, 13, 1.0f, 0.0},
        {u8"Каллисто", 5, 1882700.0, 21.57107100, 181.408, 1.0759e23, 2410.3, LCallisto, 14, 1.0f, 0.0},
        {u8"Титан", 6, 1221870.0, 22.57697680, 15.154, 1.3452e23, 2574.7, LTitan, 15, 1.0f, 0.0},
        {u8"Рея", 6, 527070.0, 79.69004780, 311.551, 2.3065e21, 763.8, LIcyMoon, 16, 1.05f, 0.0},
        {u8"Энцелад", 6, 237950.0, 262.73189960, 200.155, 1.0802e20, 252.1, LEnceladus, 17, 1.0f, 0.0},
        {u8"Фобос", 4, 9376.0, 1128.84475850, 35.06, 1.0659e16, 11.27, PRock, 18, 0.3f, 1.08},
        {u8"Деймос", 4, 23458.0, 285.16188980, 79.41, 1.4762e15, 6.2, PRock, 19, 0.35f, 1.79},
        {u8"Тритон", 8, 354759.0, 61.25726369, 264.775, 2.139e22, 1353.4, LTriton, 20, 1.0f, 157.345},
        {u8"Титания", 7, 435910.0, 41.35142460, 77.874, 3.40e21, 788.4, LIcyMoon, 21, 0.65f, 0.08},
        {u8"Оберон", 7, 583520.0, 26.73949320, 35.525, 3.076e21, 761.4, LIcyMoon, 22, 0.55f, 0.1},
        {u8"Харон", 9, 19591.0, 56.36250000, -1.0, 1.586e21, 606.0, LCharon, 23, 1.0f, 0.0},
    };
    for (const Mn& mn : mns) {
        if ((int)s.bodies.size() >= kMax) break;
        Body& P = s.bodies[mn.parent];
        float spf[3], mgf[3]; Axes(P, spf, mgf);
        double S[3] = {spf[0], spf[1], spf[2]};
        double N[3] = {P.meridian[0], P.meridian[1], P.meridian[2]};
        // узел строго перпендикулярен оси
        double sn = S[0] * N[0] + S[1] * N[1] + S[2] * N[2];
        for (int i = 0; i < 3; i++) N[i] -= sn * S[i];
        double nl = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
        for (double& x : N) x /= nl;
        // нормаль орбиты: ось планеты, повёрнутая вокруг узла на наклон
        double ci = std::cos(mn.inc * 0.017453292519943), si = std::sin(mn.inc * 0.017453292519943);
        double NxS[3] = {N[1] * S[2] - N[2] * S[1], N[2] * S[0] - N[0] * S[2], N[0] * S[1] - N[1] * S[0]};
        double So[3]; for (int i = 0; i < 3; i++) So[i] = S[i] * ci + NxS[i] * si;
        double Q[3] = {So[1] * N[2] - So[2] * N[1], So[2] * N[0] - So[0] * N[2], So[0] * N[1] - So[1] * N[0]};
        // Харон висит над нулевым меридианом Плутона (так меридиан Плутона и определён)
        double lam = mn.L < 0.0 ? (double)P.rotPhase : (mn.L + mn.n * d) * 0.017453292519943;
        double a = mn.aKm / kUnitKm;
        Body m = Make(Planet);
        m.look = mn.look; m.seed = mn.seed; m.albedo = mn.alb;
        m.mass = (float)(mn.kgM * kg); m.radius = (float)(mn.Rkm / kUnitKm);
        std::snprintf(m.name, sizeof(m.name), "%s", mn.name);
        double v = std::sqrt(((double)P.mass + m.mass) / a);
        double cl = std::cos(lam), sl = std::sin(lam);
        double fm = m.mass / ((double)P.mass + m.mass);
        for (int i = 0; i < 3; i++) {
            double r = a * (cl * N[i] + sl * Q[i]), w = v * (-sl * N[i] + cl * Q[i]);
            m.pos[i] = P.pos[i] + (1.0 - fm) * r; m.vel[i] = P.vel[i] + (1.0 - fm) * w;
            P.pos[i] -= fm * r; P.vel[i] -= fm * w;
        }
        SetAxis(m, So);
        for (int i = 0; i < 3; i++) m.meridian[i] = (float)N[i];
        // к планете смотрит нулевой меридиан
        double ph = std::fmod(lam + 3.141592653589793, 6.283185307179586);
        m.rotPhase = (float)(ph < 0.0 ? ph + 6.283185307179586 : ph);
        m.period = (float)(86400.0 * 360.0 / mn.n);
        s.bodies.push_back(m);
    }
    // центр масс в начале координат и в покое
    double M = 0, c[3] = {0, 0, 0}, pv[3] = {0, 0, 0};
    for (const Body& b : s.bodies) { M += b.mass; for (int i = 0; i < 3; i++) { c[i] += b.mass * b.pos[i]; pv[i] += b.mass * b.vel[i]; } }
    for (Body& b : s.bodies) for (int i = 0; i < 3; i++) { b.pos[i] -= c[i] / M; b.vel[i] -= pv[i] / M; }
    s.timeWarp = 1.0;
    s.followBody = earthIdx;
    s.bodySel = earthIdx;
}

// Случайная звёздная система: звезда и планеты, вид каждой - по массе и температуре.
inline void RandomSystem(SimulationState& s, uint32_t seed) {
    s.bodies.clear();
    s.bhOn = false; s.binary = false; s.realUnits = true;
    Rng r(seed);
    double ms = r.LogR(0.35, 1.6);
    Body st = MakeByMass(ms * 332946.0, seed ^ 0x9e3779b9u, 0.0f);
    s.bodies.push_back(st);
    double L = (double)st.radius * st.radius / (kRsun * kRsun) * std::pow(st.temp / 5772.0, 4.0);
    double snow = 2.7 * std::sqrt(L) * kAU;
    double a = r.R(0.25, 0.45) * std::sqrt(L) * kAU;
    int np = 4 + (int)(r.U() * 4.0);
    for (int k = 0; k < np && (int)s.bodies.size() < kMax - 2; k++) {
        double me = a < snow ? r.LogR(0.05, 6.0) : (r.U() < 0.6 ? r.LogR(8.0, 1200.0) : r.LogR(0.05, 3.0));
        double ang = r.R(0.0, 6.2831853), inc = r.R(-0.04, 0.04);
        double p[3] = {a * std::cos(ang), a * std::sin(inc) * std::sin(ang), a * std::sin(ang) * std::cos(inc)};
        Body b = MakeByMass(me, r.Next(), Teq(s, p, -1));
        for (int i = 0; i < 3; i++) b.pos[i] = p[i];
        s.bodies.push_back(b);
        CircularVelocity(s, s.bodies.back().pos, (int)s.bodies.size() - 1, s.bodies.back().vel);
        // у гиганта иногда спутник
        if (me > 15.0 && (int)s.bodies.size() < kMax - 1 && r.U() < 0.7) {
            const Body pl = s.bodies.back();
            double mm = r.LogR(0.002, 0.03);
            double dm = pl.radius * r.R(6.0, 18.0);
            double ph = r.R(0.0, 6.2831853);
            Body m = MakeByMass(mm, r.Next(), pl.teq);
            m.pos[0] = pl.pos[0] + dm * std::cos(ph); m.pos[1] = pl.pos[1]; m.pos[2] = pl.pos[2] + dm * std::sin(ph);
            std::snprintf(m.name, sizeof(m.name), u8"Спутник");
            s.bodies.push_back(m);
            CircularVelocity(s, s.bodies.back().pos, (int)s.bodies.size() - 1, s.bodies.back().vel);
        }
        a *= r.R(1.45, 2.1);
    }
    s.timeWarp = 3600.0;
    s.followBody = -1;
    s.bodySel = 0;
}

// Готовые сцены.
inline void Preset(SimulationState& s, int id) {
    s.bodies.clear();
    s.bodySel = 0;
    s.starOn = false; s.tdeOn = false;
    s.realUnits = false; s.followBody = -1;
    auto orbit = [&](Body b, double r, double ang, double incl) {
        double c = std::cos(ang), sn = std::sin(ang), ci = std::cos(incl), si = std::sin(incl);
        b.pos[0] = r * c; b.pos[1] = 0.0; b.pos[2] = r * sn;
        s.bodies.push_back(b);
        Body& bb = s.bodies.back();
        CircularVelocity(s, bb.pos, (int)s.bodies.size() - 1, bb.vel);
        // орбита в xz, потом наклоняем её поворотом вокруг оси x
        double pz = bb.pos[2], vz = bb.vel[2], vy = bb.vel[1];
        bb.pos[1] = -pz * si; bb.pos[2] = pz * ci;
        bb.vel[1] = vy * ci - vz * si; bb.vel[2] = vy * si + vz * ci;
    };
    auto pair = [&](Body a, Body b, double sep, double ang) {
        double M = (double)a.mass + b.mass;
        double v = std::sqrt(M / sep);
        double dx = std::cos(ang), dz = std::sin(ang);
        double ra = sep * b.mass / M, rb = sep * a.mass / M;
        a.pos[0] = -ra * dx; a.pos[2] = -ra * dz; b.pos[0] = rb * dx; b.pos[2] = rb * dz;
        // по орбите: перпендикуляр (dz, -dx)
        double va = v * b.mass / M, vb = v * a.mass / M;
        a.vel[0] = -va * dz; a.vel[2] = va * dx; b.vel[0] = vb * dz; b.vel[2] = -vb * dx;
        s.bodies.push_back(a); s.bodies.push_back(b);
    };
    switch (id) {
        case 0: {   // пульсар на орбите у дыры
            s.bhOn = true; s.binary = false;
            Body p = Make(Pulsar); p.axisTilt = 25.0f;
            orbit(p, 34.0, 0.9, 0.18);
            break;
        }
        case 1: {   // одинокий пульсар с туманностью
            s.bhOn = false; s.binary = false;
            Body p = Make(Pulsar); p.axisTilt = 18.0f; p.nebula = 0.8f;
            s.bodies.push_back(p);
            break;
        }
        case 2: {   // двойной пульсар (как PSR J0737-3039)
            s.bhOn = false; s.binary = false;
            Body a = Make(Pulsar), b = Make(Pulsar);
            a.nebula = 0.0f; b.nebula = 0.0f; b.period = 2.3f; b.axisYaw = -70.0f; b.axisTilt = 35.0f; b.magTilt = 60.0f;
            b.beamLen = 24.0f;
            std::snprintf(a.name, sizeof(a.name), u8"Пульсар A"); std::snprintf(b.name, sizeof(b.name), u8"Пульсар B");
            pair(a, b, 7.0, 0.4);
            break;
        }
        case 3: {   // магнетар
            s.bhOn = false; s.binary = false;
            s.bodies.push_back(Make(Magnetar));
            break;
        }
        case 4: SolarSystem(s); break;
        case 5: {   // звёзды у дыры (как S-звёзды у Стрельца A*)
            s.bhOn = true; s.binary = false;
            Body a = Make(Star); a.temp = 22000.0f; a.radius = 1.6f; a.mass = 0.02f; std::snprintf(a.name, sizeof(a.name), u8"Голубая звезда");
            Body b = Make(Star); b.temp = 3600.0f; b.radius = 3.4f; b.mass = 0.03f; std::snprintf(b.name, sizeof(b.name), u8"Красный гигант");
            Body c = Make(WhiteDwarf);
            orbit(a, 30.0, 0.5, 0.5); orbit(b, 52.0, 3.0, -0.25); orbit(c, 40.0, 4.8, 0.9);
            break;
        }
        case 6: {   // белый карлик и звезда
            s.bhOn = false; s.binary = false;
            Body a = Make(Star); a.temp = 4200.0f; a.radius = 3.0f; a.mass = 0.12f;
            Body b = Make(WhiteDwarf); b.mass = 0.09f;
            pair(a, b, 12.0, 0.0);
            break;
        }
        case 7: RandomSystem(s, (uint32_t)s.addSeed * 2654435761u + 17u); break;
    }
    for (Body& b : s.bodies) { b.trailN = 0; b.trailHead = 0; }
}

inline const char* PresetName(int id) {
    static const char* n[] = {u8"Пульсар у дыры", u8"Пульсар", u8"Двойной пульсар", u8"Магнетар",
                              u8"Солнечная система (сегодня)", u8"Звёзды у дыры", u8"Белый карлик и звезда", u8"Случайная система"};
    return (id >= 0 && id < 8) ? n[id] : "";
}
static const int kPresets = 8;

// Для шейдера: период, вспышка маяка (луч направлен на камеру), запаздывание луча.
inline void PulsarExtra(const Body& b, const float cam[3], float slow, float out[4]) {
    // показываемый период: настоящий, умноженный на замедление
    const float per = b.period * std::fmax(slow, 1.0f);
    out[0] = per; out[1] = 0.0f; out[2] = 0.0f; out[3] = 0.0f;
    if (b.type != Pulsar && b.type != Magnetar) return;
    // свет летит со скоростью ~220 единиц за секунду экрана: на расстоянии r ось
    // уже повернулась на Omega * r / c
    out[2] = b.bend * 6.2831853f / std::fmax(per, 0.01f) / 220.0f;
    float sp[3], mg[3];
    Axes(b, sp, mg);
    float d[3] = {cam[0] - (float)b.pos[0], cam[1] - (float)b.pos[1], cam[2] - (float)b.pos[2]};
    float D = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-4f;
    for (float& x : d) x /= D;
    // ось в момент, когда ушёл свет, который сейчас у камеры
    float a = -out[2] * D, c = std::cos(a), s = std::sin(a);
    float kd = sp[0] * mg[0] + sp[1] * mg[1] + sp[2] * mg[2];
    float kx[3] = {sp[1] * mg[2] - sp[2] * mg[1], sp[2] * mg[0] - sp[0] * mg[2], sp[0] * mg[1] - sp[1] * mg[0]};
    float m2[3];
    for (int k = 0; k < 3; k++) m2[k] = mg[k] * c + kx[k] * s + sp[k] * kd * (1.0f - c);
    float al = std::fabs(m2[0] * d[0] + m2[1] * d[1] + m2[2] * d[2]);
    float th = std::acos(std::fmin(al, 1.0f));
    float w = (0.55f * b.radius + D * 0.06f * b.beamWidth) / D;
    float fast = std::fmin(std::fmax((0.3f - per) / 0.2f, 0.0f), 1.0f);
    out[1] = std::exp(-(th / w) * (th / w)) * (1.0f - fast);
}

// Самая яркая звезда для точки: индекс и освещённость (яркость * (R/d)^2).
inline int MainLight(const SimulationState& s, const double p[3], int skip, double& E) {
    E = 0.0; int best = -1;
    for (int j = 0; j < (int)s.bodies.size(); j++) {
        const Body& st = s.bodies[j];
        if (j == skip || !Emits(st)) continue;
        double d2 = 0; for (int k = 0; k < 3; k++) d2 += (p[k] - st.pos[k]) * (p[k] - st.pos[k]);
        double e = StarRadiance(st) * (double)st.radius * st.radius / std::fmax(d2, (double)st.radius * st.radius);
        if (e > E) { E = e; best = j; }
    }
    return best;
}

// Экспозиция как у глаза: подстраивается под то, на что смотришь. Смотришь на
// освещённую планету - звезда рядом выгорает в белое; смотришь на звезду - планеты тёмные.
inline void UpdateExposure(SimulationState& s, float dt) {
    if (!s.autoExposure) { s.exposure = std::pow(2.0f, s.exposureBias); return; }
    double cam[3] = {s.camPos[0], s.camPos[1], s.camPos[2]};
    double f[3] = {s.camFwd[0], s.camFwd[1], s.camFwd[2]};
    double half = 0.5 * s.fovDeg * 0.017453292519943;
    double bestW = -1.0; int subj = -1;
    for (int i = 0; i < (int)s.bodies.size(); i++) {
        const Body& b = s.bodies[i];
        double d[3] = {b.pos[0] - cam[0], b.pos[1] - cam[1], b.pos[2] - cam[2]};
        double D = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        double a = std::asin(std::fmin(b.radius / std::fmax(D, 1e-9), 1.0));
        double th = std::acos(std::fmax(-1.0, std::fmin(1.0, (d[0] * f[0] + d[1] * f[1] + d[2] * f[2]) / std::fmax(D, 1e-9))));
        if (th > a + 0.6 * half) continue;
        // крупнее в кадре и ближе к центру - важнее
        double w = a / (1.0 + std::fmax(th - a, 0.0) / (0.3 * half));
        if (w > bestW) { bestW = w; subj = i; }
    }
    double target = 1.0;
    if (subj >= 0 && bestW > 0.002) {
        const Body& b = s.bodies[subj];
        if (Emits(b)) target = 1.0 / std::fmax(StarRadiance(b), 0.05);
        else if (b.type == Planet) {
            double E; int li = MainLight(s, b.pos, subj, E);
            target = E > 0.0 ? 1.4 / E : 1.0;
            // глаз подстраивается и под то, насколько тело светлое: тёмный Титан под
            // дымкой (альбедо 0.22) и Фобос не должны выглядеть провалом
            double dim = b.look == LTitan ? 2.2 : (b.look == LCallisto ? 1.4 : 1.0);
            target *= dim / std::fmin(std::fmax((double)b.albedo, 0.4), 1.5);
            if (li >= 0) {
                // видна в основном ночная сторона - глаз раскрывается шире
                const Body& L = s.bodies[li];
                double l[3], v[3], ll = 0, vl = 0, dt = 0;
                for (int k = 0; k < 3; k++) { l[k] = L.pos[k] - b.pos[k]; v[k] = cam[k] - b.pos[k]; ll += l[k] * l[k]; vl += v[k] * v[k]; dt += l[k] * v[k]; }
                double frac = 0.5 * (1.0 + dt / std::sqrt(ll * vl + 1e-30));
                target /= std::pow(std::fmax(frac, 0.06), 0.6);
            }
        }
    } else if (s.realUnits) {
        double E; MainLight(s, cam, -1, E);
        target = E > 0.0 ? 1.4 / E : 1.0;
    }
    target = std::fmax(0.05, std::fmin(target, 1e10)) * std::pow(2.0, (double)s.exposureBias);
    // глаз привыкает примерно за полсекунды
    double k = 1.0 - std::exp(-dt * 2.5);
    double le = std::log(std::fmax((double)s.exposure, 1e-6));
    s.exposure = (float)std::exp(le + (std::log(target) - le) * k);
}

// Скорость камеры: доля расстояния до ближайшей поверхности (как в космических симуляторах).
inline float CamSpeed(const SimulationState& s) {
    double best = 1e30;
    for (const Body& b : s.bodies) {
        double d2 = 0; for (int k = 0; k < 3; k++) d2 += (s.camPos[k] - b.pos[k]) * (s.camPos[k] - b.pos[k]);
        best = std::fmin(best, std::sqrt(d2) - b.radius);
    }
    if (best > 1e29) return s.moveSpeed;
    return (float)std::fmax(best * 0.9, 0.01) * s.moveSpeed / 10.0f;
}

} // namespace bodies
