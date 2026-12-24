#include "FallDirector.h"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <cmath>
#include "Tesseract.h"
#include "Binary.h"
#include "FreeFall.h"

void FallDirector::UpdateFlight(GLFWwindow* window, int frame, float dt) {
    // запросы из панели / клавиши (позиция камеры с GPU появляется через пару кадров)
    if (state.ffRequest != 0 && frame < 8) return;
    if (state.ffRequest != 0 && !opt.shotPath.empty()) state.forceCamPos = false;   // в тесте отпускаем стартовую камеру
    if (state.ffRequest == 1) { freefall::Start(state, state.camFwd, state.ffSpeed); state.freeFall = true; }
    if (state.ffRequest == 2) { if (freefall::StartOrbit(state)) state.freeFall = true; }
    if (state.ffRequest == -1) { state.ff.active = false; state.freeFall = false; state.forcePosOnly = false; }
    state.ffRequest = 0;
    state.uniSignRequest = 0.0f;

    float thrust[3] = {0, 0, 0};
    if (state.ff.active && window) {
        // двигатель: WASD/RF толкают вдоль взгляда камеры
        float f[3] = {state.camFwd[0], state.camFwd[1], state.camFwd[2]};
        float r[3] = {-f[2], 0.0f, f[0]};
        float rl = std::sqrt(r[0]*r[0] + r[2]*r[2]) + 1e-6f; r[0] /= rl; r[2] /= rl;
        float u[3] = {r[1]*f[2] - r[2]*f[1], r[2]*f[0] - r[0]*f[2], r[0]*f[1] - r[1]*f[0]};
        auto key = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS && !ImGui::GetIO().WantCaptureKeyboard; };
        float a = state.ffThrust;
        for (int i = 0; i < 3; i++) {
            if (key(GLFW_KEY_W)) thrust[i] += a * f[i];
            if (key(GLFW_KEY_S)) thrust[i] -= a * f[i];
            if (key(GLFW_KEY_D)) thrust[i] += a * r[i];
            if (key(GLFW_KEY_A)) thrust[i] -= a * r[i];
            if (key(GLFW_KEY_R)) thrust[i] += a * u[i];
            if (key(GLFW_KEY_F)) thrust[i] -= a * u[i];
        }
    }
    if (state.ff.active) {
        freefall::Step(state, dt, state.ffTimeScale, thrust);
        for (int i = 0; i < 3; i++) state.overridePos[i] = state.camPos[i];
        state.forcePosOnly = true;
    }

    // часы: своё время и время далёкого наблюдателя, в секундах при массе massSun
    freefall::Readout ro = freefall::Read(state);
    double tUnit = 9.85e-6 * state.massSun;            // Rs/c главной дыры при bhSize = 1
    double dTau = (double)dt * state.ffTimeScale;
    if (state.tessBlend < 0.5f) {
        state.clockTau += dTau * tUnit;
        state.clockFar += dTau * (ro.dtdtau > 0.0 ? ro.dtdtau : 0.0) * tUnit;
    }
    state.readR = (float)ro.r; state.readDtdtau = (float)ro.dtdtau; state.readCanHover = ro.canHover;
    // прилив на тело длиной 2 м, в g
    double L = 2953.0 * state.massSun / 1.0;            // единица длины в метрах
    state.readTidalG = (float)(ro.tidal / (tUnit * tUnit) * L * (2.0 / L) / 9.81);

    // как камера видит мир: со своей скоростью, падающая с нуля или неподвижная
    if (state.ff.active) {
        freefall::Holes hs = freefall::MakeHoles(state);
        double dx[4], dp[3]; freefall::Deriv(hs, state.ff.x, state.ff.p, dx, dp);
        for (int i = 0; i < 3; i++) state.camVel[i] = (float)(dx[i] / dx[3]);
        state.obsMode = 2;
    } else {
        state.obsMode = ro.canHover ? 0 : 1;   // в эргосфере и под горизонтом висеть нельзя
    }
}

void FallDirector::UpdateTesseract(int frame, float dt) {
    // по физике за сингулярность не проваливаемся: дальше только то, что считает ОТО
    if (state.interiorMode == 2 && state.tessRequest > 0) state.tessRequest = 0;
    if (state.tessRequest > 0 && state.tessBlend < 0.5f) { tessDir = 1.0f; tessTeleported = false; }
    if (state.tessRequest < 0) { tessDir = -1.0f; state.tessForce = false; }
    state.tessRequest = 0;
    if (state.tessForce) { state.tessBlend = 1.0f; tessDir = 0.0f; }

    // Падение начинается, когда камера ушла под внешний горизонт глубже чем на 15%.
    float m = 0.5f * state.bhSize;
    float a = state.spin * m, q = state.q * m;
    float disc = m * m - a * a - q * q;
    float rPlus = disc > 0.0f ? m + std::sqrt(disc) : m;
    // в двойной камера считается от каждой дыры: под горизонт можно нырнуть в любую
    binary::Derived bd = binary::Compute(state);
    float c1[3], c2[3];
    for (int i = 0; i < 3; i++) {
        c1[i] = state.camPos[i] - (state.binary ? bd.r1[i] : 0.0f);
        c2[i] = state.camPos[i] - bd.r2[i];
    }
    float r = std::sqrt(c1[0]*c1[0] + c1[1]*c1[1] + c1[2]*c1[2]);
    float rTo2 = std::sqrt(c2[0]*c2[0] + c2[1]*c2[1] + c2[2]*c2[2]);
    bool under2 = state.binary && rTo2 < 0.85f * binary::Horizon(bd.m2, state.bh2Spin);
    (void)rPlus; (void)under2;
    // Тессеракт начинается только там, где кончается ОТО: в самой сингулярности.
    // При падении по геодезической это кольцо, при полёте на WASD - близость к нему.
    float aRing = state.spin * m;
    float rho = std::sqrt(c1[0]*c1[0] + c1[2]*c1[2]);
    float dRing = std::sqrt(c1[1]*c1[1] + (rho - aRing)*(rho - aRing));
    bool atSingularity = state.ff.hitSingularity || (!state.ff.active && dRing < 0.03f * m && r < m);
    if (state.tessEnabled && state.interiorMode != 2 && tessDir == 0.0f && state.tessBlend < 0.01f && frame > 10 && atSingularity) {
        tessDir = 1.0f; tessTeleported = false;
        state.ff.active = false; state.ff.hitSingularity = false; state.freeFall = false; state.forcePosOnly = false;
    }

    const float fallTime = 2.6f;   // сколько длится провал
    if (tessDir != 0.0f) {
        state.tessBlend += tessDir * dt / fallTime;
        if (state.tessBlend >= 1.0f) { state.tessBlend = 1.0f; tessDir = 0.0f; }
        if (state.tessBlend <= 0.0f) { state.tessBlend = 0.0f; tessDir = 0.0f; }
    }
    // На входе: когда картинка снаружи уже не видна, переносим камеру в начало решётки.
    if (state.tessBlend >= 1.0f && !tessTeleported && !state.playCinematic && !opt.shotCam) {
        if (state.interiorMode == 1) {   // фрактал: в центральной полости губки (она пустая при любом числе измерений)
            float p[3] = {0.12f, 0.18f, 0.6f}, t[3] = {1.2f, -0.2f, -0.4f};
            cam.Place(p, t);
        } else {
            float p[3] = {0.46f, 0.52f, 0.80f}, t[3] = {0.70f, 0.42f, -1.0f};
            cam.Place(p, t);
        }
        tessTeleported = true; cam.releaseFrames = 2;
    }
    // На выходе: возвращаем камеру наружу, лицом к дыре.
    if (tessDir < 0.0f && tessTeleported) {
        float p[3] = {-2.0f, 2.5f, 24.0f}, t[3] = {0.0f, 0.0f, 0.0f};
        cam.Place(p, t);
        state.uniSignRequest = state.exitOtherUniverse ? -1.0f : 1.0f;
        tessTeleported = false; cam.releaseFrames = 2;
    }
    if (state.quasarViewRequest) {
        state.quasarViewRequest = false;
        float R = state.outerRadiusRs;
        // квазар: издалека, наискосок, струя уходит в левый верхний угол
        float p[3] = {-0.40f * R, 1.29f * R, 1.98f * R}, tg[3] = {0.0f, 0.0f, 0.0f}, roll = 0.0f;
        if (state.diskMode == 1) roll = -0.80f;
        if (state.diskMode == 0) { float k = R / 20.0f; p[0] = -2.0f * k; p[1] = 2.5f * k; p[2] = 24.0f * k; }
        if (state.diskMode == 2) { float k = std::fmax(R / 12.0f, 1.0f); p[0] = 0.0f; p[1] = 1.9f * k; p[2] = 24.0f * k; }   // почти вдоль диска, как в фильме
        cam.Place(p, tg, roll);
        cam.releaseFrames = 2;
    }
    if (cam.releaseFrames > 0 && --cam.releaseFrames == 0 && !state.playCinematic && (opt.shotPath.empty() || opt.holdKeyFrom > 0)) state.forceCamPos = false;

    if (state.tessBlend > 0.0f) state.tessTime += dt;
    tess::ComputeFrame(state);
}

void FallDirector::ToggleTesseract() {
    if (state.tessBlend > 0.5f || tessDir > 0.0f) { tessDir = -1.0f; state.tessForce = false; }
    else { tessDir = 1.0f; tessTeleported = false; }
}
