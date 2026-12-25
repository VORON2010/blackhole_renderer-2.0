#include "NebulaBaker.h"
#include "Shader.h"
#include "SkyObjects.h"
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include "stb_image.h"

void NebulaBaker::Init(GLuint quad) {
    VAO = quad;
    std::string neb = readAsset("NebBake.glsl");
    if (!neb.empty()) nebProg = createProgramCached("#version 330 core\nlayout (location = 0) in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n", neb);
    if (!nebProg) std::cerr << "NebBake link failed\n";
}

// Туманность, к которой подлетели: крупный объём считается срезами по нескольку за кадр.
void NebulaBaker::UpdateNebula(const float c[3], float R, int slot, float seed, bool rim, bool now) {
    if (!nebProg) return;
    const float key[7] = {c[0], c[1], c[2], R, (float)slot, seed, rim ? 1.0f : 0.0f};
    if (std::memcmp(key, nebKey, sizeof key) != 0) { std::memcpy(nebKey, key, sizeof key); nebZ = 0; }
    if (nebZ < 0 || nebZ > 3 * NEB_N) return;
    if (!nebFbo) {
        for (GLuint* t : {&nebZones, &nebCal}) {
            glGenTextures(1, t); glBindTexture(GL_TEXTURE_2D, *t);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 40, 40, 0, GL_RGBA, GL_FLOAT, nullptr);
        int zw = 0, zh = 0, zn = 0;
        stbi_set_flip_vertically_on_load(0);
        unsigned char* z = stbi_load("assets/sky/neb_zones.png", &zw, &zh, &zn, 3);
        if (!z) z = stbi_load("../assets/sky/neb_zones.png", &zw, &zh, &zn, 3);
        if (!z) std::cerr << "neb_zones.png not found\n";
        glBindTexture(GL_TEXTURE_2D, nebZones);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (z) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, zw, zh, 0, GL_RGB, GL_UNSIGNED_BYTE, z);
        stbi_image_free(z);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &nebFbo);
        glGenTextures(2, nebTex);
        for (int k = 0; k < 2; k++) {
            glBindTexture(GL_TEXTURE_3D, nebTex[k]);
            for (int l = 0; l < (k ? 1 : 5); l++) glTexImage3D(GL_TEXTURE_3D, l, GL_RGBA8, NEB_N >> l, NEB_N >> l, NEB_N >> l, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, k ? 0 : 4);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, k ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_CLAMP_TO_EDGE);
        }
        glBindTexture(GL_TEXTURE_3D, 0);
    }
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    glUseProgram(nebProg);
    glBindVertexArray(VAO);
    glViewport(0, 0, NEB_N, NEB_N);
    auto U = [&](const char* n) { return glGetUniformLocation(nebProg, n); };
    const int cls = slot < 15 ? slot : (slot < 17 ? 5 : (slot == 17 ? 2 : (slot == 18 ? 7 : (slot == 19 ? 8 : (slot == 23 ? 4 : (slot == 28 ? 3 : (slot > 23 ? 5 : 1)))))));   // как NebClass
    glUniform1f(U("u_size"), (float)NEB_N);
    glUniform1i(U("u_slot"), slot); glUniform1i(U("u_cls"), cls); glUniform1f(U("u_seed"), seed); glUniform1f(U("u_rim"), rim ? 1.0f : 0.0f);
    glUniform1f(U("u_volN"), (float)tex.dsVolN); glUniform1f(U("u_volD"), (float)tex.dsVolD);
    glUniform1f(U("u_dist"), skyobj::kNebView * 1.2f);           // куб объёма - 1/1.2 радиуса
    glUniform1f(U("u_gain"), skyobj::kVolGain[slot]);
    const char* nm[6] = {"u_vol", "u_surf", "u_noise", "u_a", "u_zones", "u_cal"};
    for (int k = 0; k < 6; k++) glUniform1i(U(nm[k]), k);
    glBindFramebuffer(GL_FRAMEBUFFER, nebFbo);
    GLenum db = GL_COLOR_ATTACHMENT0;
    // шаги: N срезов газа, N срезов света, калибровка, N срезов с поправкой (снова в nebTex[0])
    for (int todo = now ? 3 * NEB_N + 1 : 14; todo > 0 && nebZ <= 3 * NEB_N; todo--, nebZ++) {
        const int pass = nebZ < NEB_N ? 0 : (nebZ < 2 * NEB_N ? 1 : (nebZ == 2 * NEB_N ? 2 : 3));
        const int z = pass == 3 ? nebZ - 2 * NEB_N - 1 : nebZ % NEB_N;
        if (z == 0 && pass == 1) { glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_3D, nebTex[0]); glGenerateMipmap(GL_TEXTURE_3D); }
        // цель прохода к чтению подключена быть не должна
        const GLuint tx[4] = {tex.dsVol, tex.dsSurf, tex.gnoiseTex, pass == 0 ? 0 : nebTex[pass == 1 ? 0 : 1]};
        for (int k = 0; k < 4; k++) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_3D, tx[k]); }
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, nebZones);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, pass == 3 ? nebCal : 0);
        if (pass == 2) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, nebCal, 0);
        else glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, nebTex[pass == 1 ? 1 : 0], 0, z);
        const int side = pass == 2 ? 40 : NEB_N;
        glViewport(0, 0, side, side);
        glDrawBuffers(1, &db);
        glUniform1i(U("u_pass"), pass); glUniform1f(U("u_z"), (float)z);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        if ((nebZ & 15) == 15 || pass == 2) { if (now) glFinish(); else glFlush(); }
    }
    // грубые уровни готового объёма: по ним луч проскакивает пустоту (DeepSky.glsl)
    if (nebZ == 3 * NEB_N + 1) { glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_3D, nebTex[0]); glGenerateMipmap(GL_TEXTURE_3D); }
    for (int k = 4; k < 6; k++) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_2D, 0); }
    for (int k = 0; k < 4; k++) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_3D, 0); }
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

void NebulaBaker::Update(const SimulationState& state) {
    if (state.skyVolumes) {
        // самая крупная на небе туманность; пока она меньше ~10 градусов, хватает грубого объёма
        float best = 0.09f, bc[3] = {0, 0, 0}, bR = 0.0f, bs = 0.0f; int bslot = -1;
        auto look = [&](skyobj::V3 p, float R, int slot, float seed, float prefer) {
            if (!skyobj::HiBake(slot)) return;
            float dx = p.x - state.camPos[0], dy = p.y - state.camPos[1], dz = p.z - state.camPos[2];
            float q = R / std::fmax(std::sqrt(dx * dx + dy * dy + dz * dz), 1.0f);
            q *= prefer;
            if (q > best) { best = q; bc[0] = p.x; bc[1] = p.y; bc[2] = p.z; bR = R; bslot = slot; bs = seed; }
        };
        for (int i = 0; i < skyobj::kVolN; i++) {
            const skyobj::VolDesc& v = skyobj::kVols[i];
            if (v.type != skyobj::VT_PHOTO) continue;
            skyobj::VolPlace p = skyobj::Place(v, state.skySeed);
            look(p.c, p.R, skyobj::PhotoSlot(v.obj), (float)v.obj, state.skyPlace == v.obj + 1 ? 4.0f : 1.0f);      // к чему прилетели, то и крупно, даже если рядом облако больше
        }
        for (int q = skyobj::kRandGalN; q < skyobj::kRandNebN; q++) {
            const skyobj::RandNeb rn = skyobj::CatalogObj(q, state.skySeed);
            if (rn.type == skyobj::VT_PHOTO) look(rn.c, rn.R, (int)(rn.axis.x + 0.5f), rn.seed, state.skyPlace == skyobj::kCount + q + 1 ? 4.0f : 1.0f);
        }
        if (bslot >= 0) UpdateNebula(bc, bR, bslot, bs, state.catRim && bslot == 7, state.bakeAll);
    }
}

void NebulaBaker::Bind(GLuint prog, int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_3D, nebTex[0]);
    glUniform1i(glGetUniformLocation(prog, "g_hiVol"), unit);
    glUniform4f(glGetUniformLocation(prog, "g_hiC"), nebKey[0], nebKey[1], nebKey[2], nebZ > 3 * NEB_N ? 1.0f : 0.0f);
}
