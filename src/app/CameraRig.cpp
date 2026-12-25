#include "CameraRig.h"
#include <cstdio>
#include <cmath>
#include <algorithm>

void CameraRig::Place(const float pos[3], const float target[3], float roll) {
    float f[3] = {target[0] - pos[0], target[1] - pos[1], target[2] - pos[2]};
    float fl = std::sqrt(f[0]*f[0] + f[1]*f[1] + f[2]*f[2]);
    if (fl < 1e-6f) { f[0] = 0; f[1] = 0; f[2] = -1; fl = 1; }
    for (float& x : f) x /= fl;
    // right = fwd x worldUp, up = right x fwd
    float r[3] = {-f[2], 0.0f, f[0]};
    float rl = std::sqrt(r[0]*r[0] + r[2]*r[2]);
    if (rl < 1e-5f) { r[0] = 1; r[2] = 0; rl = 1; }
    r[0] /= rl; r[2] /= rl;
    float u[3] = {r[1]*f[2] - r[2]*f[1], r[2]*f[0] - r[0]*f[2], r[0]*f[1] - r[1]*f[0]};
    if (roll != 0.0f) {
        // поворот кадра вокруг направления взгляда
        float c = std::cos(roll), s = std::sin(roll), r2[3], u2[3];
        for (int i = 0; i < 3; i++) { r2[i] = c * r[i] + s * u[i]; u2[i] = c * u[i] - s * r[i]; }
        for (int i = 0; i < 3; i++) { r[i] = r2[i]; u[i] = u2[i]; }
    }
    for (int i = 0; i < 3; i++) {
        state.overridePos[i] = pos[i];
        state.overrideFwd[i] = f[i];
        state.overrideRight[i] = r[i];
        state.overrideUp[i] = u[i];
    }
    state.forceCamPos = true;
}

bool CameraRig::LoadPath(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        CamKey k{}; k.fov = 0;
        int got = std::sscanf(line, "%f %f %f %f %f %f %f %f %f", &k.t, &k.p[0], &k.p[1], &k.p[2],
                              &k.l[0], &k.l[1], &k.l[2], &k.roll, &k.fov);
        if (got >= 7) { if (got < 8) k.roll = 0; camKeys.push_back(k); }
    }
    std::fclose(f);
    return camKeys.size() >= 1;
}

void CameraRig::SetPathBase(const float c[3], const float o[3]) {
    const float R = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]), h = std::fmax(std::sqrt(o[0] * o[0] + o[2] * o[2]), 1e-3f);
    const float x[3] = {o[2] / h, 0.0f, -o[0] / h}, z[3] = {o[0] / R, o[1] / R, o[2] / R};
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int j = 0; j < 3; j++) { pathC[j] = c[j]; pathX[j] = x[j] * R; pathY[j] = y[j] * R; pathZ[j] = z[j] * R; }
}

void CameraRig::ApplyPath(float t) {
    // Катмулл-Ром по ключам: и позиция, и точка взгляда
    const int n = (int)camKeys.size();
    int i = 0;
    while (i + 1 < n && camKeys[i + 1].t <= t) i++;
    const CamKey& k1 = camKeys[i];
    const CamKey& k2 = camKeys[(std::min)(i + 1, n - 1)];
    const CamKey& k0 = camKeys[(std::max)(i - 1, 0)];
    const CamKey& k3 = camKeys[(std::min)(i + 2, n - 1)];
    float u = (k2.t > k1.t) ? std::fmin(std::fmax((t - k1.t) / (k2.t - k1.t), 0.0f), 1.0f) : 0.0f;
    auto cr = [u](float a, float b, float c, float d) {
        return 0.5f * (2.0f * b + (-a + c) * u + (2.0f * a - 5.0f * b + 4.0f * c - d) * u * u + (-a + 3.0f * b - 3.0f * c + d) * u * u * u);
    };
    float p[3], l[3];
    for (int j = 0; j < 3; j++) {
        p[j] = cr(k0.p[j], k1.p[j], k2.p[j], k3.p[j]);
        l[j] = cr(k0.l[j], k1.l[j], k2.l[j], k3.l[j]);
    }
    float wp[3], wl[3];
    for (int j = 0; j < 3; j++) {
        wp[j] = pathC[j] + pathX[j] * p[0] + pathY[j] * p[1] + pathZ[j] * p[2];
        wl[j] = pathC[j] + pathX[j] * l[0] + pathY[j] * l[1] + pathZ[j] * l[2];
    }
    float s = u * u * (3.0f - 2.0f * u);
    float roll = k1.roll + (k2.roll - k1.roll) * s;
    if (k1.fov > 0 && k2.fov > 0) state.fovDeg = k1.fov + (k2.fov - k1.fov) * s;
    Place(wp, wl, roll * 0.01745329f);
}
