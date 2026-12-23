#pragma once
#include "State.h"
#include "CameraRig.h"

// Виды на саму дыру: M87*, двойная, звезда рядом, разрыв звезды (камера следит сама).
class HoleDirector {
public:
    HoleDirector(SimulationState& s, CameraRig& c) : state(s), cam(c) {}
    void UpdateViews(float dt);
    void UpdateEhtBeam();            // ширина луча телескопа на экране
private:
    void UpdateTdeCamera(float dt);
    SimulationState& state;
    CameraRig& cam;
    float tdeCamP[3] = {0, 0, 0}, tdeCamT[3] = {0, 0, 0}, tdeCamDir[3] = {0, 0, 1};
    bool tdeCamInit = false;
};
