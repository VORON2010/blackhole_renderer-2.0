#pragma once
// Диск и струи - это обед. Нет газа - дыра тёмная, видно лишь искажённое небо. Упал газ -
// диск разгорается и расползается наружу, за ним, с запозданием, просыпаются струи; съела - гаснет.
#include "State.h"
#include <algorithm>
#include <cmath>

namespace feeding {

inline void Step(SimulationState& s, float dt) {
    if (s.feedRequest) { s.feedRequest = false; s.meal = std::fmin(s.meal + 1.0f, 3.0f); }
    // порции хватает секунд на сорок; пока диск полный, ест быстрее всего
    s.meal = std::fmax(s.meal - dt * 0.026f * (0.3f + 0.7f * s.diskLevel), 0.0f);
    float want = s.diskOn ? 1.0f : std::fmin(s.meal / 0.35f, 1.0f);
    if (s.tdeOn) want = std::fmax(want, std::fmin(1.6f * s.feed, 1.0f));      // разорванная звезда - тоже еда
    auto ramp = [](float x, float a, float b) { x = std::fmin(std::fmax((x - a) / (b - a), 0.0f), 1.0f); return x * x * (3.0f - 2.0f * x); };
    if (s.diskSnap) { s.diskSnap = false; s.diskLevel = want; s.jetLevel = s.jetsOn ? ramp(want, 0.45f, 0.95f) : 0.0f; return; }
    s.diskLevel += (want - s.diskLevel) * (1.0f - std::exp(-dt / (want > s.diskLevel ? 3.5f : 5.0f)));
    if (std::fabs(want - s.diskLevel) < 0.004f) s.diskLevel = want;
    float jet = s.jetsOn ? ramp(s.diskLevel, 0.45f, 0.95f) : 0.0f;
    s.jetLevel += (jet - s.jetLevel) * (1.0f - std::exp(-dt / 2.5f));
    if (std::fabs(jet - s.jetLevel) < 0.004f) s.jetLevel = jet;
}

} // namespace feeding
