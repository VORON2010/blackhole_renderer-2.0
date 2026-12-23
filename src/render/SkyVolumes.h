#pragma once
#include <glad/glad.h>
#include "State.h"

// Галактики и туманности в пространстве: каждый кадр отбирает из каталога (SkyObjects.h)
// до 48 самых заметных и отдаёт их шейдеру от ближних к дальним.
class SkyVolumes {
public:
    void Upload(GLuint prog, const SimulationState& state, int renderW, int renderH);
    float Far() const { return nebFar; }     // 0 - камера у туманности, 1 - далеко от всех
private:
    float nebFar = 1.0f;
};
