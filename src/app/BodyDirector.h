#pragma once
#include "State.h"
#include "ShotOptions.h"
#include "CameraRig.h"

// Тела сцены по запросам из панели: готовые наборы, добавление новых, виды на планеты и кольца.
class BodyDirector {
public:
    BodyDirector(SimulationState& s, ShotOptions& o, CameraRig& c) : state(s), opt(o), cam(c) {}
    void HandleRequests();           // набор тел, новое тело
    void UpdateViews();              // поставить камеру к телу, кольцу или поясу
    void KeepOriginNearCamera();     // реальный масштаб: числа огромные, начало координат - у камеры
private:
    void AddByType();
    void AddByMass();
    void ViewRingOrBelt();
    void ViewBody();
    SimulationState& state;
    ShotOptions& opt;
    CameraRig& cam;
};
