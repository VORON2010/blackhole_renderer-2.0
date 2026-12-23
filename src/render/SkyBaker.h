#pragma once
#include <glad/glad.h>
#include "State.h"
#include "TextureLibrary.h"

// Небо «Туманности» (SkyBake.glsl): куб, считается плитками по нескольку за кадр.
class SkyBaker {
public:
    explicit SkyBaker(const TextureLibrary& t) : tex(t) {}
    void Init(GLuint quad);
    void Update(const SimulationState& state);
    void Bind(GLuint prog, int unit, const SkySettings& sky) const;    // g_deepSky, g_skyDeep

private:
    static constexpr int SKY_N = 3072, SKY_T = 256;
    void UpdateDeepSky(int seed, int style, bool now);

    const TextureLibrary& tex;
    GLuint VAO = 0;
    GLuint skyProg = 0, deepSky = 0, skyFbo = 0;
    GLuint lagTex = 0;                       // раскладка Лагуны: газ, пыль, яркие звёзды
    int lagN[3] = {0, 0, 0};
    void LoadLagoon();
    int skyStep = 0, skyBaked = -1;
};
