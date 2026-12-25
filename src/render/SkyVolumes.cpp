#include "SkyVolumes.h"
#include "SkyObjects.h"
#include "Bodies.h"
#include <cmath>
#include <cstring>
#include <algorithm>

bool SkyVolumes::NoneInView(const SimulationState& state) {
    if (!state.skyVolumes || state.skyMode < 3 || skyobj::gHomeObj >= 0) return false;
    // запас: дыра уводит изображение в сторону, а камера поворачивается
    const float half = std::atan(1.15f * std::tan(state.fovDeg * 0.0087266463f)) + 0.35f;
    auto far_ = [&](const skyobj::V3& c, float R) {
        float x = c.x - state.camPos[0], y = c.y - state.camPos[1], z = c.z - state.camPos[2];
        const float D2 = x * x + y * y + z * z;
        if (D2 > 31.0f * 31.0f * R * R) return true;                // с запасом к шейдерным 30
        if (D2 < 9.0f * R * R) return false;                        // рядом или внутри
        const float D = std::sqrt(D2), c_ = (x * state.camFwd[0] + y * state.camFwd[1] + z * state.camFwd[2]) / D;
        return std::acos(std::fmax(-1.0f, std::fmin(1.0f, c_))) > half + std::asin(R / D);
    };
    for (int i = 0; i < skyobj::kVolN; i++) {
        const skyobj::VolPlace p = skyobj::Place(skyobj::kVols[i], state.skySeed);
        if (!far_(p.c, p.R)) return false;
    }
    for (int q = 0; q < skyobj::kRandNebN; q++) {
        const skyobj::RandNeb rn = skyobj::CatalogObj(q, state.skySeed);
        if (!far_(rn.c, rn.R)) return false;
    }
    const skyobj::ClusterPlace cl = skyobj::Cluster(state.skySeed);
    return far_(cl.c, cl.R);
}

void SkyVolumes::Upload(GLuint prog, const SimulationState& state, int renderW, int renderH) {
    // объёмные галактики и туманности
    constexpr int VMAX = 256;
    float vol[VMAX][4] = {}, volA[VMAX][4] = {}, volB[VMAX][4] = {};
    int nv = 0;
    for (int i = 0; i < skyobj::kVolN && nv < 48 && state.skyVolumes; i++) {
        const skyobj::VolDesc& v = skyobj::kVols[i];
        if (skyobj::gHomeObj >= 0 && v.obj != skyobj::gHomeObj) continue;      // внутри туманности чужие галактики сквозь неё не светят
        skyobj::VolPlace p = skyobj::Place(v, state.skySeed);
        vol[nv][0] = p.c.x; vol[nv][1] = p.c.y; vol[nv][2] = p.c.z; vol[nv][3] = p.R;
        volA[nv][0] = p.axis.x; volA[nv][1] = p.axis.y; volA[nv][2] = p.axis.z; volA[nv][3] = (float)v.type;
        if (v.type == skyobj::VT_PHOTO) skyobj::PhotoShape(v, volA[nv]);
        volB[nv][0] = (float)(v.obj * 17 % 23) + 0.37f * state.skySeed; volB[nv][1] = v.p1; volB[nv][2] = v.type == skyobj::VT_PHOTO ? skyobj::kVolGain[skyobj::PhotoSlot(v.obj)] : v.p2; volB[nv][3] = v.bright;
        nv++;
    }
    if (state.skyVolumes && skyobj::gHomeObj < 0) {
        for (int q = 0; q < skyobj::kRandNebN && nv < VMAX; q++, nv++) {
            const skyobj::RandNeb rn = skyobj::CatalogObj(q, state.skySeed);
            vol[nv][0] = rn.c.x; vol[nv][1] = rn.c.y; vol[nv][2] = rn.c.z; vol[nv][3] = rn.R;
            volA[nv][0] = rn.axis.x; volA[nv][1] = rn.axis.y; volA[nv][2] = rn.axis.z; volA[nv][3] = (float)rn.type;
            volB[nv][0] = rn.seed; volB[nv][1] = rn.p1; volB[nv][2] = rn.p2; volB[nv][3] = rn.bright;
        }
    }
    if (state.skyVolumes) {
        // к скоплению подлетели - вместо снимка на небе его галактики
        const skyobj::ClusterPlace cl = skyobj::Cluster(state.skySeed);
        float dx = cl.c.x - state.camPos[0], dy = cl.c.y - state.camPos[1], dz = cl.c.z - state.camPos[2];
        if (dx * dx + dy * dy + dz * dz < 64.0f * cl.R * cl.R)
            for (int q = 0; q < skyobj::kClusterN && nv < VMAX; q++, nv++) {
                const skyobj::RandNeb rn = skyobj::ClusterObj(q, state.skySeed);
                vol[nv][0] = rn.c.x; vol[nv][1] = rn.c.y; vol[nv][2] = rn.c.z; vol[nv][3] = rn.R;
                volA[nv][0] = rn.axis.x; volA[nv][1] = rn.axis.y; volA[nv][2] = rn.axis.z; volA[nv][3] = (float)rn.type;
                volB[nv][0] = rn.seed; volB[nv][1] = rn.p1; volB[nv][2] = rn.p2; volB[nv][3] = rn.bright;
            }
    }
    // Рядом с большой туманностью чужие мелкие туманности гасим: пятнышки у её края
    // читаются как мусор в кадре. Гаснут плавно по мере подлёта.
    {
        auto dist = [&](int i) { float d = 0.0f; for (int k = 0; k < 3; k++) d += (vol[i][k] - state.camPos[k]) * (vol[i][k] - state.camPos[k]); return std::sqrt(d); };
        float keep = 1.0f;
        for (int i = 0; i < nv; i++)
            if ((int)volA[i][3] == skyobj::VT_PHOTO) keep = std::fmin(keep, std::fmax(0.0f, (dist(i) / vol[i][3] - 5.0f) / 5.0f));
        nebFar = keep;
        int near_ = 0;
        for (int i = 1; i < nv; i++) if ((int)volA[i][3] == skyobj::VT_PHOTO && ((int)volA[near_][3] != skyobj::VT_PHOTO || dist(i) / vol[i][3] < dist(near_) / vol[near_][3])) near_ = i;
        // прилетели к маленькой, а рядом большая - гасить нельзя ту, ради которой летели
        if (state.skyPlace > 0 && skyobj::gHomeObj < 0) {
            const int cat = state.skyPlace - 1 - skyobj::kCount, own = cat >= 0 ? skyobj::kVolN + cat : skyobj::VolOf(state.skyPlace - 1);
            if (own >= 0 && own < nv && (int)volA[own][3] == skyobj::VT_PHOTO) near_ = own;
        }
        int m = 0;
        for (int i = 0; i < nv && keep < 1.0f; i++) {
            bool dim = (int)volA[i][3] != skyobj::VT_SPIRAL && (int)volA[i][3] != skyobj::VT_ELLIPT && i != near_ && dist(i) > 1.5f * vol[i][3];
            if (dim && keep <= 0.0f) continue;
            if (m != i) for (int k = 0; k < 4; k++) { vol[m][k] = vol[i][k]; volA[m][k] = volA[i][k]; volB[m][k] = volB[i][k]; }
            if (dim) volB[m][3] *= keep;
            m++;
        }
        if (keep < 1.0f) nv = m;
    }
    // Без дыры и нейтронных звёзд лучи прямые: что за кадром, то и не считаем.
    bool straight = !state.bhOn && !state.ff.active;
    for (const Body& b : state.bodies) if (b.type != bodies::Planet && b.type != bodies::Star) straight = false;
    if (straight && nv > 1) {
        float tx = std::tan(state.fovDeg * 0.0087266463f), ty = tx * renderH / std::fmax((float)renderW, 1.0f);
        float half = std::atan(std::sqrt(tx * tx + ty * ty)) + 0.15f;     // запас: камера поворачивается за кадр
        int m = 0;
        for (int i = 0; i < nv; i++) {
            float d[3], D = 0.0f, dt = 0.0f;
            for (int k = 0; k < 3; k++) { d[k] = vol[i][k] - state.camPos[k]; D += d[k] * d[k]; dt += d[k] * state.camFwd[k]; }
            D = std::sqrt(D);
            if (D > vol[i][3]) {
                float th = std::acos(std::fmax(-1.0f, std::fmin(1.0f, dt / D)));
                if (th > half + std::asin(vol[i][3] / D)) continue;
            }
            if (m != i) for (int k = 0; k < 4; k++) { vol[m][k] = vol[i][k]; volA[m][k] = volA[i][k]; volB[m][k] = volB[i][k]; }
            m++;
        }
        nv = m > 0 ? m : 1;                                                // ноль включил бы старый плоский фон
    }
    // в шейдер входит 48 облаков: берём самые крупные на небе, остальные меньше пикселя-двух
    {
        int ord[VMAX]; float A[VMAX];
        for (int i = 0; i < nv; i++) {
            float D = 0.0f;
            for (int k = 0; k < 3; k++) { float d = vol[i][k] - state.camPos[k]; D += d * d; }
            ord[i] = i; A[i] = vol[i][3] * vol[i][3] / std::fmax(D, 1.0f);
        }
        if (nv > 48) {
            std::partial_sort(ord, ord + 48, ord + nv, [&](int a, int b) { return A[a] > A[b]; });
            float tmp[48][4];
            for (auto* arr : {vol, volA, volB}) {
                for (int i = 0; i < 48; i++) for (int k = 0; k < 4; k++) tmp[i][k] = arr[ord[i]][k];
                std::memcpy(arr, tmp, sizeof tmp);
            }
            nv = 48;
        }
    }
    // от ближних к дальним: шейдер складывает их по порядку, и ближнее облако закрывает
    // то, что за ним
    {
        int ord[48]; float D[48];
        for (int i = 0; i < nv; i++) {
            ord[i] = i; D[i] = 0.0f;
            for (int k = 0; k < 3; k++) { float d = vol[i][k] - state.camPos[k]; D[i] += d * d; }
        }
        std::sort(ord, ord + nv, [&](int a, int b) { return D[a] < D[b]; });
        float tmp[48][4];
        for (auto* arr : {vol, volA, volB}) {
            for (int i = 0; i < nv; i++) for (int k = 0; k < 4; k++) tmp[i][k] = arr[ord[i]][k];
            std::memcpy(arr, tmp, sizeof(float) * 4 * nv);
        }
    }
    glUniform1i(glGetUniformLocation(prog, "g_volN"), nv);
    glUniform4fv(glGetUniformLocation(prog, "g_vol"), 48, &vol[0][0]);
    glUniform4fv(glGetUniformLocation(prog, "g_volA"), 48, &volA[0][0]);
    glUniform4fv(glGetUniformLocation(prog, "g_volB"), 48, &volB[0][0]);
}
