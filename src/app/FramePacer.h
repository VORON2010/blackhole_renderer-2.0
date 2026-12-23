#pragma once
#include "State.h"
#include "ShotOptions.h"

struct GLFWwindow;

// Сколько работы давать видеокарте: масштаб рендера и предел кадров в секунду.
class FramePacer {
public:
    FramePacer(SimulationState& s, const ShotOptions& o) : state(s), opt(o) {}
    float RenderScale(float wanted, int frame, float dt);
    void Wait(GLFWwindow* window);
private:
    SimulationState& state;
    const ShotOptions& opt;
};
