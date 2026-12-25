#include "SkyTravel.h"
#include "SkyObjects.h"
#include "Bodies.h"
#include <cmath>

// Сколько до ближайшего объекта неба или до сцены в начале координат; внутри объекта - доля его размера.
static float NearestSky(const SimulationState& st) {
    const float* c = st.camPos;
    float best = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) - 400.0f;
    if (best < 0.0f) return 0.0f;
    for (int i = 0; i < skyobj::kVolN + skyobj::kRandNebN; i++) {
        skyobj::V3 p; float R;
        if (i < skyobj::kVolN) { skyobj::VolPlace v = skyobj::Place(skyobj::kVols[i], st.skySeed); p = v.c; R = v.R; }
        else { skyobj::RandNeb v = skyobj::CatalogObj(i - skyobj::kVolN, st.skySeed); p = v.c; R = v.R; }
        const skyobj::V3 d = p - skyobj::V3{c[0], c[1], c[2]};
        best = std::fmin(best, std::fmax(std::sqrt(skyobj::Dot(d, d)) - 0.6f * R, 0.35f * R));
    }
    return best;
}

// Перелёт: у концов пути медленно, в пустоте скорость растёт вместе с расстоянием до обоих
// концов. Камера сначала поворачивается к цели, потом летит по пологой дуге.
void SkyTravel::Step(float dt) {
    if (state.flyT < 0.0f) return;
    state.flyT = state.flyHold >= 0.0f ? state.flyHold : std::fmin(state.flyT + dt / 9.0f, 1.0f);
    const float s = state.flyT;
    auto ease = [](float a, float b, float x) { x = std::fmin(std::fmax((x - a) / (b - a), 0.0f), 1.0f); return x * x * (3.0f - 2.0f * x); };
    const skyobj::V3 p0{flyP0[0], flyP0[1], flyP0[2]}, p1{flyP1[0], flyP1[1], flyP1[2]}, c{flyC[0], flyC[1], flyC[2]};
    const skyobj::V3 way = p1 - p0;
    const float L = std::fmax(std::sqrt(skyobj::Dot(way, way)), 1e-3f);
    auto w = [&](float x) { return std::asinh(x / flyA) + std::asinh(L / flyB) - std::asinh((L - x) / flyB); };
    const float goal = ease(0.10f, 1.0f, s) * w(L);
    float lo = 0.0f, hi = L;
    for (int i = 0; i < 40; i++) { float m = 0.5f * (lo + hi); (w(m) < goal ? lo : hi) = m; }
    const float u = s >= 1.0f ? 1.0f : lo / L;
    skyobj::V3 side = skyobj::Norm(skyobj::Cross(way, std::fabs(way.y) < 0.9f * L ? skyobj::V3{0, 1, 0} : skyobj::V3{1, 0, 0}));
    const skyobj::V3 p = p0 + way * u + side * (0.24f * L * u * (1.0f - u));
    // поворот по кратчайшей дуге; если цель ровно за спиной - через бок
    const skyobj::V3 f0 = skyobj::Norm({flyF0[0], flyF0[1], flyF0[2]}), f1 = skyobj::Norm(c - p);
    const float cs = std::fmin(std::fmax(skyobj::Dot(f0, f1), -1.0f), 1.0f), an = std::acos(cs), q = ease(0.0f, 0.30f, s);
    skyobj::V3 ort = f1 - f0 * cs;
    if (skyobj::Dot(ort, ort) < 1e-6f) ort = skyobj::Cross(f0, skyobj::V3{0.1f, 1.0f, 0.0f});
    const skyobj::V3 f = f0 * std::cos(an * q) + skyobj::Norm(ort) * std::sin(an * q);
    const float r = std::fmax(1.0f, 0.01f * std::sqrt(skyobj::Dot(p, p)));      // цель не ближе, чем позволяет точность float
    float pos[3] = {p.x, p.y, p.z}, tgt[3] = {p.x + f.x * r, p.y + f.y * r, p.z + f.z * r};
    cam.Place(pos, tgt); cam.releaseFrames = 3;
    state.fovDeg = flyFov0 + (60.0f - flyFov0) * ease(0.0f, 0.4f, s);
    state.skyFade = ease(0.25f, 0.45f, s) * (1.0f - ease(0.60f, 0.85f, s));
    if (s > 0.52f) state.skyPlace = flyPlace;
    if (s >= 1.0f) { state.flyT = -1.0f; state.skyFade = 0.0f; }
}

void SkyTravel::HandleRequests(int frame) {
    const bool fly = state.flyRequest >= 0 && frame > 4;
    if (fly) { state.teleportRequest = state.flyRequest; state.flyRequest = -1; }
    else if (state.teleportRequest >= 0) state.flyT = -1.0f, state.skyFade = 0.0f;
    if (state.teleportRequest >= 0) {
        // объект на бесконечности: камеру ставим на том же расстоянии от дыры, но со
        // стороны объекта - дыра остаётся за спиной, и смотрим прямо на него
        float R = 0.01f;
        int cat = state.teleportRequest - skyobj::kCount;         // объект каталога этого неба
        if (cat >= skyobj::kRandNebN) { cat = -1; state.teleportRequest = 0; }
        if (cat >= 0) state.skyVolumes = true;
        skyobj::V3 d = cat >= 0 ? skyobj::Norm(skyobj::CatalogObj(cat, state.skySeed).c) : skyobj::Dir(state.teleportRequest, state.skySeed, R);
        int vi = cat >= 0 ? 0 : (state.skyVolumes ? skyobj::VolOf(state.teleportRequest) : -1);
        const bool clus = cat < 0 && state.teleportRequest == 1 && state.skyVolumes;   // скопление галактик
        if (clus) vi = 0;
        if (vi >= 0) {
            // объект стоит в пространстве: подлетаем к нему со стороны дыры
            skyobj::VolPlace vp = skyobj::Place(skyobj::kVols[vi], state.skySeed);
            if (cat >= 0) { skyobj::RandNeb rn = skyobj::CatalogObj(cat, state.skySeed); vp = {rn.c, rn.R, rn.axis}; }
            if (clus) { const skyobj::ClusterPlace cl = skyobj::Cluster(state.skySeed); vp = {cl.c, cl.R, d}; }
            // галактику видно целиком, туманность - крупно
            int ty = cat >= 0 ? skyobj::CatalogObj(cat, state.skySeed).type : clus ? (int)skyobj::VT_PHOTO : skyobj::kVols[vi].type;
            float k = (ty == skyobj::VT_SPIRAL || ty == skyobj::VT_ELLIPT || ty == skyobj::VT_QSO) ? 2.0f : 2.4f;
            if (ty == skyobj::VT_PHOTO) k = 2.1f;    // облако целиком в кадре
            if (ty == skyobj::VT_PHOTO && cat < 0 && !clus && skyobj::Zoned(skyobj::PhotoSlot(skyobj::kVols[vi].obj))) k = skyobj::kNebView * (skyobj::PhotoSlot(skyobj::kVols[vi].obj) == 7 ? 1.3f : (skyobj::PhotoSlot(skyobj::kVols[vi].obj) == 27 ? 1.28f : (skyobj::PhotoSlot(skyobj::kVols[vi].obj) == 1 ? 1.30f : 1.0f)));      // у Кошачьего Глаза шапки и струи должны влезть в кадр
            if (ty == skyobj::VT_ELLIPT) k = 1.35f;
            if (cat < 0 && state.teleportRequest == 22) k = 2.6f;      // кольцо объекта Хога целиком
            if (clus) k = 1.7f;
            k *= state.teleportNear;
            // orbit: обойти объект на угол вокруг вертикали (для снимков сбоку)
            skyobj::V3 o = d * (-vp.R * k);
            float oa = state.teleportOrbit * 0.017453293f, co = std::cos(oa), so = std::sin(oa);
            o = skyobj::V3{o.x * co + o.z * so, o.y, -o.x * so + o.z * co};
            if (ty == skyobj::VT_SPIRAL && state.teleportOrbit != 0.0f) {
                // у спирали угол - от вида плашмя (0) до вида ребром (90)
                skyobj::V3 u = skyobj::Norm(skyobj::Cross(vp.axis, skyobj::V3{0.3f, 0.9f, 0.2f}));
                o = (vp.axis * co + u * so) * (vp.R * k);
            }
            float pos[3] = {vp.c.x + o.x, vp.c.y + o.y, vp.c.z + o.z};
            float tgt[3] = {vp.c.x, vp.c.y, vp.c.z};
            if (cam.HasPath()) { const float ov[3] = {o.x, o.y, o.z}; cam.SetPathBase(tgt, ov); }
            if (fly) {
                // старт: шаг у концов пути - по расстоянию до ближайшего объекта и размеру цели
                for (int j = 0; j < 3; j++) { flyP0[j] = state.camPos[j]; flyF0[j] = state.camFwd[j]; flyP1[j] = pos[j]; flyC[j] = tgt[j]; }
                flyA = std::fmax(0.3f * NearestSky(state), 20.0f); flyB = 0.6f * vp.R * k; flyFov0 = state.fovDeg;
                state.flyT = 0.0f; flyPlace = state.teleportRequest + 1;
                if (state.freeFall) state.ffRequest = -1;
            } else {
                cam.Place(pos, tgt); cam.releaseFrames = frame < 5 ? 8 - frame : 3;   // первые кадры камеру сбрасывает шейдер
                state.fovDeg = 60.0f;
                state.skyPlace = state.teleportRequest + 1; state.skyPlaceHold = 20;
            }
            if (state.skyMode == 1 || state.skyMode == 2) state.skyMode = 4;
            state.teleportRequest = -1;
        }
    }
    if (state.teleportRequest >= 0) {
        float R = 0.01f;
        skyobj::V3 d = skyobj::Dir(state.teleportRequest, state.skySeed, R);
        float r = std::sqrt(state.camPos[0] * state.camPos[0] + state.camPos[1] * state.camPos[1] + state.camPos[2] * state.camPos[2]);
        if (!(r > 60.0f)) r = 400.0f;
        float pos[3] = {d.x * r, d.y * r, d.z * r};
        float tgt[3] = {pos[0] + d.x * 1000.0f, pos[1] + d.y * 1000.0f, pos[2] + d.z * 1000.0f};
        cam.Place(pos, tgt); cam.releaseFrames = frame < 5 ? 8 - frame : 3;   // первые кадры камеру сбрасывает шейдер
        // угол по горизонтали: объект занимает около 70% высоты кадра
        state.fovDeg = std::fmax(0.2f, 2.0f * R * 57.29578f * 1.45f * 1.7f);
        if (state.skyMode == 1 || state.skyMode == 2) state.skyMode = 4;
        state.teleportRequest = -1;
    }
}

void SkyTravel::UpdateSpeed(float dt) {
    if (state.realUnits && state.autoCamSpeed) state.camSpeedEff = bodies::CamSpeed(state);
    else state.camSpeedEff = state.moveSpeed;
    if (state.skyVolumes && !state.realUnits) {
        // скорость - по расстоянию до ближайшего: у туманности облёт за полминуты, а в пустоте
        // между галактиками разгон, поэтому до соседней долетаешь сам. У дыры и звёзд - как обычно
        const float want = std::fmax(state.moveSpeed, 0.12f * NearestSky(state) * state.moveSpeed / 10.0f);
        static float eff = 10.0f;
        eff *= std::exp(std::log(want / std::fmax(eff, 1e-3f)) * std::fmin(1.0f, 4.0f * dt));
        state.camSpeedEff = eff;
    }
}
