#pragma once
#include "State.h"
#include "CameraRig.h"

// Дорога к объектам неба: телепорт, плавный перелёт и скорость камеры в пустоте.
class SkyTravel {
public:
    SkyTravel(SimulationState& s, CameraRig& c) : state(s), cam(c) {}
    void HandleRequests(int frame);      // teleportRequest, flyRequest
    void UpdateSpeed(float dt);
    void Step(float dt);                 // идущий перелёт
private:
    SimulationState& state;
    CameraRig& cam;
    // перелёт между объектами неба: откуда, куда, на что смотреть, масштабы у концов пути
    float flyP0[3] = {}, flyF0[3] = {0, 0, -1}, flyP1[3] = {}, flyC[3] = {}, flyA = 100.0f, flyB = 100.0f, flyFov0 = 60.0f;
    int flyPlace = 0;
};
