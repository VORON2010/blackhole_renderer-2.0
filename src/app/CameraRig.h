#pragma once
#include <vector>
#include "State.h"

// Ставит камеру: разово (с отпусканием через releaseFrames кадров) или по ключам из файла.
class CameraRig {
public:
    explicit CameraRig(SimulationState& s) : state(s) {}
    void Place(const float pos[3], const float target[3], float roll = 0.0f);
    // --campath: камера по ключам из файла
    bool LoadPath(const char* path);
    void ApplyPath(float t);
    bool HasPath() const { return !camKeys.empty(); }
    // путь вокруг объекта неба: (0,0,1) - обычная точка обзора, y - вверх
    void SetPathBase(const float c[3], const float o[3]);

    int releaseFrames = 0;       // через сколько кадров вернуть камеру мыши и клавишам
private:
    struct CamKey { float t, p[3], l[3], roll, fov; };
    std::vector<CamKey> camKeys;
    float pathC[3] = {0, 0, 0}, pathX[3] = {1, 0, 0}, pathY[3] = {0, 1, 0}, pathZ[3] = {0, 0, 1};
    SimulationState& state;
};
