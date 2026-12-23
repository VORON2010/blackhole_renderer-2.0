#pragma once
// Приливное разрушение звезды (TDE). Звезда падает на дыру по параболе, у перицентра
// приливные силы рвут её: вещество "вмораживается" с разбросом энергии по длине
// звезды (внутренняя половина связана с дырой, внешняя улетает). Дальше каждый кусок
// газа летит сам по себе в псевдоньютоновом потенциале Пачинского-Виты (он даёт
// поворот перицентра, отсюда петля, как у настоящего TDE). Вернувшись к перицентру,
// газ бьётся сам о себя и теряет вытянутость орбиты - закручивается в кольцо,
// ложится в плоскость диска и уходит внутрь.
// Единицы как в шейдере: G = c = 1, масса дыры M = 0.5 * bhSize.
#include "State.h"
#include <cmath>
#include <vector>
#include <cstdio>

namespace tde {

constexpr int N = 512;        // кусков газа вдоль струи
constexpr int CHUNK = 8;      // для отсечения в шейдере: шар на каждые 8 отрезков
constexpr int NCH = N / CHUNK;

struct Piece {
    double x[3], v[3];
    float m;          // доля массы (по толщине звезды)
    float w;          // толщина струи
    float T;          // температура
    bool alive = true;
    bool shocked = false;
    float shockAge = 0.0f;   // сколько времени прошло после удара: газ уходит из струи в кольцо
    int peri = 0;
    double lastVr = -1;
    float xi = 0.0f;         // место в звезде вдоль оси к дыре (-1..1)
    bool free = true;        // уже сорван со звезды и летит сам
    double lead = -1.0;      // сорван посреди шага: сколько времени ему осталось лететь в этом шаге
    bool skipPeri = false;   // сорван до перицентра: первый проход - не удар
};

struct Sim {
    bool active = false;
    bool disrupted = false;
    double t = 0, tDis = 0;
    double sx[3], sv[3];      // центр звезды
    double rT = 15, rP = 11, Rstar = 3;
    float stretch = 1.0f;     // вытянутость звезды
    float ghostR = 3.0f;      // радиус остатка звезды
    double L0 = 3.0;          // полудлина звезды в начале разрыва
    double tRel = 60.0;       // за сколько звезда разрывается целиком
    float relF = 0.0f;        // доля разрыва 0..1
    float core = 1.0f;        // какая часть звезды ещё цела
    float axis[3] = {1, 0, 0};
    float starFade = 1.0f;    // звезда растворяется в струе
    float streamFade = 0.0f;
    float feed = 0.0f;
    int aliveBound = 0;
    std::vector<Piece> p;
    // данные для текстуры шейдера: 4 строки по N
    float tex[4][N][4];
    float sup[8][4];          // шары на каждые 64 отрезка (первый уровень отсечения)
    // кольцо из газа, ударившегося сам о себя: плотность по радиусу (RB корзин от R0 до R1)
    static constexpr int RB = 32;
    float ring[RB] = {};
    float ringT[RB] = {};     // средняя температура в корзине
    float ringR0 = 2.0f, ringR1 = 40.0f;
};

inline Sim& G() { static Sim s; return s; }

inline double Len(const double* a) { return std::sqrt(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]); }

// Пачинский-Вита: a = -M / (r - 2M)^2, у 2M перицентр поворачивается как в ОТО
inline void Acc(double M, const double* x, double* a) {
    double r = Len(x);
    double k = -M / ((r - 2.0 * M) * (r - 2.0 * M) * r);
    for (int i = 0; i < 3; i++) a[i] = k * x[i];
}

inline void Leap(double M, double* x, double* v, double h) {
    double a[3]; Acc(M, x, a);
    for (int i = 0; i < 3; i++) v[i] += 0.5 * h * a[i];
    for (int i = 0; i < 3; i++) x[i] += h * v[i];
    Acc(M, x, a);
    for (int i = 0; i < 3; i++) v[i] += 0.5 * h * a[i];
}

inline double StepH(double M, double r) {
    return std::fmin(0.02 * std::pow(std::fmax(r - 2.0 * M, 0.3), 1.5) / std::sqrt(M), 3.0);
}

inline void Start(const SimulationState& s) {
    Sim& g = G();
    g = Sim();
    g.active = true;
    double M = 0.5 * s.bhSize;
    g.Rstar = s.tdeStarR * s.bhSize;
    g.ghostR = (float)g.Rstar;
    g.rT = s.tdeTidalR * s.bhSize;
    g.rP = g.rT / std::fmax(s.tdeBeta, 1.0f);
    // парабола с перицентром rP; начинаем с r0 на входящей ветви
    double p = 2.0 * g.rP, r0 = s.tdeStartR * s.bhSize;
    double f = -std::acos(std::fmin(std::fmax(p / r0 - 1.0, -1.0), 1.0));
    double r = p / (1.0 + std::cos(f));
    double k = std::sqrt(M / p);
    double vr = k * std::sin(f), vt = k * (1.0 + std::cos(f));
    double P0[3] = {r * std::cos(f), r * std::sin(f), 0};
    double V0[3] = {vr * std::cos(f) - vt * std::sin(f), vr * std::sin(f) + vt * std::cos(f), 0};
    // плоскость орбиты: u = x, w = -z (момент вдоль +y, как у диска), наклон вокруг x, поворот вокруг y
    double inc = s.tdeIncl * 3.14159265 / 180.0, om = s.tdeOmega * 3.14159265 / 180.0;
    auto place = [&](const double* q, double* out) {
        double X = q[0], Y = 0.0, Z = -q[1];
        double Y2 = Y * std::cos(inc) - Z * std::sin(inc), Z2 = Y * std::sin(inc) + Z * std::cos(inc);
        out[0] = X * std::cos(om) + Z2 * std::sin(om);
        out[1] = Y2;
        out[2] = -X * std::sin(om) + Z2 * std::cos(om);
    };
    place(P0, g.sx); place(V0, g.sv);
}

// Разрыв не мгновенный: звезда летит дальше по орбите, а куски газа сходят с её
// концов по очереди (сначала ближний к дыре и дальний края, потом середина).
// Каждый сорванный кусок уносит скорость и место, где его сорвало, - отсюда разброс
// энергии по длине струи. Остаток звезды худеет и вытягивается.
inline void Disrupt(const SimulationState& s) {
    Sim& g = G();
    g.disrupted = true; g.tDis = g.t;
    g.L0 = g.Rstar * g.stretch;
    g.tRel = s.tdeMode == 0 ? 220.0 : 45.0;
    g.relF = 0.0f; g.core = 1.0f;
    double r = Len(g.sx);
    double n[3] = {g.sx[0] / r, g.sx[1] / r, g.sx[2] / r};   // от дыры к звезде
    g.p.resize(N);
    for (int i = 0; i < N; i++) {
        double xi = -1.0 + 2.0 * (i + 0.5) / N;               // -1 ближе к дыре
        Piece& q = g.p[i];
        for (int c = 0; c < 3; c++) { q.x[c] = g.sx[c] + n[c] * xi * g.L0; q.v[c] = g.sv[c]; }
        q.xi = (float)xi;
        q.free = false;
        q.m = (float)(1.0 - xi * xi);
        q.w = (float)(g.Rstar * 0.42 * std::sqrt(std::fmax(q.m, 0.04)));
        q.T = s.starTemp * 1.02f;
        q.lastVr = 1.0;
    }
}

inline void Advance(SimulationState& s, double dtSim) {
    Sim& g = G();
    if (!g.active) return;
    double M = 0.5 * s.bhSize;
    double rDie = std::fmax(2.3 * s.bhSize, 1.5);
    int sub = (int)std::ceil(dtSim / 1.0);
    double hFrame = dtSim / sub;
    for (int k = 0; k < sub; k++) {
        g.t += hFrame;
        if (!g.disrupted) {
            double r = Len(g.sx);
            double vr = (g.sx[0]*g.sv[0] + g.sx[1]*g.sv[1] + g.sx[2]*g.sv[2]) / r;
            // приливное вытягивание к дыре растёт как (rT/r)^3
            g.stretch = (float)(1.0 + 0.35 * std::pow(std::fmin(g.rT / r, 2.0), 3.0) * (r < 2.5 * g.rT ? 1.0 : 0.0));
            for (int c = 0; c < 3; c++) g.axis[c] = (float)(g.sx[c] / r);
            // кино: рвать начинает ещё на подлёте и долго; реализм: у самого перицентра
            double startR = (s.tdeMode == 0 ? 1.6 : 1.0) * g.rT;
            if (r < startR || (vr >= 0.0 && r < 1.5 * g.rT)) { Disrupt(s); continue; }
            double t = 0;
            while (t < hFrame) {
                double h = std::fmin(StepH(M, Len(g.sx)), hFrame - t);
                Leap(M, g.sx, g.sv, h); t += h;
            }
            continue;
        }
        if (g.relF < 1.0f) {
            // остаток звезды летит по орбите как целое
            double t = 0;
            double px[3], pv[3], pa[3], pCore = g.core, pL = g.L0 * (1.0 + 1.6 * g.relF);
            for (int c = 0; c < 3; c++) { px[c] = g.sx[c]; pv[c] = g.sv[c]; pa[c] = g.axis[c]; }
            while (t < hFrame) {
                double h = std::fmin(StepH(M, Len(g.sx)), hFrame - t);
                Leap(M, g.sx, g.sv, h); t += h;
            }
            double r = Len(g.sx);
            double vr = (g.sx[0]*g.sv[0] + g.sx[1]*g.sv[1] + g.sx[2]*g.sv[2]) / r;
            for (int c = 0; c < 3; c++) g.axis[c] = (float)(g.sx[c] / r);
            double f = std::fmin(1.0, (g.t - g.tDis) / g.tRel);
            g.relF = (float)f;
            // начинает медленно, заканчивает ровно: если к концу замедляться, середина звезды
            // сходит редкими кусками и в струе остаётся прорезь
            g.core = (float)(1.0 - f * f * (2.0 - f));
            double Lcur = g.L0 * (1.0 + 1.6 * f);                 // пока рвётся, звезда вытягивается
            for (auto& q : g.p) {
                if (q.free || !q.alive) continue;
                if (std::fabs(q.xi) > g.core) {
                    q.free = true;
                    q.skipPeri = vr < 0.0;
                    q.lastVr = vr;
                    // точный момент срыва внутри шага: иначе куски сходят пачками и струя в «рёбрах»
                    double u = pCore > g.core ? std::fmin(std::fmax((pCore - std::fabs(q.xi)) / (pCore - g.core), 0.0), 1.0) : 1.0;
                    double Lu = pL + (Lcur - pL) * u;
                    for (int c = 0; c < 3; c++) {
                        q.x[c] = px[c] + (g.sx[c] - px[c]) * u + (pa[c] + (g.axis[c] - pa[c]) * u) * q.xi * Lu;
                        q.v[c] = pv[c] + (g.sv[c] - pv[c]) * u;
                    }
                    q.lead = (1.0 - u) * hFrame;
                } else {
                    for (int c = 0; c < 3; c++) { q.x[c] = g.sx[c] + g.axis[c] * q.xi * Lcur; q.v[c] = g.sv[c]; }
                }
            }
            float cr = std::fmax(g.core, 1e-3f);
            g.ghostR = (float)(g.Rstar * std::pow(cr, 0.4));
            g.stretch = (float)std::fmax(cr * Lcur / g.ghostR, 1.0);
            g.starFade = (float)std::fmin(1.0, cr / 0.12);
        }
        for (auto& q : g.p) {
            if (!q.alive || !q.free) continue;
            double t = q.lead >= 0.0 ? hFrame - q.lead : 0.0;
            q.lead = -1.0;
            while (t < hFrame && q.alive) {
                double r = Len(q.x);
                double h = std::fmin(StepH(M, r), hFrame - t);
                Leap(M, q.x, q.v, h); t += h;
                r = Len(q.x);
                double vr = (q.x[0]*q.v[0] + q.x[1]*q.v[1] + q.x[2]*q.v[2]) / r;
                if (q.lastVr < 0.0 && vr >= 0.0) {
                    if (q.skipPeri) q.skipPeri = false;              // первый проход у дыры - ещё не удар
                    else { q.peri++; q.shocked = true; }
                }
                if (q.shocked) q.shockAge += (float)h;
                q.lastVr = vr;
                if (q.shocked) {
                    // Удар о встречный поток: скорость тянется к круговой в плоскости диска
                    // (момент наклоняется к +y), плюс медленный снос внутрь.
                    double Lm[3] = {q.x[1]*q.v[2] - q.x[2]*q.v[1], q.x[2]*q.v[0] - q.x[0]*q.v[2], q.x[0]*q.v[1] - q.x[1]*q.v[0]};
                    double ll = Len(Lm); if (ll < 1e-9) { Lm[1] = 1; ll = 1; }
                    double al = std::fmin(1.0, 0.0015 * h * s.tdeCirc);
                    double Ln[3] = {Lm[0]/ll*(1-al), Lm[1]/ll*(1-al) + al, Lm[2]/ll*(1-al)};
                    double ln = Len(Ln);
                    double rh[3] = {q.x[0]/r, q.x[1]/r, q.x[2]/r};
                    double tt[3] = {Ln[1]*rh[2] - Ln[2]*rh[1], Ln[2]*rh[0] - Ln[0]*rh[2], Ln[0]*rh[1] - Ln[1]*rh[0]};
                    double tl = Len(tt); if (tl < 1e-9) tl = 1;
                    double vc = std::sqrt(M * r) / (r - 2.0 * M);
                    double Torb = 6.2831853 * r / vc;
                    double rate = std::fmin(1.0, h / (0.9 * Torb) * s.tdeCirc);
                    for (int c = 0; c < 3; c++) {
                        // радиус круговой орбиты с тем же моментом ~ 2 rP: дальше газ сносит быстрее
                        double rc = 2.0 * g.rP;
                        double inflow = 0.025 + 0.12 * std::fmax(0.0, (r - rc) / r);
                        double target = vc * tt[c] / tl - inflow * s.tdeCirc * vc * rh[c];
                        q.v[c] += (target - q.v[c]) * rate;
                    }
                    // газ греется и распухает
                    float Tt = (float)std::fmin(std::fmax(9500.0 * std::pow(10.0 / r, 0.7), 5200.0), 20000.0);
                    q.T += (Tt - q.T) * (float)std::fmin(1.0, h / 150.0);
                    float wt = (float)(0.25 + 0.025 * r) * (float)s.bhSize;
                    q.w += (wt - q.w) * (float)std::fmin(1.0, h / 300.0);
                    // в плоскость диска: гасим отклонение по y
                    q.x[1] *= std::fmax(0.0, 1.0 - 0.0008 * h * s.tdeCirc);
                }
                if (r < rDie) { q.alive = false; g.feed = std::fmin(1.0f, g.feed + q.m * 0.004f); }
                if (r > 480.0) q.alive = false;
            }
            if (!q.shocked && q.free) {
                // струя вытягивается и тоньшает
                float wt = (float)(std::fmax(g.Rstar * 0.27 * std::sqrt(std::fmax(q.m, 0.04)), 0.42 * s.bhSize) + 0.012 * std::fmin(Len(q.x), 160.0));
                q.w += (wt - q.w) * (float)std::fmin(1.0, hFrame / 400.0);
            }
        }
    }
    if (g.disrupted) {
        double age = g.t - g.tDis;
        g.streamFade = (float)std::fmin(1.0, age / 8.0);
        if (g.relF >= 1.0f) g.starFade = 0.0f;
    }
    g.aliveBound = 0;
    for (auto& q : g.p) if (q.alive && Len(q.x) < 200) g.aliveBound++;
    if (g.disrupted && g.aliveBound == 0 && g.t - g.tDis > 200) g.active = false;
}

// Заполнить текстуру для шейдера.
// строка 0: позиция, толщина (минус - отрезок к следующему рвётся, 0 - газа нет)
// строка 1: скорость, температура
// строка 2: плотность (масса на длину), метка вещества
// строка 3: шары отсечения по 16 отрезков (центр, радиус; 0 - пусто)
inline void Pack() {
    Sim& g = G();
    for (int r = 0; r < 4; r++) for (int i = 0; i < N; i++) for (int c = 0; c < 4; c++) g.tex[r][i][c] = 0.0f;
    for (int k = 0; k < 8; k++) for (int c = 0; c < 4; c++) g.sup[k][c] = 0.0f;
    for (int k = 0; k < Sim::RB; k++) g.ring[k] = 0.0f;
    if (!g.disrupted) return;
    double spacing0 = 2.0 * g.Rstar * 1.5 / N;
    // поздний хвост, падающий назад, со временем редеет (темп падения ~ t^-5/3) -
    // плавно гасим его, а не оставляем висящей ниткой
    double ageP = g.t - g.tDis;
    float late = ageP > 1100.0 ? (float)std::exp(-(ageP - 1100.0) / 1300.0) : 1.0f;
    for (int i = 0; i < N; i++) {
        const Piece& q = g.p[i];
        if (!q.alive) continue;
        for (int c = 0; c < 3; c++) { g.tex[0][i][c] = (float)q.x[c]; g.tex[1][i][c] = (float)q.v[c]; }
        float w = q.w;
        bool link = false;
        double sp = 1e9;
        if (i + 1 < N && g.p[i + 1].alive) {
            const Piece& n = g.p[i + 1];
            double d[3] = {n.x[0] - q.x[0], n.x[1] - q.x[1], n.x[2] - q.x[2]};
            sp = Len(d);
            double rmin = std::fmin(Len(q.x), Len(n.x));
            // слишком далёкие соседи не соединяем - иначе хорда прошла бы через дыру
            link = sp < 8.0 * (q.w + n.w) && sp < 0.8 * rmin;
        }
        // после удара кусок плавно уходит из струи в кольцо
        float keep = q.shocked ? (float)std::exp(-q.shockAge / 120.0) : 1.0f;
        if (keep < 0.03f) link = false;
        if (i + 1 < N && g.p[i + 1].shocked && std::exp(-g.p[i + 1].shockAge / 120.0) < 0.03) link = false;
        g.tex[0][i][3] = link ? w : -w;
        g.tex[1][i][3] = q.T;
        double sig = q.m * spacing0 / std::fmax(sp < 1e8 ? sp : spacing0, spacing0 * 0.5);
        // глазу нужна видимая струя и после растяжения: плотность в слабой степени
        // в кольце газ размазан по многим виткам - там он прозрачнее
        // газ, ещё не сорванный со звезды, внутри неё: не рисуем, только держим связь,
        // чтобы струя выходила из поверхности, а не обрывалась
        g.tex[2][i][0] = (float)std::fmin(std::fmax(std::pow(sig, 0.24), 0.45), 1.0) * keep * late * (q.free ? 1.0f : 0.0f);
        g.tex[2][i][1] = (float)i / N;
        // сколько газ уже «диск»: после удара о себя он ложится в кольцо и берёт цвет
        // диска; свежесорванный - ещё вещество звезды
        g.tex[2][i][2] = q.shocked ? (float)std::fmin(1.0, 0.3 + q.shockAge / 150.0) : 0.0f;
    }
    // Сглаживание вдоль каждой целой цепочки: место, толщина, температура и плотность.
    // Без него видны стыки отдельных кусков.
    for (int i = 0; i < N;) {
        if (!g.p[i].alive) { i++; continue; }
        int e = i;
        while (e + 1 < N && g.tex[0][e][3] > 0.0f) e++;
        if (e - i >= 3) {
            auto smooth = [&](int row, int c, int passes) {
                for (int pass = 0; pass < passes; pass++) {
                    float prev = g.tex[row][i][c];
                    for (int k = i + 1; k < e; k++) {
                        float cur = g.tex[row][k][c];
                        g.tex[row][k][c] = 0.25f * prev + 0.5f * cur + 0.25f * g.tex[row][k + 1][c];
                        prev = cur;
                    }
                }
            };
            float last = g.tex[0][e][3];
            g.tex[0][e][3] = std::fabs(last);
            for (int c = 0; c < 4; c++) smooth(0, c, 8);
            g.tex[0][e][3] = last;
            smooth(1, 3, 8); smooth(2, 0, 24);
        }
        i = e + 1;
    }
    // Концы струи у разрывов сходят на нет: тоньше и прозрачнее за ~10 кусков,
    // иначе обрыв выглядел тупым торцом трубы.
    {
        int i = 0;
        while (i < N) {
            if (!g.p[i].alive) { i++; continue; }
            int e = i;
            while (e + 1 < N && g.tex[0][e][3] > 0.0f) e++;   // цепочка i..e
            for (int k = i; k <= e; k++) {
                float d = (float)((k - i) < (e - k) ? (k - i) : (e - k));
                float tp = d >= 10.0f ? 1.0f : d / 10.0f;
                tp = tp * tp * (3.0f - 2.0f * tp);
                g.tex[2][k][0] *= tp;
                g.tex[0][k][3] *= 0.35f + 0.65f * tp;
            }
            i = e + 1;
        }
    }
    {
        // профиль кольца: масса ударившегося газа по радиусу, сглаженная
        float acc[Sim::RB] = {}, tw[Sim::RB] = {};
        float dr = (g.ringR1 - g.ringR0) / Sim::RB;
        for (const Piece& q : g.p) {
            if (!q.alive || !q.shocked) continue;
            float ww = q.m * (1.0f - (float)std::exp(-q.shockAge / 120.0));
            float r = (float)Len(q.x);
            float b = (r - g.ringR0) / dr - 0.5f;
            int b0 = (int)std::floor(b); float f = b - b0;
            for (int k = -1; k <= 2; k++) {
                int bi = b0 + k; if (bi < 0 || bi >= Sim::RB) continue;
                float x = std::fabs(b - bi);
                float wk = std::fmax(0.0f, 1.0f - x / 1.5f);   // размазываем на 1.5 корзины
                acc[bi] += ww * wk; tw[bi] += ww * wk * q.T;
            }
            (void)f;
        }
        for (int pass = 0; pass < 2; pass++) {   // сглаживание 1-2-1, чтобы не было ступенек
            float a2[Sim::RB], t2[Sim::RB];
            for (int k = 0; k < Sim::RB; k++) {
                float l = acc[k > 0 ? k - 1 : 0], r2 = acc[k < Sim::RB - 1 ? k + 1 : k];
                float lt = tw[k > 0 ? k - 1 : 0], rt = tw[k < Sim::RB - 1 ? k + 1 : k];
                a2[k] = 0.25f * l + 0.5f * acc[k] + 0.25f * r2; t2[k] = 0.25f * lt + 0.5f * tw[k] + 0.25f * rt;
            }
            for (int k = 0; k < Sim::RB; k++) { acc[k] = a2[k]; tw[k] = t2[k]; }
        }
        for (int k = 0; k < Sim::RB; k++) {
            float rc = g.ringR0 + (k + 0.5f) * dr;
            // дальний газ ещё на вытянутых орбитах и редкий - там кольцо бледнее
            acc[k] *= (float)std::exp(-std::fmax(0.0, rc - 1.8 * g.rP) / 5.0);
            g.ring[k] = acc[k] / (6.2831853f * rc * dr) * 220.0f / N * 50.0f;
            g.ringT[k] = acc[k] > 1e-6f ? tw[k] / acc[k] : 6000.0f;
        }
    }
    // В шар идут только живые отрезки (оба конца): разорванная связь и газ, ушедший
    // в кольцо, раньше раздували шары на полнеба, и каждый луч перебирал всю струю.
    auto addSeg = [&](int i, float* mn, float* mx) -> bool {
        if (i + 1 >= N || g.tex[0][i][3] <= 0.0f) return false;
        for (int e = 0; e < 2; e++) {
            float w = std::fabs(g.tex[0][i + e][3]) * 3.2f;
            for (int c = 0; c < 3; c++) { mn[c] = std::fmin(mn[c], g.tex[0][i + e][c] - w); mx[c] = std::fmax(mx[c], g.tex[0][i + e][c] + w); }
        }
        return true;
    };
    auto sphere = [&](int from, int count, float* out) {
        float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f}; bool any = false;
        for (int j = 0; j < count && from + j < N; j++) any |= addSeg(from + j, mn, mx);
        for (int c = 0; c < 4; c++) out[c] = 0.0f;
        if (!any) return;
        for (int c = 0; c < 3; c++) out[c] = 0.5f * (mn[c] + mx[c]);
        out[3] = 0.5f * std::sqrt((mx[0]-mn[0])*(mx[0]-mn[0]) + (mx[1]-mn[1])*(mx[1]-mn[1]) + (mx[2]-mn[2])*(mx[2]-mn[2]));
    };
    for (int k = 0; k < 8; k++) sphere(k * 64, 64, g.sup[k]);
    for (int ch = 0; ch < NCH; ch++) {
        float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f}; bool any = false;
        for (int j = 0; j < CHUNK; j++) any |= addSeg(ch * CHUNK + j, mn, mx);
        for (int c = 0; c < 4; c++) g.tex[3][ch][c] = 0.0f;
        for (int c = 0; c < 4; c++) { g.tex[3][64 + 2 * ch][c] = 0.0f; g.tex[3][65 + 2 * ch][c] = 0.0f; }
        // Капсула вокруг куска: отрезок от первой до последней точки и радиус, в который
        // влезают все точки вместе с трубкой. Отсекает точнее шара у длинной тонкой струи.
        if (any) {
            int f = -1, l = -1;
            for (int j = 0; j < CHUNK; j++) if (ch * CHUNK + j + 1 < N && g.tex[0][ch * CHUNK + j][3] > 0.0f) { if (f < 0) f = ch * CHUNK + j; l = ch * CHUNK + j + 1; }
            const float* A = g.tex[0][f]; const float* B = g.tex[0][l];
            float ab[3] = {B[0]-A[0], B[1]-A[1], B[2]-A[2]};
            float L2 = ab[0]*ab[0] + ab[1]*ab[1] + ab[2]*ab[2];
            float rad = 0.0f;
            for (int i = f; i <= l; i++) {
                const float* p = g.tex[0][i];
                float ap[3] = {p[0]-A[0], p[1]-A[1], p[2]-A[2]};
                float t = L2 > 1e-12f ? std::fmin(std::fmax((ap[0]*ab[0] + ap[1]*ab[1] + ap[2]*ab[2]) / L2, 0.0f), 1.0f) : 0.0f;
                float d[3] = {ap[0]-ab[0]*t, ap[1]-ab[1]*t, ap[2]-ab[2]*t};
                rad = std::fmax(rad, std::sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]) + 3.2f * std::fabs(p[3]));
            }
            for (int c = 0; c < 3; c++) { g.tex[3][64 + 2 * ch][c] = A[c]; g.tex[3][65 + 2 * ch][c] = B[c]; }
            g.tex[3][64 + 2 * ch][3] = rad;
        }
        if (!any) continue;
        for (int c = 0; c < 3; c++) g.tex[3][ch][c] = 0.5f * (mn[c] + mx[c]);
        g.tex[3][ch][3] = 0.5f * std::sqrt((mx[0]-mn[0])*(mx[0]-mn[0]) + (mx[1]-mn[1])*(mx[1]-mn[1]) + (mx[2]-mn[2])*(mx[2]-mn[2]));
    }
}

// Кадр: шаг симуляции. Время TDE идёт своим темпом (tdeSpeed ед. M в секунду).
inline void Step(SimulationState& s, float dt) {
    Sim& g = G();
    if (s.tdeRequest) {
        s.tdeRequest = false;
        s.tdeCount++;
        if (s.starRandomColor) {
            // от красных карликов до голубых звёзд
            const float K[7] = {3100.0f, 3800.0f, 4700.0f, 5600.0f, 6600.0f, 8500.0f, 14000.0f};
            s.starTemp = K[(s.tdeCount * 3 + (int)std::fmod(s.tdeOmega + 180.0f, 7.0f)) % 7];
        }
        Start(s);
        if (s.tdeSkip > 0.0f) {
            Advance(s, s.tdeSkip); s.tdeSkip = 0.0f;
            int bound = 0, sh = 0, alive = 0; double rmin = 1e9, rmax = 0;
            for (auto& q : g.p) if (q.alive) { alive++; if (q.shocked) sh++; double r = Len(q.x); if (r < 200) bound++; rmin = std::fmin(rmin, r); rmax = std::fmax(rmax, r); }
            std::fprintf(stderr, "tde t %.0f disrupted %d alive %d near %d shocked %d r %.1f..%.1f\n", g.t, (int)g.disrupted, alive, bound, sh, rmin, rmax);
        }
    }
    if (!s.tdeOn) { g.active = false; return; }
    // В кино время у самого события тянется: подлёт и разрыв медленнее, потом разгон
    double k = 1.0;
    if (s.tdeMode == 0 && g.active) {
        if (!g.disrupted) {
            double r = Len(g.sx);
            k = r < 2.5 * g.rT ? 0.4 + 0.6 * std::fmin(1.0, (r - 1.6 * g.rT) / (0.9 * g.rT)) : 1.0;
            k = std::fmax(k, 0.4);
        } else if (g.relF < 1.0f) k = 0.4;
        else k = std::fmin(1.0, 0.4 + (g.t - g.tDis - g.tRel) / 400.0);
    }
    Advance(s, (double)dt * s.tdeSpeed * k);
    s.feed = std::fmax(s.feed, g.feed);
    Pack();
}

} // namespace tde
