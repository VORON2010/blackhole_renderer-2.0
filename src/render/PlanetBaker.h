#pragma once
#include <glad/glad.h>
#include "State.h"
#include "TextureLibrary.h"

// Запечённые процедурные планеты (PlanetBake.glsl, GasBake.glsl): цвет с облаками и рельеф,
// по слою на планету. Слои достаются тем, кто крупнее на экране.
class PlanetBaker {
public:
    explicit PlanetBaker(const TextureLibrary& t) : tex(t) {}
    void Init(GLuint quad);
    void Update(SimulationState& state);
    float SlotOf(int body) const { return body < 64 ? (float)bakeSlotOf[body] : -1.0f; }

    GLuint bakeAlb = 0, bakeRel = 0;

private:
    static const int BAKE_W = 4096, BAKE_H = 2048, BAKE_N = 12;
    void BakePlanet(const Body& b, int slot);

    const TextureLibrary& tex;
    GLuint VAO = 0;
    GLuint gasProg = 0, gasTex[2] = {0, 0}, gasFbo[2] = {0, 0};   // течение облачных планет (GasBake.glsl)
    GLuint bakeProg = 0, bakeHeight = 0, bakeFbo0 = 0, bakeFbo1 = 0;
    unsigned long long bakeKey[BAKE_N] = {};
    int bakeLastUse[BAKE_N] = {};
    int bakeSlotOf[64];
    int bakeFrame = 0;
};
