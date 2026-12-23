#pragma once
#include "State.h"
#include "ShotOptions.h"
#include "CameraRig.h"

struct GLFWwindow;

// Падение по геодезической и то, что за сингулярностью: тессеракт или фрактал.
class FallDirector {
public:
    FallDirector(SimulationState& s, const ShotOptions& o, CameraRig& c) : state(s), opt(o), cam(c) {}
    void UpdateFlight(GLFWwindow* window, int frame, float dt);
    void UpdateTesseract(int frame, float dt);
    void ToggleTesseract();          // вручную: провалиться в тессеракт или выбраться обратно
    void Reset() { tessDir = 0.0f; tessTeleported = false; }
private:
    SimulationState& state;
    const ShotOptions& opt;
    CameraRig& cam;
    float tessDir = 0.0f;            // +1 падаем внутрь, -1 выходим, 0 стоим
    bool tessTeleported = false;
};
