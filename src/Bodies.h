#pragma once
// Тела сцены: звёзды, белые карлики, пульсары, магнетары, планеты.
// Тянут друг друга и дыру по Ньютону (как в gravity_sim), у дыр - потенциал
// Пачинского-Виты, чтобы орбиты у дыры прецессировали и тело могло упасть.
// Каждое тело ещё и гнёт свет: в трассировке у него своя добавка
// Шварцшильда к метрике (как у второй дыры в двойной).
#include "State.h"
#include "Binary.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bodies {

enum Type { Star = 0, WhiteDwarf = 1, Pulsar = 2, Magnetar = 3, Planet = 4, TypeCount = 5 };
static const int kMax = 8;

inline const char* TypeName(int t) {
    switch (t) {
        case Star: return u8"Звезда";
        case WhiteDwarf: return u8"Белый карлик";
        case Pulsar: return u8"Пульсар";
        case Magnetar: return u8"Магнетар";
        default: return u8"Планета";
    }
}

inline float TimeScale(const SimulationState& s) { return 16.0f * s.bodiesSpeed; }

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
            b.mass = 0.002f; b.radius = 1.1f; b.temp = 0.0f; b.period = 30.0f; b.corona = 0.0f; b.look = 2; b.axisTilt = 23.0f; break;
    }
    std::snprintf(b.name, sizeof(b.name), "%s", TypeName(type));
    return b;
}

// Притягивающие центры, кроме самих тел: дыры.
struct Attractor { float p[3], v[3], m; bool hole; };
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

// Скорость круговой орбиты вокруг того, кто сильнее всех тянет в этой точке.
inline void CircularVelocity(const SimulationState& s, const float p[3], int skip, float v[3]) {
    Attractor hs[2]; int nh = Holes(s, hs);
    float best = -1.0f, ap[3] = {0, 0, 0}, av[3] = {0, 0, 0}, am = 0.0f; bool hole = false;
    auto consider = [&](const float* q, const float* qv, float m, bool h) {
        float d2 = 0; for (int i = 0; i < 3; i++) d2 += (p[i] - q[i]) * (p[i] - q[i]);
        float pull = m / std::fmax(d2, 1e-4f);
        if (pull > best) { best = pull; am = m; hole = h; for (int i = 0; i < 3; i++) { ap[i] = q[i]; av[i] = qv ? qv[i] : 0.0f; } }
    };
    for (int i = 0; i < nh; i++) consider(hs[i].p, hs[i].v, hs[i].m, true);
    for (int i = 0; i < (int)s.bodies.size(); i++) if (i != skip) consider(s.bodies[i].pos, s.bodies[i].vel, s.bodies[i].mass, false);
    if (best < 0.0f) { v[0] = v[1] = v[2] = 0.0f; return; }
    float d[3] = {p[0] - ap[0], p[1] - ap[1], p[2] - ap[2]};
    float r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float rho = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    // вдоль орбиты против часовой сверху - как крутится диск (v = Omega (z, -x))
    float t[3] = {d[2] / std::fmax(rho, 1e-4f), 0.0f, -d[0] / std::fmax(rho, 1e-4f)};
    if (rho < 1e-3f) { t[0] = 1; t[2] = 0; }
    float sp = hole ? std::sqrt(am * r) / std::fmax(r - 2.0f * am, 0.1f * r) : std::sqrt(am / std::fmax(r, 1e-3f));
    for (int i = 0; i < 3; i++) v[i] = av[i] + sp * t[i];
}

inline void PushTrail(Body& b) {
    for (int i = 0; i < 3; i++) b.trail[b.trailHead][i] = b.pos[i];
    b.trailHead = (b.trailHead + 1) % Body::kTrail;
    if (b.trailN < Body::kTrail) b.trailN++;
}

inline void Accel(const SimulationState& s, const Attractor* hs, int nh, const std::vector<Body>& bs, int i, const float p[3], float a[3]) {
    a[0] = a[1] = a[2] = 0.0f;
    for (int k = 0; k < nh; k++) {
        float d[3] = {hs[k].p[0] - p[0], hs[k].p[1] - p[1], hs[k].p[2] - p[2]};
        float r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-6f;
        float rs = 2.0f * hs[k].m;
        float g = hs[k].m / ((r - rs) * (r - rs) + 1e-4f);   // Пачинский-Вита
        for (int j = 0; j < 3; j++) a[j] += g * d[j] / r;
    }
    for (int k = 0; k < (int)bs.size(); k++) {
        if (k == i) continue;
        float d[3] = {bs[k].pos[0] - p[0], bs[k].pos[1] - p[1], bs[k].pos[2] - p[2]};
        float r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        float soft = 0.25f * (bs[k].radius + bs[i].radius);
        r2 += soft * soft;
        float g = bs[k].mass / (r2 * std::sqrt(r2));
        for (int j = 0; j < 3; j++) a[j] += g * d[j];
    }
}

// Шаг: Верле с подшагами по самому быстрому телу. Возвращает число съеденных дырой.
inline int Step(SimulationState& s, float dt) {
    std::vector<Body>& bs = s.bodies;
    int eaten = 0;
    for (Body& b : bs) {
        b.rotPhase = std::fmod(b.rotPhase + 6.2831853f * dt / std::fmax(b.period, 0.02f), 6.2831853f);
        b.age += dt;
    }
    if (bs.empty() || s.bodiesPause) return 0;
    Attractor hs[2]; int nh = Holes(s, hs);
    float tu = dt * TimeScale(s);
    // самое короткое характерное время: r^1.5 / sqrt(M) по всем парам
    float tdyn = 1e9f;
    for (int i = 0; i < (int)bs.size(); i++) {
        for (int k = 0; k < nh; k++) {
            float d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - hs[k].p[j]) * (bs[i].pos[j] - hs[k].p[j]);
            float r = std::sqrt(d2);
            tdyn = std::fmin(tdyn, std::sqrt(r * r * r / hs[k].m));
        }
        for (int k = i + 1; k < (int)bs.size(); k++) {
            float d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - bs[k].pos[j]) * (bs[i].pos[j] - bs[k].pos[j]);
            float r = std::sqrt(d2) + 0.25f * (bs[i].radius + bs[k].radius);
            tdyn = std::fmin(tdyn, std::sqrt(r * r * r / (bs[i].mass + bs[k].mass)));
        }
    }
    int n = (int)std::ceil(tu / std::fmax(0.02f * tdyn, 1e-3f));
    n = n < 1 ? 1 : (n > 600 ? 600 : n);
    float h = tu / n;
    std::vector<float> acc(bs.size() * 3);
    for (int i = 0; i < (int)bs.size(); i++) Accel(s, hs, nh, bs, i, bs[i].pos, &acc[i * 3]);
    for (int it = 0; it < n; it++) {
        for (int i = 0; i < (int)bs.size(); i++)
            for (int j = 0; j < 3; j++) { bs[i].vel[j] += 0.5f * h * acc[i * 3 + j]; bs[i].pos[j] += h * bs[i].vel[j]; }
        // дыра двигается по своей орбите - берём её положение на этом подшаге
        nh = Holes(s, hs);
        for (int i = 0; i < (int)bs.size(); i++) Accel(s, hs, nh, bs, i, bs[i].pos, &acc[i * 3]);
        for (int i = 0; i < (int)bs.size(); i++)
            for (int j = 0; j < 3; j++) bs[i].vel[j] += 0.5f * h * acc[i * 3 + j];
    }
    // упало в дыру - исчезает; столкнулись - сливаются (тип у тяжёлого)
    for (int i = (int)bs.size() - 1; i >= 0; i--) {
        bool gone = false;
        for (int k = 0; k < nh && !gone; k++) {
            float d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - hs[k].p[j]) * (bs[i].pos[j] - hs[k].p[j]);
            if (std::sqrt(d2) < 2.4f * hs[k].m + 0.3f * bs[i].radius) gone = true;
        }
        if (gone) { bs.erase(bs.begin() + i); eaten++; continue; }
    }
    for (int i = 0; i < (int)bs.size(); i++)
        for (int k = (int)bs.size() - 1; k > i; k--) {
            float d2 = 0; for (int j = 0; j < 3; j++) d2 += (bs[i].pos[j] - bs[k].pos[j]) * (bs[i].pos[j] - bs[k].pos[j]);
            if (std::sqrt(d2) > 0.8f * (bs[i].radius + bs[k].radius)) continue;
            Body& a = bs[i]; Body& b = bs[k];
            float M = a.mass + b.mass;
            Body keep = a.mass >= b.mass ? a : b;
            for (int j = 0; j < 3; j++) {
                keep.pos[j] = (a.pos[j] * a.mass + b.pos[j] * b.mass) / M;
                keep.vel[j] = (a.vel[j] * a.mass + b.vel[j] * b.mass) / M;
            }
            keep.radius = std::cbrt(a.radius * a.radius * a.radius + (keep.type == Planet || keep.type == Star ? b.radius * b.radius * b.radius : 0.0f));
            keep.mass = M;
            bs[i] = keep;
            bs.erase(bs.begin() + k);
        }
    if (s.bodySel >= (int)bs.size()) s.bodySel = (int)bs.size() - 1;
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
    for (const Body& b : s.bodies) e = std::fmax(e, 1.4f * std::sqrt(b.pos[0] * b.pos[0] + b.pos[2] * b.pos[2]) + 10.0f);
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
    for (const Body& b : s.bodies) h += Dent(std::hypot(x - b.pos[0], z - b.pos[2]), b.mass, b.radius, edge);
    return s.sheetY * s.bhSize + s.sheetDepth * h;
}

// Готовые сцены.
inline void Preset(SimulationState& s, int id) {
    s.bodies.clear();
    s.bodySel = 0;
    s.starOn = false; s.tdeOn = false;
    auto orbit = [&](Body b, float r, float ang, float incl) {
        float c = std::cos(ang), sn = std::sin(ang), ci = std::cos(incl), si = std::sin(incl);
        b.pos[0] = r * c; b.pos[1] = 0.0f; b.pos[2] = r * sn;
        s.bodies.push_back(b);
        Body& bb = s.bodies.back();
        CircularVelocity(s, bb.pos, (int)s.bodies.size() - 1, bb.vel);
        // орбита в xz, потом наклоняем её поворотом вокруг оси x
        float pz = bb.pos[2], vz = bb.vel[2], vy = bb.vel[1];
        bb.pos[1] = -pz * si; bb.pos[2] = pz * ci;
        bb.vel[1] = vy * ci - vz * si; bb.vel[2] = vy * si + vz * ci;
    };
    auto pair = [&](Body a, Body b, float sep, float ang) {
        float M = a.mass + b.mass;
        float v = std::sqrt(M / sep);
        float dx = std::cos(ang), dz = std::sin(ang);
        float ra = sep * b.mass / M, rb = sep * a.mass / M;
        a.pos[0] = -ra * dx; a.pos[2] = -ra * dz; b.pos[0] = rb * dx; b.pos[2] = rb * dz;
        // по орбите: перпендикуляр (dz, -dx)
        float va = v * b.mass / M, vb = v * a.mass / M;
        a.vel[0] = -va * dz; a.vel[2] = va * dx; b.vel[0] = vb * dz; b.vel[2] = -vb * dx;
        s.bodies.push_back(a); s.bodies.push_back(b);
    };
    switch (id) {
        case 0: {   // пульсар на орбите у дыры
            s.bhOn = true; s.binary = false;
            Body p = Make(Pulsar); p.axisTilt = 25.0f;
            orbit(p, 34.0f, 0.9f, 0.18f);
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
            pair(a, b, 7.0f, 0.4f);
            break;
        }
        case 3: {   // магнетар
            s.bhOn = false; s.binary = false;
            s.bodies.push_back(Make(Magnetar));
            break;
        }
        case 4: {   // звезда с планетами, без дыры
            s.bhOn = false; s.binary = false;
            Body st = Make(Star); st.mass = 0.3f; st.radius = 3.2f; st.temp = 5600.0f;
            std::snprintf(st.name, sizeof(st.name), u8"Солнце");
            s.bodies.push_back(st);
            Body p1 = Make(Planet); p1.look = 1; p1.radius = 0.6f; p1.axisTilt = 25.0f; std::snprintf(p1.name, sizeof(p1.name), u8"Красная");
            Body p2 = Make(Planet); p2.look = 2; p2.radius = 0.9f; std::snprintf(p2.name, sizeof(p2.name), u8"Голубая");
            Body p3 = Make(Planet); p3.look = 3; p3.radius = 2.0f; p3.mass = 0.01f; p3.axisTilt = 3.0f; p3.period = 12.0f; std::snprintf(p3.name, sizeof(p3.name), u8"Газовый гигант");
            Body p4 = Make(Planet); p4.look = 4; p4.radius = 1.6f; p4.mass = 0.006f; p4.axisTilt = 27.0f; p4.period = 14.0f; std::snprintf(p4.name, sizeof(p4.name), u8"С кольцами");
            orbit(p1, 8.0f, 0.3f, 0.02f); orbit(p2, 13.0f, 2.4f, -0.03f); orbit(p3, 22.0f, 4.4f, 0.04f); orbit(p4, 33.0f, 1.2f, -0.02f);
            break;
        }
        case 5: {   // звёзды у дыры (как S-звёзды у Стрельца A*)
            s.bhOn = true; s.binary = false;
            Body a = Make(Star); a.temp = 22000.0f; a.radius = 1.6f; a.mass = 0.02f; std::snprintf(a.name, sizeof(a.name), u8"Голубая звезда");
            Body b = Make(Star); b.temp = 3600.0f; b.radius = 3.4f; b.mass = 0.03f; std::snprintf(b.name, sizeof(b.name), u8"Красный гигант");
            Body c = Make(WhiteDwarf);
            orbit(a, 30.0f, 0.5f, 0.5f); orbit(b, 52.0f, 3.0f, -0.25f); orbit(c, 40.0f, 4.8f, 0.9f);
            break;
        }
        case 6: {   // белый карлик и звезда
            s.bhOn = false; s.binary = false;
            Body a = Make(Star); a.temp = 4200.0f; a.radius = 3.0f; a.mass = 0.12f;
            Body b = Make(WhiteDwarf); b.mass = 0.09f;
            pair(a, b, 12.0f, 0.0f);
            break;
        }
    }
    for (Body& b : s.bodies) { b.trailN = 0; b.trailHead = 0; }
}

inline const char* LookName(int l) {
    static const char* n[] = {u8"как Луна", u8"как Марс", u8"как Земля", u8"как Юпитер", u8"как Сатурн (кольца)",
                              u8"как Нептун", u8"как Уран", u8"как Венера"};
    return (l >= 0 && l < 8) ? n[l] : "";
}
static const int kLooks = 8;

// Для шейдера: период, вспышка маяка (луч направлен на камеру), запаздывание луча.
inline void PulsarExtra(const Body& b, const float cam[3], float out[4]) {
    out[0] = b.period; out[1] = 0.0f; out[2] = 0.0f; out[3] = 0.0f;
    if (b.type != Pulsar && b.type != Magnetar) return;
    // свет летит со скоростью ~220 единиц за секунду экрана: на расстоянии r ось
    // уже повернулась на Omega * r / c
    out[2] = b.bend * 6.2831853f / std::fmax(b.period, 0.01f) / 220.0f;
    float sp[3], mg[3];
    Axes(b, sp, mg);
    float d[3] = {cam[0] - b.pos[0], cam[1] - b.pos[1], cam[2] - b.pos[2]};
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
    float fast = std::fmin(std::fmax((0.3f - b.period) / 0.2f, 0.0f), 1.0f);
    out[1] = std::exp(-(th / w) * (th / w)) * (1.0f - fast);
}

inline const char* PresetName(int id) {
    static const char* n[] = {u8"Пульсар у дыры", u8"Пульсар", u8"Двойной пульсар", u8"Магнетар",
                              u8"Звезда и планеты", u8"Звёзды у дыры", u8"Белый карлик и звезда"};
    return (id >= 0 && id < 7) ? n[id] : "";
}
static const int kPresets = 7;

} // namespace bodies
