#include "FramePacer.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <cmath>
#include <cstdio>
#include <thread>
#include <chrono>

float FramePacer::RenderScale(float actualRenderScale, int frame, float dt) {
    // фиксированное разрешение рендера: масштаб от высоты окна, выше 1 - суперсэмплинг
    if (state.resPreset > 0 && state.viewH > 0 && !(state.recording && state.offlineRender)) {
        state.autoQuality = false;
        float k = (float)state.resHeight / (float)state.viewH;
        state.renderScale = k < 0.1f ? 0.1f : (k > 4.0f ? 4.0f : k);
        actualRenderScale = state.renderScale;
    }
    // за сингулярностью свет трассируется путями - это дорого, считаем в половину экрана
    if (state.interiorMode <= 1 && state.tessBlend > 0.99f && !(state.recording && state.offlineRender))
        actualRenderScale = std::fmin(actualRenderScale, 0.5f);
    // Авто-качество: время трассировки растёт как площадь кадра, поэтому масштаб
    // меняем как корень из отношения бюджета к замеру. Шагами по 0.05 и не чаще
    // раза в 0.7 с - пересоздание буферов не бесплатно.
    static float ema = 0.0f, since = 0.0f;
    bool live = (opt.shotPath.empty() || opt.autoqTest) && !(state.recording && state.offlineRender);
    if (state.autoQuality && live && state.gpuTraceMs > 0.0f) {
        ema = ema <= 0.0f ? state.gpuTraceMs : ema + (state.gpuTraceMs - ema) * 0.1f;
        since += dt;
        if (since > 0.7f) {
            since = 0.0f;
            float budget = 1000.0f / std::fmax(state.targetFps, 10.0f) * 0.8f;
            float want = state.autoScale * std::sqrt(budget / std::fmax(ema, 0.1f));
            want = std::fmin(std::fmax(want, 0.5f), state.renderScale);
            want = std::floor(want * 20.0f + 0.5f) / 20.0f;
            // вверх осторожнее, чтобы не качало туда-сюда
            if (want < state.autoScale - 0.04f || want > state.autoScale + 0.09f) {
                if (want > state.autoScale) want = state.autoScale + 0.05f;
                state.autoScale = want;
                ema = 0.0f;
                if (opt.autoqTest) std::fprintf(stderr, "autoq frame %d scale %.2f\n", frame, want);
            }
        }
        actualRenderScale = std::fmin(actualRenderScale, state.autoScale);
    } else {
        state.autoScale = state.renderScale;
    }
    return actualRenderScale;
}

void FramePacer::Wait(GLFWwindow* window) {
    // Предел кадров: VSync выключен, и без паузы видеокарта гонит кадры на 100% - кулеры гудят.
    // Камера стоит и кадр накоплен - ещё реже; окно свёрнуто или в фоне - почти спим.
    static auto next = std::chrono::steady_clock::now();
    int cap = state.fpsCap;
    bool still = state.camMoving < 0.02f && !state.playCinematic;
    if (still && state.fpsIdle > 0 && (cap <= 0 || state.fpsIdle < cap)) cap = state.fpsIdle;
    if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) cap = 4;
    else if (!glfwGetWindowAttrib(window, GLFW_FOCUSED) && (cap <= 0 || cap > 15)) cap = 15;
    auto now = std::chrono::steady_clock::now();
    if (cap > 0) {
        next += std::chrono::microseconds(1000000 / cap);
        if (next < now - std::chrono::milliseconds(100)) next = now;     // отстали (тяжёлый кадр) - не догоняем рывком
        if (next > now) { glFinish(); std::this_thread::sleep_until(next); }
    } else next = now;
}
