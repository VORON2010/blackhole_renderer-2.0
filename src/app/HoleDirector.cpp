#include "HoleDirector.h"
#include "Binary.h"
#include "Tde.h"
#include <cmath>

// Камера-оператор для разрыва звезды: до разрыва держит в кадре звезду и дыру,
// после - плавно подъезжает к дыре, где газ закручивается. Направление взгляда
// выбирается один раз на запуск: сбоку от орбиты и сверху.
void HoleDirector::UpdateTdeCamera(float dt) {
    const tde::Sim& g = tde::G();
    if (!state.tdeOn || !state.tdeFollow || !g.active) { tdeCamInit = false; return; }
    float sx = (float)g.sx[0], sy = (float)g.sx[1], sz = (float)g.sx[2];
    float sr = std::sqrt(sx * sx + sy * sy + sz * sz) + 1e-3f;
    if (!tdeCamInit) {
        float h = std::sqrt(sx * sx + sz * sz) + 1e-3f;
        float dx = sx / h, dz = sz / h;
        float d[3] = {-dz - 0.25f * dx, 0.5f, dx - 0.25f * dz};
        float l = std::sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
        for (int i = 0; i < 3; i++) tdeCamDir[i] = d[i] / l;
    }
    float tgt[3], D;
    float B = state.bhSize;
    if (!g.disrupted) {
        for (int i = 0; i < 3; i++) tgt[i] = 0.42f * (float)g.sx[i];
        D = std::fmax(0.8f * sr + 22.0f * B, 42.0f * B);
    } else {
        float age = (float)(g.t - g.tDis);
        float k = std::fmin(1.0f, age / 500.0f); k = k * k * (3 - 2 * k);
        for (int i = 0; i < 3; i++) tgt[i] = (1.0f - k) * 0.3f * (float)g.sx[i];
        D = (1.0f - k) * 40.0f * B + k * 48.0f * B;
    }
    float pos[3];
    for (int i = 0; i < 3; i++) pos[i] = tgt[i] + tdeCamDir[i] * D;
    float a = tdeCamInit ? std::fmin(1.0f, 1.6f * dt) : 1.0f;
    for (int i = 0; i < 3; i++) { tdeCamP[i] += (pos[i] - tdeCamP[i]) * a; tdeCamT[i] += (tgt[i] - tdeCamT[i]) * a; }
    tdeCamInit = true;
    cam.Place(tdeCamP, tdeCamT); cam.releaseFrames = 2;
}

void HoleDirector::UpdateViews(float dt) {
    if (state.ehtViewRequest) {
        state.ehtViewRequest = false;
        float inc = 17.0f * 3.14159265f / 180.0f, R = 12.0f * state.bhSize;
        float p[3] = {0.0f, R * std::cos(inc), R * std::sin(inc)}, t[3] = {0, 0, 0};
        // кадр повёрнут так, чтобы яркая сторона была снизу, как на снимке M87*
        cam.Place(p, t, state.ehtRoll); cam.releaseFrames = 3;
    }
    if (state.binViewRequest) {
        state.binViewRequest = false;
        float a = state.bh2Dist;
        float p[3] = {-0.75f * a, 0.23f * a, 4.2f * a}, t[3] = {0, 0, 0};
        cam.Place(p, t); cam.releaseFrames = 3;
    }
    UpdateTdeCamera(dt);
    if (state.tdeViewRequest) {
        // спереди и сверху: дыра в центре, звезда прилетает сбоку
        state.tdeViewRequest = false;
        // откуда прилетит звезда: та же парабола, что в tde::Start
        const tde::Sim& ts = tde::G();
        double sp[3];
        if (ts.active && !ts.disrupted) { for (int i = 0; i < 3; i++) sp[i] = ts.sx[i]; }
        else { tde::Sim keep = tde::G(); tde::Start(state); for (int i = 0; i < 3; i++) sp[i] = tde::G().sx[i]; tde::G() = keep; }
        float sr = (float)std::sqrt(sp[0]*sp[0] + sp[2]*sp[2]) + 1e-3f;
        float dx = (float)sp[0] / sr, dz = (float)sp[2] / sr;     // к звезде по горизонтали
        float px = -dz, pz = dx;                                    // поперёк
        float t[3] = {0.3f * (float)sp[0], 0.0f, 0.3f * (float)sp[2]};
        float D = 0.95f * sr + 25.0f * state.bhSize;
        float p[3] = {t[0] + px * D - dx * 0.2f * D, 0.38f * D, t[2] + pz * D - dz * 0.2f * D};
        cam.Place(p, t); cam.releaseFrames = 3;
    }
    if (state.staticEatRequest) {
        // звезда заполнила полость Роша и без конца перетекает в диск; орбита не сжимается
        state.staticEatRequest = false;
        state.tdeOn = false;
        state.starOn = true; state.starConsume = true; state.starStatic = true;
        state.starConsumeSpeed = 0.35f;
        state.starFill = 1.0f; state.starLife = 1.0f;
        state.spiralLeft = 1.0f; state.feed = std::fmax(state.feed, 0.6f);
        state.starViewRequest = true;
    }
    if (state.starViewRequest) {
        // сбоку и чуть сверху: звезда, поток и дыра с диском в одном кадре
        state.starViewRequest = false;
        float A = state.starDist, ph = state.starPhase;
        float sx = A * std::cos(ph), sz = -A * std::sin(ph);
        float px = std::sin(ph), pz = std::cos(ph);
        float t[3] = {0.48f * sx, 0.0f, 0.48f * sz};
        float p[3] = {t[0] + 1.15f * A * px - 0.25f * sx, 0.3f * A, t[2] + 1.15f * A * pz - 0.25f * sz};
        cam.Place(p, t); cam.releaseFrames = 3;
    }
}

void HoleDirector::UpdateEhtBeam() {
    if (state.ehtMode) {
        // Диаметр тени ~ 2 sqrt(27) M / R, луч EHT ~ 0.48 от него (20 мкс при тени 42 мкс).
        float m = 0.5f * state.bhSize;
        float c[3]; binary::Derived bd = binary::Compute(state);
        for (int i = 0; i < 3; i++) c[i] = state.camPos[i] - (state.binary ? bd.r1[i] : 0.0f);
        float R = std::fmax(std::sqrt(c[0]*c[0] + c[1]*c[1] + c[2]*c[2]), 3.0f * m);
        float shadow = 2.0f * std::sqrt(27.0f) * m / R;
        float sigma = 0.48f * shadow / 2.355f;
        state.ehtSigmaPx = sigma * state.viewW / (2.0f * std::tan(30.0f * 3.14159265f / 180.0f));
    }
}
