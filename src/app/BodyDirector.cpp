#include "BodyDirector.h"
#include "Bodies.h"
#include <iostream>
#include <cmath>
#include <algorithm>

void BodyDirector::HandleRequests() {
    if (state.bodyPresetRequest >= 0) {
        bodies::Preset(state, state.bodyPresetRequest);
        // кольца J1407b - сразу к планете, остальное - вся сцена
        if (!opt.shotCam) state.bodyViewRequest = state.bodyPresetRequest == 8 ? 1 : 100;
        if (state.bodyPresetView >= 0) { state.bodyViewRequest = state.bodyPresetView; state.bodyPresetView = -1; }
        state.bodyPresetRequest = -1;
    }
    if (!state.bhOn) { state.binary = false; state.starOn = false; state.tdeOn = false; }
    AddByType();
    AddByMass();
}

void BodyDirector::AddByType() {
    if (state.bodyAddRequest >= 0 && (int)state.bodies.size() < bodies::kMax) {
        // как в gravity_sim: новое тело - перед камерой, на круговой орбите
        Body b = bodies::Make(state.bodyAddRequest);
        if (b.type == bodies::Hole && state.realUnits) { b.mass = (float)(10.0 * bodies::kMsun); b.radius = 2.0f * b.mass; }
        float d = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.5f * b.beamLen : 9.0f * b.radius;
        d = std::fmax(d, 12.0f);
        for (int i = 0; i < 3; i++) b.pos[i] = state.camPos[i] + d * state.camFwd[i];
        state.bodies.push_back(b);
        Body& nb = state.bodies.back();
        bodies::CircularVelocity(state, nb.pos, (int)state.bodies.size() - 1, nb.vel);
        state.bodySel = (int)state.bodies.size() - 1;
    }
    state.bodyAddRequest = -1;
}

void BodyDirector::AddByMass() {
    if (state.bodyAddByMass && (int)state.bodies.size() < bodies::kMax) {
        // тело по одной массе: вокруг выбранного тела на заданном расстоянии или перед камерой
        static const double unit[3] = {1.0, 317.83, 332946.0};
        double me = state.addMass * unit[state.addMassUnit < 0 || state.addMassUnit > 2 ? 0 : state.addMassUnit];
        double p[3];
        int par = state.bodySel;
        if (state.addAroundSel && par >= 0 && par < (int)state.bodies.size()) {
            const Body& pb = state.bodies[par];
            double dist = state.realUnits ? state.addDist * bodies::kAU : state.addDist;
            dist = std::fmax(dist, 3.0 * pb.radius);
            // в плоскости xz, со стороны камеры и чуть вбок - чтобы сразу было видно
            double cx = state.camPos[0] - pb.pos[0], cz = state.camPos[2] - pb.pos[2];
            double a = std::atan2(cz, cx) + 0.6;
            p[0] = pb.pos[0] + dist * std::cos(a); p[1] = pb.pos[1]; p[2] = pb.pos[2] + dist * std::sin(a);
        } else {
            double R = bodies::PlanetRadiusRe(std::fmin(me, 4000.0)) * bodies::kRearth;
            double dd = std::fmax(25.0 * R, 12.0);
            for (int i = 0; i < 3; i++) p[i] = state.camPos[i] + dd * state.camFwd[i];
        }
        uint32_t seed = (uint32_t)state.addSeed * 2246822519u + (uint32_t)state.bodies.size() * 374761393u;
        Body b = bodies::MakeByMass(me, seed, bodies::Teq(state, p, -1));
        for (int i = 0; i < 3; i++) b.pos[i] = p[i];
        state.bodies.push_back(b);
        Body& nb = state.bodies.back();
        bodies::CircularVelocity(state, nb.pos, (int)state.bodies.size() - 1, nb.vel);
        state.bodySel = (int)state.bodies.size() - 1;
        state.addSeed++;
    }
    state.bodyAddByMass = false;
}

void BodyDirector::UpdateViews() {
    ViewRingOrBelt();
    ViewBody();
}

void BodyDirector::ViewRingOrBelt() {
    if (state.sceneViewRequest) {
        int q = state.sceneViewRequest, n = (int)state.bodies.size();
        state.sceneViewRequest = 0;
        auto ringed = [&](int i) { return i >= 0 && i < n && bodies::HasRings(state.bodies[i]); };
        int vi = ringed(opt.ringBody) ? opt.ringBody : (ringed(state.bodySel) ? state.bodySel : -1);
        for (int i = 0; i < n && vi < 0; i++) if (ringed(i)) vi = i;
        opt.ringBody = -1;
        if (q == 1 && vi >= 0) {
            // над самой плоскостью кольца, взгляд вдоль него
            const Body& b = state.bodies[vi];
            { const double o[3] = {b.pos[0], b.pos[1], b.pos[2]}; if (!state.bhOn) bodies::Rebase(state, o); }
            float sp[3], mg[3], mx[4];
            bodies::Axes(b, sp, mg); bodies::Meridian(b, sp, mx);
            float e2[3] = {sp[1] * mx[2] - sp[2] * mx[1], sp[2] * mx[0] - sp[0] * mx[2], sp[0] * mx[1] - sp[1] * mx[0]};
            float rm = b.ring[1] > 0.0f ? 0.5f * (b.ring[0] + b.ring[1]) : (b.look == bodies::LNeptune ? 2.5412f : 1.75f), p[3], tg[3];
            // у каждой планеты свой ракурс: вдоль кольца, к планете или низко над глыбами
            const int vk = b.look == bodies::LSaturn ? 0 : (b.look == bodies::LUranus ? 1 : (b.look == bodies::LNeptune ? 2 : (int)b.ring[2] % 3));
            const float vh = vk == 0 ? 0.0011f : (vk == 1 ? 0.0008f : 0.0006f), va = vk == 0 ? 1.0f : (vk == 1 ? 0.45f : 0.8f), vm = vk == 0 ? 0.35f : (vk == 1 ? 1.0f : 0.7f);
            // сторона кольца, на которую светит звезда
            double E; int li = bodies::MainLight(state, b.pos, vi, E);
            float up = 1.0f;
            if (li >= 0) { double d = 0; for (int k = 0; k < 3; k++) d += (state.bodies[li].pos[k] - b.pos[k]) * sp[k]; if (d < 0) up = -1.0f; }
            for (int k = 0; k < 3; k++) {
                p[k] = (float)b.pos[k] + b.radius * (rm * mx[k] + up * vh * sp[k]);
                tg[k] = p[k] + b.radius * (va * e2[k] - vm * mx[k] - up * 0.10f * sp[k]);
            }
            state.followBody = vi;
            if (!opt.views.empty()) std::cerr << "ring body " << vi << " " << b.ring[0] << " " << b.ring[1] << " " << b.ring[2] << "\n";
            cam.Place(p, tg); cam.releaseFrames = 3;
        } else if (q == 2 && n > 0) {
            float p[3], tg[3];
            const double* s0 = state.bodies[0].pos;
            double at[3] = {s0[0] + 2.7 * bodies::kAU - 400.0, s0[1], s0[2]};   // не в самом начале координат: там особенность метрики, шейдер зависал
            if (!state.bhOn) bodies::Rebase(state, at);
            p[0] = 400.0f; p[1] = p[2] = 0.0f;
            tg[0] = p[0] + 0.3f; tg[1] = p[1] + 0.05f; tg[2] = p[2] + 1.0f;
            state.followBody = -1;
            cam.Place(p, tg); cam.releaseFrames = 3;
        }
    }
}

void BodyDirector::ViewBody() {
    if (state.bodyViewRequest >= 0) {
        int vi = state.bodyViewRequest;
        state.bodyViewRequest = -1;
        float c[3] = {0, 0, 0}, D = 30.0f;
        if (vi < (int)state.bodies.size()) {
            const Body& b = state.bodies[vi];
            if (state.realUnits) { const double o[3] = {b.pos[0], b.pos[1], b.pos[2]}; if (!state.bhOn) bodies::Rebase(state, o); }
            for (int i = 0; i < 3; i++) c[i] = (float)b.pos[i];
            if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) D = std::fmax(1.15f * b.beamLen, 14.0f);
            else if (b.type == bodies::Planet) D = (bodies::HasRings(b) ? std::fmax(6.0f, 2.2f * b.ring[1]) : 3.2f) * b.radius;
            else if (b.type == bodies::WhiteDwarf) D = 12.0f * b.radius;
            else D = 5.5f * b.radius;
            if (opt.viewDist > 0.0f) D = opt.viewDist * b.radius;
            if (!state.bhOn) state.followBody = vi;
            double E; int li = bodies::MainLight(state, b.pos, vi, E);
            if (opt.lookAt >= 0 && opt.lookAt < (int)state.bodies.size() && opt.lookAt != vi) {
                // встаём над точкой, откуда видно другое тело, и смотрим на него
                const Body& T = state.bodies[opt.lookAt];
                double l[3] = {T.pos[0] - b.pos[0], T.pos[1] - b.pos[1], T.pos[2] - b.pos[2]};
                double ll = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) + 1e-30;
                float p[3], t[3];
                for (int i = 0; i < 3; i++) { p[i] = c[i] + (float)(l[i] / ll) * D; t[i] = (float)T.pos[i]; }
                // чуть выше направления на тело - горизонт спутника внизу кадра
                t[1] += (float)(opt.viewUp * ll);
                cam.Place(p, t); cam.releaseFrames = 3;
                vi = -100;
            } else if (b.type == bodies::Planet && li >= 0 && (opt.viewPhase >= 0.0f || state.realUnits)) {
                // со стороны звезды, под углом фазы: 0 - полностью освещена, 90 - половина, 160 - серп
                const Body& L = state.bodies[li];
                double l[3] = {L.pos[0] - b.pos[0], L.pos[1] - b.pos[1], L.pos[2] - b.pos[2]};
                double ll = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
                for (double& x : l) x /= ll;
                double ph = (opt.viewPhase >= 0.0f ? opt.viewPhase : 50.0f) * 0.017453292519943;
                double up[3] = {0, 1, 0};
                double ax[3] = {l[1] * up[2] - l[2] * up[1], l[2] * up[0] - l[0] * up[2], l[0] * up[1] - l[1] * up[0]};
                double al = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]) + 1e-12;
                double dir[3];
                // соседние тела, разрезанные краем кадра, портят вид: берём ближайшую к заданной
                // фазу, при которой каждый сосед либо целиком в кадре, либо целиком вне его
                const double tx = std::tan(state.fovDeg * 0.5 * 0.017453292519943), ty = tx * state.windowHeight / (state.windowWidth > 0 ? state.windowWidth : 1);
                auto cutBodies = [&](double q) {
                    double f[3], fl = 0.0;
                    for (int i = 0; i < 3; i++) { f[i] = l[i] * std::cos(q) + ax[i] / al * std::sin(q) + up[i] * opt.viewUp; fl += f[i] * f[i]; }
                    for (double& x : f) x /= std::sqrt(fl);
                    double rt[3] = {f[2], 0.0, -f[0]}, rl = std::sqrt(rt[0] * rt[0] + rt[2] * rt[2]) + 1e-12;
                    for (double& x : rt) x /= rl;
                    const double u[3] = {f[1] * rt[2] - f[2] * rt[1], f[2] * rt[0] - f[0] * rt[2], f[0] * rt[1] - f[1] * rt[0]};
                    double bad = 0.0;
                    for (int k = 0; k < (int)state.bodies.size(); k++) {
                        if (k == vi) continue;
                        const Body& o = state.bodies[k];
                        double z = 0, x = 0, y = 0;
                        for (int i = 0; i < 3; i++) { double w = o.pos[i] - b.pos[i] - f[i] * D; z -= w * f[i]; x += w * rt[i]; y += w * u[i]; }
                        if (z <= 0.0) continue;
                        const double r = o.radius * (o.ring[1] > 1.0f ? o.ring[1] : 1.1) / z;
                        x = std::fabs(x / z); y = std::fabs(y / z);
                        if (r < 0.006 * tx) continue;                              // точка, резать нечего
                        if (x - r > tx || y - r > ty) continue;                    // вне кадра
                        if (x + r > tx || y + r > ty) bad += r / tx;               // разрезано краем
                        else if (std::sqrt(x * x + y * y) < r + b.radius / D) bad += 0.5 * r / tx;   // налезает на цель
                    }
                    return bad;
                };
                double best = cutBodies(ph), ph0 = ph;
                for (int s = 2; s < 42 && best > 0.0; s++) {
                    double q = ph0 + (s & 1 ? -1.0 : 1.0) * (s / 2) * 2.5 * 0.017453292519943, e = cutBodies(q);
                    if (e < best - 1e-9) { best = e; ph = q; }
                }
                for (int i = 0; i < 3; i++) dir[i] = l[i] * std::cos(ph) + ax[i] / al * std::sin(ph) + up[i] * opt.viewUp;
                if (b.look == bodies::LUranus || b.look == bodies::LNeptune) {
                    // тонкие кольца смотрим не с ребра
                    float sp[3], mg[3]; bodies::Axes(b, sp, mg);
                    double o = dir[0] * sp[0] + dir[1] * sp[1] + dir[2] * sp[2], w = 0.55 - std::fabs(o);
                    if (w > 0) for (int i = 0; i < 3; i++) dir[i] += sp[i] * (o < 0 ? -w : w);
                }
                if (bodies::HasRings(b) && b.look != bodies::LUranus && b.look != bodies::LNeptune) {
                    // кольца - с освещённой стороны и не с ребра
                    float sp[3], mg[3]; bodies::Axes(b, sp, mg);
                    double ls = l[0] * sp[0] + l[1] * sp[1] + l[2] * sp[2], sg = ls < 0 ? -1.0 : 1.0;
                    double o = (dir[0] * sp[0] + dir[1] * sp[1] + dir[2] * sp[2]) * sg, w = 0.34 - o;
                    if (w > 0) for (int i = 0; i < 3; i++) dir[i] += sp[i] * sg * w;
                }
                double dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                float p[3];
                for (int i = 0; i < 3; i++) p[i] = c[i] + (float)(dir[i] / dl) * D;
                float tg[3] = {c[0], c[1], c[2]};
                if (opt.viewAim != 0.0f) {
                    double uy = dir[1] / dl, n[3] = {-dir[0] / dl * uy, 1.0 - uy * uy, -dir[2] / dl * uy};
                    double nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12;
                    for (int i = 0; i < 3; i++) tg[i] += (float)(n[i] / nl * opt.viewAim * b.radius);
                }
                cam.Place(p, tg); cam.releaseFrames = 3;
                vi = -100;
            }
        } else if (!state.bodies.empty()) {
            // вся сцена: центр и размер по телам (и дыре, если есть)
            int n = 0;
            float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
            auto add = [&](const float* p, float r) { for (int i = 0; i < 3; i++) { mn[i] = std::fmin(mn[i], p[i] - r); mx[i] = std::fmax(mx[i], p[i] + r); } n++; };
            float zero[3] = {0, 0, 0};
            if (state.bhOn) add(zero, state.outerRadiusRs);
            for (const Body& b : state.bodies) {
                float r = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.45f * b.beamLen : 2.0f * b.radius;
                float bp[3] = {(float)b.pos[0], (float)b.pos[1], (float)b.pos[2]};
                add(bp, r);
            }
            float ext = 0.0f;
            for (int i = 0; i < 3; i++) { c[i] = 0.5f * (mn[i] + mx[i]); ext = std::fmax(ext, mx[i] - mn[i]); }
            D = std::fmax(1.25f * ext, 14.0f);
        }
        if (vi != -100) {
            float va = opt.viewPhase >= 0.0f ? opt.viewPhase * 0.0174533f : 0.3419f;      // облёт вокруг вертикали
            float p[3] = {c[0] + 0.955f * D * std::sin(va), c[1] + 0.3f * D, c[2] + 0.955f * D * std::cos(va)};
            cam.Place(p, c); cam.releaseFrames = 3;
        }
    }
}

void BodyDirector::KeepOriginNearCamera() {
    if (!state.bhOn && state.realUnits && !state.ff.active) {
        // начало координат держим у камеры: в реальном масштабе числа огромные
        // камера встаёт на 200 единиц над началом: в самом нуле у метрики деление на r
        // при прыжке считаем от нового места: через старое, далёкое, float теряет сотни километров
        const float* cp_ = state.forceCamPos ? state.overridePos : state.camPos;
        double rel[3] = {cp_[0], cp_[1] - 200.0, cp_[2]};
        double r2 = rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2];
        if (r2 > 400.0 * 400.0) bodies::Rebase(state, rel);
    }
}
