#include "PlanetBaker.h"
#include "Shader.h"
#include "Bodies.h"
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include "../extern/glfw/deps/stb_image_write.h"

void PlanetBaker::Init(GLuint quad) {
    VAO = quad;
    std::string src = readAsset("PlanetBake.glsl");
    if (src.empty()) { std::cerr << "no PlanetBake.glsl\n"; return; }
    bakeProg = createProgramCached("#version 330 core\nlayout (location = 0) in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n", src);
    if (!bakeProg) { std::cerr << "PlanetBake link failed\n"; return; }
    std::string gas = readAsset("GasBake.glsl");
    if (!gas.empty()) gasProg = createProgramCached("#version 330 core\nlayout (location = 0) in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n", gas);
    if (!gasProg) std::cerr << "GasBake link failed\n";
    glGenTextures(2, gasTex); glGenFramebuffers(2, gasFbo);
    for (int k = 0; k < 2; k++) {
        glBindTexture(GL_TEXTURE_2D, gasTex[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, k ? GL_RGBA16F : GL_RGBA32F, 2048, 1024, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, gasFbo[k]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gasTex[k], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    int levels = 1; while ((BAKE_W >> levels) > 0) levels++;
    auto makeArr = [&](GLuint& t, GLenum fmt) {
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D_ARRAY, t);
        for (int l = 0; l < levels; l++) glTexImage3D(GL_TEXTURE_2D_ARRAY, l, fmt, ((BAKE_W >> l) > 0 ? (BAKE_W >> l) : 1), ((BAKE_H >> l) > 0 ? (BAKE_H >> l) : 1), BAKE_N, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, 8.0f);
    };
    makeArr(bakeAlb, GL_SRGB8_ALPHA8);
    makeArr(bakeRel, GL_RGBA8);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glGenTextures(1, &bakeHeight);
    glBindTexture(GL_TEXTURE_2D, bakeHeight);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, BAKE_W, BAKE_H, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &bakeFbo0);
    glBindFramebuffer(GL_FRAMEBUFFER, bakeFbo0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bakeHeight, 0);
    glGenFramebuffers(1, &bakeFbo1);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (int i = 0; i < BAKE_N; i++) { bakeKey[i] = 0; bakeLastUse[i] = -1000000; }
    for (int& s : bakeSlotOf) s = -1;
}

static unsigned long long BakeKeyOf(const Body& b) {
    // всё, от чего зависит карта: вид, зерно, параметры, температура (климат), размер
    unsigned long long h = 1469598103934665603ull;
    auto mix = [&](unsigned long long v) { h ^= v; h *= 1099511628211ull; };
    mix((unsigned)b.look); mix((unsigned)b.seed);
    for (float g : b.gen) mix((unsigned long long)(long long)std::lround(g * 1000.0f));
    mix((unsigned long long)(long long)std::lround(b.teqBake / 5.0f));
    mix((unsigned long long)(long long)std::lround(bodies::BakeRkm(b) / 50.0f));
    return h | 1ull;
}

void PlanetBaker::BakePlanet(const Body& b, int slot) {
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    glBindVertexArray(VAO);
    if (gasProg && bodies::CloudDeck(b.look)) {
        // облачные планеты: функция тока -> скорости -> прослеживание назад
        glUseProgram(gasProg);
        glUniform1i(glGetUniformLocation(gasProg, "u_look"), b.look);
        glUniform1f(glGetUniformLocation(gasProg, "u_seed"), (float)(b.seed % 100000));
        glUniform1f(glGetUniformLocation(gasProg, "u_teq"), b.teqBake);
        glUniform4f(glGetUniformLocation(gasProg, "u_gen1"), b.gen[4], b.gen[5], b.gen[6], b.gen[7]);
        glUniform1i(glGetUniformLocation(gasProg, "u_tex"), 0);
        glUniform1i(glGetUniformLocation(gasProg, "u_maps"), 1);
        glUniform1i(glGetUniformLocation(gasProg, "u_giants"), 2);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.planetArr);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.giantArr);
        glActiveTexture(GL_TEXTURE0);
        GLenum d1 = GL_COLOR_ATTACHMENT0, d2[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        for (int k = 0; k < 2; k++) {
            glBindFramebuffer(GL_FRAMEBUFFER, gasFbo[k]); glDrawBuffers(1, &d1);
            glViewport(0, 0, 2048, 1024);
            glUniform2f(glGetUniformLocation(gasProg, "u_size"), 2048.0f, 1024.0f);
            glUniform1i(glGetUniformLocation(gasProg, "u_pass"), k);
            glBindTexture(GL_TEXTURE_2D, k ? gasTex[0] : 0);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glFlush();
        }
        glViewport(0, 0, BAKE_W, BAKE_H);
        glUniform2f(glGetUniformLocation(gasProg, "u_size"), (float)BAKE_W, (float)BAKE_H);
        glEnable(GL_SCISSOR_TEST);
        for (int pass = 2; pass < 4; pass++) {
            glUniform1i(glGetUniformLocation(gasProg, "u_pass"), pass);
            if (pass == 2) { glBindFramebuffer(GL_FRAMEBUFFER, bakeFbo0); glDrawBuffers(1, &d1); }
            else {
                glBindFramebuffer(GL_FRAMEBUFFER, bakeFbo1);
                glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, bakeAlb, 0, slot);
                glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, bakeRel, 0, slot);
                glDrawBuffers(2, d2);
            }
            glBindTexture(GL_TEXTURE_2D, pass == 2 ? gasTex[1] : bakeHeight);
            for (int k = 0; k < 16; k++) { glScissor(0, BAKE_H * k / 16, BAKE_W, BAKE_H / 16); glDrawArrays(GL_TRIANGLES, 0, 6); glFlush(); }
        }
        glDisable(GL_SCISSOR_TEST);
    } else {
    glUseProgram(bakeProg);
    glViewport(0, 0, BAKE_W, BAKE_H);
    glUniform1i(glGetUniformLocation(bakeProg, "u_look"), b.look);
    glUniform1f(glGetUniformLocation(bakeProg, "u_seed"), (float)(b.seed % 100000));
    glUniform1f(glGetUniformLocation(bakeProg, "u_teq"), b.teqBake);
    glUniform1f(glGetUniformLocation(bakeProg, "u_rkm"), bodies::BakeRkm(b));
    glUniform4f(glGetUniformLocation(bakeProg, "u_gen0"), b.gen[0], b.gen[1], b.gen[2], b.gen[3]);
    glUniform4f(glGetUniformLocation(bakeProg, "u_gen1"), b.gen[4], b.gen[5], b.gen[6], b.gen[7]);
    glUniform2f(glGetUniformLocation(bakeProg, "u_size"), (float)BAKE_W, (float)BAKE_H);
    glUniform1f(glGetUniformLocation(bakeProg, "u_hScale"), bodies::BakeHScale(b));
    glUniform1i(glGetUniformLocation(bakeProg, "u_height"), 0);
    // настоящие карты как исходник: рельеф Марса и Луны, облака Земли, полосы гигантов
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.planetArr);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.earthArr);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.reliefArr);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(bakeProg, "u_maps"), 1);
    glUniform1i(glGetUniformLocation(bakeProg, "u_earth"), 2);
    glUniform1i(glGetUniformLocation(bakeProg, "u_rel"), 3);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, tex.moonArr); glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(bakeProg, "u_moons"), 4);
    glEnable(GL_SCISSOR_TEST);
    // по полосам: один огромный вызов может упереться в сторожевой таймер драйвера
    const int strips = 32;
    for (int pass = 0; pass < 2; pass++) {
        glUniform1i(glGetUniformLocation(bakeProg, "u_pass"), pass);
        if (pass == 0) {
            glBindFramebuffer(GL_FRAMEBUFFER, bakeFbo0);
            GLenum db = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &db);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, bakeFbo1);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, bakeAlb, 0, slot);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, bakeRel, 0, slot);
            GLenum db[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(2, db);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, bakeHeight);
        }
        for (int k = 0; k < strips; k++) {
            glScissor(0, BAKE_H * k / strips, BAKE_W, BAKE_H / strips);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glFlush();
        }
    }
    glDisable(GL_SCISSOR_TEST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    for (int u = 1; u <= 4; u++) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D_ARRAY, 0); }
    glActiveTexture(GL_TEXTURE0);
    {
        GLenum db = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &db);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, bakeAlb); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glBindTexture(GL_TEXTURE_2D_ARRAY, bakeRel); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    if (const char* dir = std::getenv("BH_BAKEDUMP")) {
        // отладка: карта планеты в png (цвет, облака, рельеф) - уменьшенная вдвое
        GLuint rf; glGenFramebuffers(1, &rf);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, rf);
        std::vector<unsigned char> px((size_t)BAKE_W * BAKE_H * 4);
        const char* nm[2] = {"alb", "rel"};
        GLuint tx[2] = {bakeAlb, bakeRel};
        for (int t = 0; t < 2; t++) {
            glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tx[t], 0, slot);
            glReadPixels(0, 0, BAKE_W, BAKE_H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            std::vector<unsigned char> sm((size_t)BAKE_W / 2 * BAKE_H / 2 * 4);
            for (int y = 0; y < BAKE_H / 2; y++) for (int x = 0; x < BAKE_W / 2; x++) for (int c = 0; c < 4; c++)
                sm[((size_t)y * (BAKE_W / 2) + x) * 4 + c] = px[((size_t)(2 * y) * BAKE_W + 2 * x) * 4 + c];
            if (t == 0) for (size_t k = 3; k < sm.size(); k += 4) sm[k] = 255;
            char path[512]; std::snprintf(path, sizeof path, "%s/%s_%d_%s.png", dir, b.name, b.look, nm[t]);
            stbi_write_png(path, BAKE_W / 2, BAKE_H / 2, 4, sm.data(), BAKE_W / 2 * 4);
            if (t == 0) {
                // облака отдельно
                for (size_t k = 0; k < sm.size(); k += 4) { unsigned char a = px[((size_t)(2 * ((k / 4) / (BAKE_W / 2))) * BAKE_W + 2 * ((k / 4) % (BAKE_W / 2))) * 4 + 3]; sm[k] = sm[k + 1] = sm[k + 2] = a; }
                std::snprintf(path, sizeof path, "%s/%s_%d_cl.png", dir, b.name, b.look);
                stbi_write_png(path, BAKE_W / 2, BAKE_H / 2, 4, sm.data(), BAKE_W / 2 * 4);
            }
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &rf);
    }
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

void PlanetBaker::Update(SimulationState& state) {
    bakeFrame++;
    for (int& s : bakeSlotOf) s = -1;
    if (!bakeProg) return;
    int n = (int)state.bodies.size();
    if (n > 64) n = 64;
    bool used[BAKE_N] = {};
    int baked = 0;
    // в снимке (--shot) кадров мало - запекаем всё сразу
    int budget = state.bakeAll ? 64 : 1;
    // карт 12: достаются тем, кто крупнее на экране
    std::vector<int> ord(n);
    std::vector<float> ap(n, 0.0f);
    for (int i = 0; i < n; i++) {
        ord[i] = i;
        const Body& b = state.bodies[i];
        float dx = b.pos[0] - state.camPos[0], dy = b.pos[1] - state.camPos[1], dz = b.pos[2] - state.camPos[2];
        ap[i] = b.radius / std::fmax(std::sqrt(dx * dx + dy * dy + dz * dz), 1e-6f);
    }
    std::sort(ord.begin(), ord.end(), [&](int x, int y) { return ap[x] > ap[y]; });
    for (int i : ord) {
        Body& b = state.bodies[i];
        if (b.type != bodies::Planet || !(bodies::NeedsBake(b) || bodies::RealGiant(b.look))) continue;
        // точку в пару пикселей печь незачем
        if (ap[i] < 0.0025f && !state.bakeAll) continue;
        if (b.teqBake <= 0.0f) b.teqBake = b.teq > 0.0f ? b.teq : 0.0f;
        if (b.teqBake <= 0.0f && b.teq <= 0.0f) b.teqBake = 1.0f;
        unsigned long long key = BakeKeyOf(b);
        int slot = -1;
        for (int k = 0; k < BAKE_N; k++) if (bakeKey[k] == key) { slot = k; break; }
        if (slot < 0) {
            if (baked >= budget) continue;
            // самый давно не нужный слой, но не тот, что нужен в этом кадре
            int best = -1;
            for (int k = 0; k < BAKE_N; k++) {
                if (used[k]) continue;
                if (best < 0 || bakeLastUse[k] < bakeLastUse[best]) best = k;
            }
            if (best < 0) continue;
            BakePlanet(b, best);
            bakeKey[best] = key;
            slot = best;
            baked++;
        }
        used[slot] = true;
        bakeLastUse[slot] = bakeFrame;
        bakeSlotOf[i] = slot;
    }
}
