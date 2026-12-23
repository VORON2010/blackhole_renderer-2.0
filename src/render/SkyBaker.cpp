#include "SkyBaker.h"
#include "Shader.h"
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <sstream>

void SkyBaker::Init(GLuint quad) {
    VAO = quad;
    std::string dsk = readAsset("SkyBake.glsl");
    if (!dsk.empty()) skyProg = createProgramCached("#version 330 core\nlayout (location = 0) in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n", dsk);
    if (!skyProg) std::cerr << "SkyBake link failed\n";
    LoadLagoon();
}

// assets/sky/lagoon.txt: строки «вид и шесть чисел»; в текстуре по две строки на каждый вид
void SkyBaker::LoadLagoon() {
    std::istringstream in(readAsset("sky/lagoon.txt"));
    std::vector<float> rows[3];
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        char kind = 0; float v[8] = {};
        ls >> kind;
        for (float& x : v) if (!(ls >> x)) break;
        const int r = kind == 'G' ? 0 : (kind == 'D' ? 1 : (kind == 'S' ? 2 : -1));
        if (r >= 0) { rows[r].insert(rows[r].end(), v, v + 8); lagN[r]++; }
    }
    const int W = std::max({lagN[0], lagN[1], lagN[2], 1});
    std::vector<float> px((size_t)W * 6 * 4, 0.0f);
    for (int r = 0; r < 3; r++) for (int i = 0; i < lagN[r]; i++) for (int k = 0; k < 8; k++)
        px[((size_t)(r * 2 + k / 4) * W + i) * 4 + k % 4] = rows[r][i * 8 + k];
    glGenTextures(1, &lagTex);
    glBindTexture(GL_TEXTURE_2D, lagTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, W, 6, 0, GL_RGBA, GL_FLOAT, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

// Небо «Туманности»: шесть граней куба плитками, чтобы видеокарта не вставала на секунды.
void SkyBaker::UpdateDeepSky(int seed, int style, bool now) {
    if (!skyProg) return;
    const int T = SKY_N / SKY_T, total = 6 * T * T;
    if (!deepSky) {
        glGenTextures(1, &deepSky); glGenFramebuffers(1, &skyFbo);
        glBindTexture(GL_TEXTURE_CUBE_MAP, deepSky);
        std::vector<unsigned char> zero((size_t)SKY_N * SKY_N * 4, 0);
        for (int f = 0; f < 6; f++) glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA8, SKY_N, SKY_N, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero.data());
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE);
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, deepSky);
    const int key = seed * 2 + style;
    if (skyBaked != key) {
        skyBaked = key; skyStep = 0;
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    if (skyStep >= total) { glBindTexture(GL_TEXTURE_CUBE_MAP, 0); return; }
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    glUseProgram(skyProg); glBindVertexArray(VAO); glBindFramebuffer(GL_FRAMEBUFFER, skyFbo);
    auto U = [&](const char* n) { return glGetUniformLocation(skyProg, n); };
    glUniform1f(U("u_size"), (float)SKY_N); glUniform1f(U("u_seed"), (float)seed); glUniform1i(U("u_noise"), 0); glUniform1i(U("u_k"), 24); glUniform1i(U("u_style"), style);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_3D, tex.gnoiseTex);
    glUniform1i(U("u_lag"), 1); glUniform1i(U("u_gasN"), lagN[0]); glUniform1i(U("u_dustN"), lagN[1]); glUniform1i(U("u_starN"), lagN[2]);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, lagTex); glActiveTexture(GL_TEXTURE0);
    GLenum db = GL_COLOR_ATTACHMENT0;
    glViewport(0, 0, SKY_N, SKY_N); glEnable(GL_SCISSOR_TEST);
    for (int todo = now ? total : 1; todo > 0 && skyStep < total; todo--, skyStep++) {
        const int f = skyStep / (T * T), k = skyStep % (T * T);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, deepSky, 0);
        glDrawBuffers(1, &db);
        glScissor(k % T * SKY_T, k / T * SKY_T, SKY_T, SKY_T);
        glUniform1i(U("u_face"), f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        if (now) glFinish(); else glFlush();
    }
    glDisable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_3D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, deepSky);
    if (skyStep >= total) { glGenerateMipmap(GL_TEXTURE_CUBE_MAP); glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); }
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

void SkyBaker::Update(const SimulationState& state) {
    if (state.skyMode >= 3 && state.showBackground) UpdateDeepSky(state.skySeed, state.skyMode == 4 ? 1 : 0, state.bakeAll);
}

void SkyBaker::Bind(GLuint prog, int unit, const SkySettings& state) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_CUBE_MAP, deepSky);
    glUniform1i(glGetUniformLocation(prog, "g_deepSky"), unit);
    glUniform1i(glGetUniformLocation(prog, "g_skyDeep"), state.skyMode >= 3 && deepSky ? 1 : 0);
}
