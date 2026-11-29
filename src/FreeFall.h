#pragma once
// Свободное падение камеры по геодезической и часы.
//
// Метрика та же, что у лучей в шейдере: координаты Керра-Шильда (входящие),
// g^{mn} = eta^{mn} - sum_k f_k l_k^m l_k^n, ось вращения - y. Для одной дыры
// это точное решение, для двойной - сумма двух добавок (как в трассировщике).
// Камера - массивная частица: H = 1/2 g^{mn} p_m p_n = -1/2, параметр - собственное время.
//
// Через горизонты входящие координаты Керра-Шильда проходят без особенностей.
// Если камера пересекает плоскость y = 0 внутри кольца (rho < a), знак r меняется:
// это переход во вторую вселенную Керра с r < 0, где масса отталкивает.
// Само кольцо (rho = a, y = 0) - настоящая сингулярность, кривизна там бесконечна.
#include "State.h"
#include "Binary.h"
#include <cmath>

namespace freefall {

struct Hole { double c[3]; double m, a, rsign; };

// Радиус Керра-Шильда точки y относительно дыры (со знаком вселенной).
inline double KSRadius(const double y[3], double a, double rsign) {
    double b = y[0]*y[0] + y[1]*y[1] + y[2]*y[2] - a*a;
    double r2 = 0.5 * (b + std::sqrt(b*b + 4.0*a*a*y[1]*y[1]));
    return rsign * std::sqrt(std::fmax(r2, 1e-30));
}

// f и l (пространственная часть, l_t = -1 у верхнего индекса) для одной дыры.
inline void Term(const Hole& h, const double x[3], double& f, double l[3]) {
    double y[3] = {x[0] - h.c[0], x[1] - h.c[1], x[2] - h.c[2]};
    double r = KSRadius(y, h.a, h.rsign);
    if (std::fabs(r) < 1e-9) r = (r < 0 ? -1e-9 : 1e-9);
    double ir = 1.0 / (r*r + h.a*h.a);
    l[0] = (r*y[0] - h.a*y[2]) * ir;
    l[1] = y[1] / r;
    l[2] = (r*y[2] + h.a*y[0]) * ir;
    f = 2.0 * h.m * r*r*r / (r*r*r*r + h.a*h.a*y[1]*y[1]);
}

struct Holes { Hole h[2]; int n = 1; };

// H(x, p): p = (px, py, pz, pt), сигнатура (+,+,+,-) как в шейдере.
inline double Hamiltonian(const Holes& hs, const double x[3], const double p[4]) {
    double H = p[0]*p[0] + p[1]*p[1] + p[2]*p[2] - p[3]*p[3];
    for (int k = 0; k < hs.n; k++) {
        double f, l[3]; Term(hs.h[k], x, f, l);
        double lp = l[0]*p[0] + l[1]*p[1] + l[2]*p[2] - p[3];
        H -= f * lp * lp;
    }
    return 0.5 * H;
}

// dx/dtau = dH/dp (точно), dp/dtau = -dH/dx (центральные разности, double хватает с запасом).
inline void Deriv(const Holes& hs, const double x[3], const double p[4], double dx[4], double dp[3]) {
    dx[0] = p[0]; dx[1] = p[1]; dx[2] = p[2]; dx[3] = -p[3];
    for (int k = 0; k < hs.n; k++) {
        double f, l[3]; Term(hs.h[k], x, f, l);
        double lp = l[0]*p[0] + l[1]*p[1] + l[2]*p[2] - p[3];
        dx[0] -= f * lp * l[0]; dx[1] -= f * lp * l[1]; dx[2] -= f * lp * l[2];
        dx[3] += f * lp;                       // dt/dtau
    }
    for (int i = 0; i < 3; i++) {
        double xp[3] = {x[0], x[1], x[2]}, xm[3] = {x[0], x[1], x[2]};
        double e = 1e-6 * std::fmax(1.0, std::fabs(x[i]));
        xp[i] += e; xm[i] -= e;
        dp[i] = -(Hamiltonian(hs, xp, p) - Hamiltonian(hs, xm, p)) / (2.0 * e);
    }
}

// g_{mn} V^m V^n для V = (v, vt): l_down = (l, +1).
inline double Norm(const Holes& hs, const double x[3], const double v[3], double vt) {
    double s = v[0]*v[0] + v[1]*v[1] + v[2]*v[2] - vt*vt;
    for (int k = 0; k < hs.n; k++) {
        double f, l[3]; Term(hs.h[k], x, f, l);
        double lv = l[0]*v[0] + l[1]*v[1] + l[2]*v[2] + vt;
        s += f * lv * lv;
    }
    return s;
}

// По пространственной части 4-скорости найти U^t так, чтобы g(U,U) = -1 (в будущее).
inline bool SolveUt(const Holes& hs, const double x[3], const double us[3], double& ut) {
    double F = 0, Bl = 0, Cl = 0;
    for (int k = 0; k < hs.n; k++) {
        double f, l[3]; Term(hs.h[k], x, f, l);
        double lu = l[0]*us[0] + l[1]*us[1] + l[2]*us[2];
        F += f; Bl += f * lu; Cl += f * lu * lu;
    }
    double A = -1.0 + F, B = 2.0 * Bl, C = us[0]*us[0] + us[1]*us[1] + us[2]*us[2] + Cl + 1.0;
    double D = B*B - 4.0*A*C;
    if (D < 0.0) return false;
    double sq = std::sqrt(D);
    // тот же выбор корня, что в шейдере (GetInitialMomentum): ветка, направленная в будущее
    if (std::fabs(A) < 1e-9) ut = -C / B;
    else if (B < 0.0) ut = 2.0 * C / (-B + sq);
    else ut = (-B - sq) / (2.0 * A);
    return ut > 0.0 && std::isfinite(ut);
}

// p_m = g_mn U^n
inline void Lower(const Holes& hs, const double x[3], const double us[3], double ut, double p[4]) {
    p[0] = us[0]; p[1] = us[1]; p[2] = us[2]; p[3] = -ut;
    for (int k = 0; k < hs.n; k++) {
        double f, l[3]; Term(hs.h[k], x, f, l);
        double lu = l[0]*us[0] + l[1]*us[1] + l[2]*us[2] + ut;
        p[0] += f * lu * l[0]; p[1] += f * lu * l[1]; p[2] += f * lu * l[2]; p[3] += f * lu;
    }
}

inline Holes MakeHoles(const SimulationState& s) {
    Holes hs;
    binary::Derived bd = binary::Compute(s);
    double m1 = 0.5 * s.bhSize;
    for (int i = 0; i < 3; i++) hs.h[0].c[i] = s.binary ? bd.r1[i] : 0.0;
    hs.h[0].m = m1; hs.h[0].a = s.spin * m1; hs.h[0].rsign = s.ff.rsign[0];
    hs.n = 1;
    if (s.binary) {
        for (int i = 0; i < 3; i++) hs.h[1].c[i] = bd.r2[i];
        hs.h[1].m = bd.m2; hs.h[1].a = s.bh2Spin * bd.m2; hs.h[1].rsign = s.ff.rsign[1];
        hs.n = 2;
    }
    return hs;
}

// Старт падения из текущей позиции камеры с начальной скоростью v (доли c, по взгляду).
inline void Start(SimulationState& s, const float fwd[3], float speed) {
    auto& ff = s.ff;
    for (int i = 0; i < 3; i++) ff.x[i] = s.camPos[i];
    ff.rsign[0] = s.uniSign; ff.rsign[1] = 1.0;
    Holes hs = MakeHoles(s);
    double us[3] = {fwd[0] * speed, fwd[1] * speed, fwd[2] * speed}, ut = 1.0;
    // внутри эргосферы стоять нельзя: добавляем падение к центру, пока 4-скорость не станет времениподобной
    double c[3] = {hs.h[0].c[0] - ff.x[0], hs.h[0].c[1] - ff.x[1], hs.h[0].c[2] - ff.x[2]};
    double cl = std::sqrt(c[0]*c[0] + c[1]*c[1] + c[2]*c[2]) + 1e-9;
    for (int it = 0; it < 60 && !SolveUt(hs, ff.x, us, ut); it++)
        for (int i = 0; i < 3; i++) us[i] += 0.05 * c[i] / cl;
    Lower(hs, ff.x, us, ut, ff.p);
    ff.active = true;
    ff.hitSingularity = false;
    ff.tau = 0.0; ff.t = 0.0;
    ff.lastR = 1e9; ff.hasEntry = false;
}

// Круговая орбита на текущем радиусе (в плоскости диска, по ходу вращения), если она есть.
inline bool StartOrbit(SimulationState& s) {
    double m = 0.5 * s.bhSize, a = s.spin * m;
    double x = s.camPos[0], z = s.camPos[2];
    double r = std::sqrt(x*x + z*z);
    if (r < 1e-3) return false;
    // прямая круговая орбита Керра: Omega = sqrt(M) / (r^1.5 + a sqrt(M)), существует при r > r_ph
    double om = std::sqrt(m) / (std::pow(r, 1.5) + a * std::sqrt(m));
    s.camPos[1] = 0.0f;
    // в координатах Керра-Шильда на постоянном r угловая скорость та же, что у Бойера-Линдквиста:
    // V = (Omega * (z, 0, -x), 1) - по часовой в xz, как диск; U = V / sqrt(-g(V,V))
    auto& ff = s.ff;
    ff.x[0] = x; ff.x[1] = 0.0; ff.x[2] = z;
    ff.rsign[0] = s.uniSign; ff.rsign[1] = 1.0;
    Holes hs = MakeHoles(s);
    double v[3] = {om * z, 0.0, -om * x};
    double n = Norm(hs, ff.x, v, 1.0);
    if (n >= 0.0) return false;                       // ближе фотонной орбиты круговых орбит нет
    double ut = 1.0 / std::sqrt(-n);
    double us[3] = {v[0] * ut, v[1] * ut, v[2] * ut};
    Lower(hs, ff.x, us, ut, ff.p);
    ff.active = true; ff.hitSingularity = false; ff.tau = 0.0; ff.t = 0.0;
    ff.lastR = 1e9; ff.hasEntry = false;
    return true;
}

struct Readout {
    double r;            // радиус до главной дыры (со знаком вселенной)
    double dtdtau;       // во сколько раз далёкие часы идут быстрее
    double tidal;        // приливное ускорение на длине 1 (в единицах 1/T^2)
    bool canHover;       // можно ли висеть на месте
};

// Знаки r в промежуточной точке шага: если отрезок от начала шага до неё прошёл
// сквозь диск внутри кольца, точка уже во второй вселенной (как GetIntermediateSign в шейдере).
inline Holes SignsAt(const Holes& hs, const double x0[3], const double x[3]) {
    Holes o = hs;
    for (int k = 0; k < hs.n; k++) {
        double ya = x0[1] - hs.h[k].c[1], yb = x[1] - hs.h[k].c[1];
        if (ya * yb >= 0.0) continue;
        double t = ya / (ya - yb);
        double cx = x0[0] + (x[0]-x0[0])*t - hs.h[k].c[0], cz = x0[2] + (x[2]-x0[2])*t - hs.h[k].c[2];
        if (std::sqrt(cx*cx + cz*cz) < hs.h[k].a) o.h[k].rsign = -o.h[k].rsign;
    }
    return o;
}

// Шаг падения за dtReal секунд. timeScale - сколько единиц собственного времени в секунду.
inline void Step(SimulationState& s, float dtReal, float timeScale, const float thrust[3]) {
    auto& ff = s.ff;
    if (!ff.active || ff.hitSingularity) return;
    Holes hs = MakeHoles(s);
    double total = dtReal * timeScale, done = 0.0;
    int guard = 0;
    double hScale = 1.0;   // дробление шага после сбоя
    while (done < total && guard++ < 4000) {
        // шаг ~ доля расстояния до ближайшей сингулярности (до кольца, а не до центра)
        double dmin = 1e9;
        for (int k = 0; k < hs.n; k++) {
            double y[3] = {ff.x[0]-hs.h[k].c[0], ff.x[1]-hs.h[k].c[1], ff.x[2]-hs.h[k].c[2]};
            double rho = std::sqrt(y[0]*y[0] + y[2]*y[2]);
            double dring = std::sqrt(y[1]*y[1] + (rho - hs.h[k].a)*(rho - hs.h[k].a));
            dmin = std::fmin(dmin, std::fmax(dring, 1e-5) / std::fmax(hs.h[k].m, 1e-3));
        }
        double h = std::fmin(total - done, (0.02 * std::pow(dmin, 1.5) + 1e-5) * hScale);
        double x0[3] = {ff.x[0], ff.x[1], ff.x[2]}, p0[4] = {ff.p[0], ff.p[1], ff.p[2], ff.p[3]};
        // RK4 по (x, p_s); p_t сохраняется (метрика не зависит от t)
        double k1x[4], k1p[3], k2x[4], k2p[3], k3x[4], k3p[3], k4x[4], k4p[3], xt[3], pt[4];
        Deriv(hs, x0, p0, k1x, k1p);
        for (int i = 0; i < 3; i++) { xt[i] = x0[i] + 0.5*h*k1x[i]; pt[i] = p0[i] + 0.5*h*k1p[i]; } pt[3] = p0[3];
        Deriv(SignsAt(hs, x0, xt), xt, pt, k2x, k2p);
        for (int i = 0; i < 3; i++) { xt[i] = x0[i] + 0.5*h*k2x[i]; pt[i] = p0[i] + 0.5*h*k2p[i]; }
        Deriv(SignsAt(hs, x0, xt), xt, pt, k3x, k3p);
        for (int i = 0; i < 3; i++) { xt[i] = x0[i] + h*k3x[i]; pt[i] = p0[i] + h*k3p[i]; }
        Deriv(SignsAt(hs, x0, xt), xt, pt, k4x, k4p);
        for (int i = 0; i < 3; i++) {
            ff.x[i] = x0[i] + h/6.0 * (k1x[i] + 2*k2x[i] + 2*k3x[i] + k4x[i]);
            ff.p[i] = p0[i] + h/6.0 * (k1p[i] + 2*k2p[i] + 2*k3p[i] + k4p[i]);
        }
        // Рядом с кольцом кривизна растёт как M/d^3. Если шаг перестал держать массовую
        // оболочку (H заметно ушло от -1/2), значит, мы в самой сингулярности.
        bool breakdown = false;
        {
            Holes hn = SignsAt(hs, x0, ff.x);
            double Hn = Hamiltonian(hn, ff.x, ff.p);
            // входящие координаты вырождаются на выходе из-под горизонта: шаг перестаёт держать H
            if (std::fabs(Hn + 0.5) > 1e-3 || !std::isfinite(Hn)) {
                breakdown = true;
                for (int i = 0; i < 3; i++) { ff.x[i] = x0[i]; ff.p[i] = p0[i]; }
            }
            for (int k = 0; k < hs.n; k++) {
                double y[3] = {ff.x[0]-hs.h[k].c[0], ff.x[1]-hs.h[k].c[1], ff.x[2]-hs.h[k].c[2]};
                double rho = std::sqrt(y[0]*y[0] + y[2]*y[2]);
                double dring = std::sqrt(y[1]*y[1] + (rho - hs.h[k].a)*(rho - hs.h[k].a));
                if (dring < 0.05 * hs.h[k].m && (std::fabs(Hn + 0.5) > 2e-3 || !std::isfinite(Hn))) {
                    for (int i = 0; i < 3; i++) { ff.x[i] = x0[i]; ff.p[i] = p0[i]; s.camPos[i] = (float)x0[i]; }
                    ff.hitSingularity = true; ff.hitHole = k;
                    return;
                }
            }
        }
        double tInc = h/6.0 * (k1x[3] + 2*k2x[3] + 2*k3x[3] + k4x[3]);
        ff.t += tInc;
        ff.tau += h;
        done += h;

        // двигатель: толчок в системе камеры (меняет 4-скорость, потом снова нормируем)
        if (thrust[0] != 0 || thrust[1] != 0 || thrust[2] != 0) {
            double dx[4], dp[3]; Deriv(hs, ff.x, ff.p, dx, dp);
            double us[3] = {dx[0] + thrust[0]*h, dx[1] + thrust[1]*h, dx[2] + thrust[2]*h}, ut;
            if (SolveUt(hs, ff.x, us, ut)) Lower(hs, ff.x, us, ut, ff.p);
        }

        // переход сквозь диск внутри кольца: другая вселенная (r меняет знак)
        for (int k = 0; k < hs.n; k++) {
            double ya = x0[1] - hs.h[k].c[1], yb = ff.x[1] - hs.h[k].c[1];
            if (ya * yb < 0.0) {
                double tcr = ya / (ya - yb);
                double cx = x0[0] + (ff.x[0]-x0[0])*tcr - hs.h[k].c[0], cz = x0[2] + (ff.x[2]-x0[2])*tcr - hs.h[k].c[2];
                if (std::sqrt(cx*cx + cz*cz) < hs.h[k].a) {
                    hs.h[k].rsign = -hs.h[k].rsign;
                    ff.rsign[k] = hs.h[k].rsign;
                    if (k == 0) s.uniSignRequest = (float)ff.rsign[0];
                }
            }
            // упёрлись в кольцо (или в точку r = 0 у дыры без спина)
            double y[3] = {ff.x[0]-hs.h[k].c[0], ff.x[1]-hs.h[k].c[1], ff.x[2]-hs.h[k].c[2]};
            double rho = std::sqrt(y[0]*y[0] + y[2]*y[2]);
            double dring = std::sqrt(y[1]*y[1] + (rho - hs.h[k].a)*(rho - hs.h[k].a));
            if (dring < 2e-4 * hs.h[k].m) { for (int i = 0; i < 3; i++) s.camPos[i] = (float)ff.x[i]; ff.hitSingularity = true; ff.hitHole = k; return; }
        }
        // держим 4-скорость на массовой оболочке g(U,U) = -1, чтобы ошибка шага не копилась
        {
            double dx[4], dp[3]; Deriv(hs, ff.x, ff.p, dx, dp);
            double us[3] = {dx[0], dx[1], dx[2]}, ut;
            if (SolveUt(hs, ff.x, us, ut)) Lower(hs, ff.x, us, ut, ff.p);
        }
        // Вход и выход через горизонты главной дыры.
        {
            double m = hs.h[0].m, a = hs.h[0].a;
            double rp = m + std::sqrt(std::fmax(m*m - a*a, 0.0)), rm = m - std::sqrt(std::fmax(m*m - a*a, 0.0));
            double y[3] = {ff.x[0]-hs.h[0].c[0], ff.x[1]-hs.h[0].c[1], ff.x[2]-hs.h[0].c[2]};
            double r = KSRadius(y, a, hs.h[0].rsign);
            // запоминаем, как камера шла внутрь - снаружи эргосферы (2M на экваторе),
            // иначе обращённая скорость там не может быть времениподобной
            if (r > 0 && ff.lastR > 2.4 * m && r <= 2.4 * m) {
                for (int i = 0; i < 3; i++) ff.entryX[i] = ff.x[i];
                for (int i = 0; i < 4; i++) ff.entryP[i] = ff.p[i];
                ff.hasEntry = true;
            }
            // Изнутри к внутреннему горизонту: это выход через белую дыру в следующую вселенную.
            // Входящие координаты Керра-Шильда здесь вырождаются, поэтому используем симметрию
            // решения: выход - это вход с обращённым временем, (t, phi) -> (-t, -phi). Радиальная
            // и полярная скорости меняют знак, азимутальная остаётся.
            double dtd = 0.0, rAhead = r;
            {
                double dx[4], dp[3]; Deriv(hs, ff.x, ff.p, dx, dp); dtd = dx[3];
                double sp = std::sqrt(dx[0]*dx[0] + dx[1]*dx[1] + dx[2]*dx[2]) + 1e-12;
                double e = 1e-5 / sp;
                double ya[3] = {y[0] + dx[0]*e, y[1] + dx[1]*e, y[2] + dx[2]*e};
                rAhead = KSRadius(ya, a, hs.h[0].rsign);
            }
            // наружу ли движется камера (по её 4-скорости, а не по прошлому шагу)
            bool outward = r > 0 && r < rp && rAhead > r;
            if (breakdown && !(outward && ff.hasEntry)) {
                // сбой не на выходе: откатываем шаг и пробуем мельче
                ff.t -= tInc; ff.tau -= h; done -= h;
                hScale *= 0.25;
                if (hScale < 1e-5) {   // даже крошечный шаг не держит - это сингулярность
                    for (int i = 0; i < 3; i++) s.camPos[i] = (float)ff.x[i];
                    ff.hitSingularity = true; return;
                }
                continue;
            }
            hScale = std::fmin(1.0, hScale * 2.0);
            if (outward && ff.hasEntry && (r >= 0.85 * rm || dtd > 30.0 || breakdown)) {
                double ex[3] = {ff.entryX[0], ff.entryX[1], ff.entryX[2]};
                double dx[4], dp[3]; Deriv(hs, ex, ff.entryP, dx, dp);
                double u[3] = {dx[0], dx[1], dx[2]};
                double c[3] = {ex[0]-hs.h[0].c[0], ex[1]-hs.h[0].c[1], ex[2]-hs.h[0].c[2]};
                double cl = std::sqrt(c[0]*c[0] + c[1]*c[1] + c[2]*c[2]);
                double rh[3] = {c[0]/cl, c[1]/cl, c[2]/cl};
                double ph[3] = {c[2], 0.0, -c[0]};                    // по ходу вращения
                double pl = std::sqrt(ph[0]*ph[0] + ph[2]*ph[2]) + 1e-12;
                for (double& q : ph) q /= pl;
                double ur = u[0]*rh[0] + u[1]*rh[1] + u[2]*rh[2];
                double uph = u[0]*ph[0] + u[2]*ph[2];
                double uth[3] = {u[0] - ur*rh[0] - uph*ph[0], u[1] - ur*rh[1], u[2] - ur*rh[2] - uph*ph[2]};
                double us[3];
                for (int i = 0; i < 3; i++) us[i] = -ur*rh[i] + uph*ph[i] - uth[i];
                double ut;
                if (SolveUt(hs, ex, us, ut)) {
                    for (int i = 0; i < 3; i++) ff.x[i] = ex[i];
                    Lower(hs, ex, us, ut, ff.p);
                    ff.universe++;
                    ff.whiteHoleTimer = 5.0f;
                    r = KSRadius(c, a, hs.h[0].rsign);
                }
            }
            ff.lastR = r;
        }
        if (!std::isfinite(ff.x[0]) || !std::isfinite(ff.p[3])) {
            ff.hitSingularity = true; return;
        }
    }
    for (int i = 0; i < 3; i++) s.camPos[i] = (float)ff.x[i];
}

// Показания приборов в текущей точке.
inline Readout Read(const SimulationState& s) {
    Readout o{};
    Holes hs = MakeHoles(s);
    double x[3] = {s.camPos[0], s.camPos[1], s.camPos[2]};
    if (s.ff.active) for (int i = 0; i < 3; i++) x[i] = s.ff.x[i];
    double y[3] = {x[0]-hs.h[0].c[0], x[1]-hs.h[0].c[1], x[2]-hs.h[0].c[2]};
    o.r = KSRadius(y, hs.h[0].a, hs.h[0].rsign);
    if (s.ff.active) {
        double dx[4], dp[3]; Deriv(hs, x, s.ff.p, dx, dp);
        o.dtdtau = dx[3];
        o.canHover = true;
    } else {
        // неподвижный наблюдатель: dt/dtau = 1/sqrt(-g_tt), g_tt = -1 + sum f
        double F = 0;
        for (int k = 0; k < hs.n; k++) { double f, l[3]; Term(hs.h[k], x, f, l); F += f; }
        o.canHover = F < 1.0;
        o.dtdtau = o.canHover ? 1.0 / std::sqrt(1.0 - F) : 0.0;
    }
    // приливное растяжение вдоль радиуса ~ 2M/r^3 (у кольца растёт без предела)
    double rho = std::sqrt(y[0]*y[0] + y[2]*y[2]);
    double dring = std::sqrt(y[1]*y[1] + (rho - hs.h[0].a)*(rho - hs.h[0].a));
    // у дыры со спином кривизна растёт к кольцу, а не к центру: берём меньшее из r и расстояния до кольца
    double reff = std::fmax(std::fmin(std::fabs(o.r), dring), 1e-6);
    o.tidal = 2.0 * hs.h[0].m / (reff * reff * reff);
    return o;
}

} // namespace freefall
