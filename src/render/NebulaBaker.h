#pragma once
#include <glad/glad.h>
#include "State.h"
#include "TextureLibrary.h"

// Ближайшая туманность крупно (NebBake.glsl): объём считается на видеокарте срезами,
// по нескольку за кадр, когда к ней подлетают.
class NebulaBaker {
public:
    explicit NebulaBaker(const TextureLibrary& t) : tex(t) {}
    void Init(GLuint quad);
    void Update(const SimulationState& state);
    void Bind(GLuint prog, int unit) const;      // g_hiVol и g_hiC

private:
    static const int NEB_N = 416;
    void UpdateNebula(const float c[3], float R, int slot, float seed, bool rim, bool now);

    const TextureLibrary& tex;
    GLuint VAO = 0;
    GLuint nebProg = 0, nebTex[2] = {0, 0}, nebFbo = 0, nebZones = 0, nebCal = 0;   // 0 - до света, 1 - готовая
    float nebKey[7] = {0, 0, 0, 0, 0, 0, 0};    // центр, радиус, слот, зерно, кромка
    int nebZ = -1;                              // сколько срезов готово, -1 - нечего считать
};
