#pragma once
#include <glad/glad.h>
#include "State.h"

// Моменты прошлого для тессеракта: последние кадры окна, уменьшенные, по кругу.
class SnapshotRing {
public:
    void Capture(const SimulationState& st);     // запомнить задний буфер
    int Count() const { return snapCount; }
    GLuint Texture() const { return snapArr; }
private:
    static const int SNAP_W = 320, SNAP_H = 180, SNAP_N = 12;
    GLuint snapArr = 0, snapFbo = 0, snapTex = 0;
    int snapCount = 0, snapNext = 0;
};
