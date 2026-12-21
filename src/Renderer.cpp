#include "Renderer.h"
#include "SkyObjects.h"
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstring>
#include <string>
#include "Shader.h"
#include <iostream>
#include <filesystem>
#include <regex>
#include <cmath>
#include <algorithm>
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "SheetStars.h"
#include "Gw.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../extern/glfw/deps/stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifdef _WIN32
#include <windows.h>
#endif

void FBO::destroy() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (tex) glDeleteTextures(1, &tex);
    if (layer) glDeleteTextures(1, &layer);
    fbo = 0; tex = 0; layer = 0;
}

void FBO::init(int width, int height, bool twoLayers) {
    destroy();
    w = width; h = height;
    glGenFramebuffers(1, &fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (twoLayers) {
        glGenTextures(1, &layer);
        glBindTexture(GL_TEXTURE_2D, layer);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, layer, 0);
        const GLenum db[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, db);
    }
    // новая текстура не очищена: в ней старая видеопамять, первый кадр мигал белым
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

Renderer::Renderer() {
}

Renderer::~Renderer() {
}

void Renderer::removeDefines(std::string& code) {
    std::vector<std::string> defs = {
        "iBlackHoleMassSol", "iSpin", "iQ", "iAccretionRate", 
        "iBrightmut", "iDarkmut", "iReddening", "iSaturation", 
        "iJetBrightmut", "iQuality", "iOuterRadiusRs", "iObserverMode", "iCameraVelocity", "iGrid"
    };
    for (const auto& def : defs) {
        std::regex e(R"(#define\s+)" + def + R"(\b[^\n]*\n)");
        code = std::regex_replace(code, e, "");
    }
}

void Renderer::loadShaders() {
    std::string bufferACode = readFile("assets/BufferA.glsl");
    if (bufferACode.empty()) bufferACode = readFile("../assets/BufferA.glsl");
    
    std::string bufferBCode = readFile("assets/BufferB.glsl");
    if (bufferBCode.empty()) bufferBCode = readFile("../assets/BufferB.glsl");

    std::string bufferCCode = readFile("assets/BufferC.glsl");
    if (bufferCCode.empty()) bufferCCode = readFile("../assets/BufferC.glsl");

    std::string bufferDCode = readFile("assets/BufferD.glsl");
    if (bufferDCode.empty()) bufferDCode = readFile("../assets/BufferD.glsl");

    std::string imageCode = readFile("assets/Image.glsl");
    if (imageCode.empty()) imageCode = readFile("../assets/Image.glsl");

    // общая форма пространства за сингулярностью - в оба шейдера
    {
        std::string interiorMap = readFile("assets/InteriorMap.glsl");
        if (interiorMap.empty()) interiorMap = readFile("../assets/InteriorMap.glsl");
        for (std::string* code : {&bufferACode, &bufferBCode}) {
            size_t at = code->find("//@interior_map");
            if (at != std::string::npos) code->replace(at, 15, interiorMap);
        }
        // тела сцены и лист кривизны
        std::string toneCode = readFile("assets/Tone.glsl");
        if (toneCode.empty()) toneCode = readFile("../assets/Tone.glsl");
        for (std::string* code : {&bufferACode, &imageCode}) {
            size_t ta = code->find("//@tone");
            if (ta != std::string::npos) code->replace(ta, 7, toneCode);
        }
        std::string bodiesCode = readFile("assets/Bodies.glsl");
        if (bodiesCode.empty()) bodiesCode = readFile("../assets/Bodies.glsl");
        size_t at = bufferACode.find("//@bodies");
        if (at != std::string::npos) bufferACode.replace(at, 9, bodiesCode);
        // объёмные галактики и туманности
        std::string deepCode = readFile("assets/DeepSky.glsl");
        if (deepCode.empty()) deepCode = readFile("../assets/DeepSky.glsl");
        at = bufferACode.find("//@deepsky");
        if (at != std::string::npos) bufferACode.replace(at, 10, deepCode);
    }
    removeDefines(bufferACode);
    removeDefines(bufferBCode);
    removeDefines(bufferCCode);
    removeDefines(bufferDCode);
    removeDefines(imageCode);

    progB = createProgram(bufferBCode);
    progC = createProgram(bufferCCode);
    progD = createProgram(bufferDCode);
    progImage = createProgram(imageCode);
    // Buffer A is by far the largest program. Compile it last so its driver's
    // temporary compiler allocations cannot block creation of the other shaders.
    progA = createProgram(bufferACode);
}

void Renderer::Init() {
    {
        // Реликтовое излучение: «Планк», SMICA (ESA / Planck Collaboration, CC BY 4.0)
        int w = 0, h = 0, n = 0;
        unsigned char* px = nullptr;
        for (const char* p : {"assets/sky/cmb_planck.jpg", "../assets/sky/cmb_planck.jpg"}) { px = stbi_load(p, &w, &h, &n, 3); if (px) break; }
        if (px) {
            glGenTextures(1, &cmbTex);
            glBindTexture(GL_TEXTURE_2D, cmbTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
            glGenerateMipmap(GL_TEXTURE_2D);
            stbi_image_free(px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D, 0);
        } else std::cerr << "cmb map not found\n";
    }
    {
        // Небо: NASA/Goddard SVS, Deep Star Maps 2020 (Gaia DR2: ESA/Gaia/DPAC), 8192x4096.
        const char* paths[] = {"assets/sky/starmap_2020_8k.jpg", "../assets/sky/starmap_2020_8k.jpg"};
        int w = 0, h = 0, n = 0;
        unsigned char* px = nullptr;
        for (const char* p : paths) { px = stbi_load(p, &w, &h, &n, 3); if (px) break; }
        glGenTextures(1, &skyTex);
        glBindTexture(GL_TEXTURE_2D, skyTex);
        if (px) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            // в файле гамма 2.2, sRGB-формат сам вернёт линейные значения
            glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
            glGenerateMipmap(GL_TEXTURE_2D);
            stbi_image_free(px);
            skyLoaded = true;
        } else {
            unsigned char black[3] = {0, 0, 0};
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, black);
            std::cerr << "sky texture not found, using procedural background\n";
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, px || skyLoaded ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    {
        // Карты планет: Solar System Scope (CC BY 4.0), Луна - LRO (NASA), 4096x2048. Слои:
        // 0 луна, 1 марс, 2 меркурий, 3 пусто, 4 юпитер,
        // 5 сатурн, 6 нептун, 7 уран, 8 венера, 9 кольцо сатурна (строка по радиусу).
        // Земля отдельно, 4096x2048: g_earth, слой 0 - день (в альфе облака), 1 - ночь.
        // Рельеф - g_relief, те же слои: R, G - наклон на восток и на север (t / (1 + |t|)),
        // B - высота 0..1. Луна - LOLA, Марс - MOLA, слой 3 - Земля (B - маска воды).
        const int W = 4096, H = 2048, L = 10;
        std::vector<unsigned char> buf((size_t)W * H * 4 * L, 0);
        // Карты распаковываются заранее в три потока, в том же порядке, в каком их ждёт
        // загрузка ниже; вперёд - не больше восьми, чтобы не занимать лишнюю память.
        struct Pre { const char* name; int comp; unsigned char* px; int w, h; bool done; };
        std::vector<Pre> pre;
        for (const char* n3 : {"moon.jpg", "mars.jpg", "mercury.jpg", "jupiter.jpg", "saturn.jpg", "neptune.jpg", "uranus.jpg",
                               "venus_atmosphere.jpg", "earth4k_day.jpg", "earth4k_night.jpg",
                               "moons/io.jpg", "moons/europa.jpg", "moons/ganymede.jpg", "moons/callisto.jpg", "moons/titan.jpg",
                               "moons/enceladus.jpg", "moons/triton.jpg", "moons/charon.jpg", "moons/rhea.jpg", "moons/dione.jpg",
                               "moons/tethys.jpg", "moons/mimas.jpg", "moons/iapetus.jpg", "moons/pluto.jpg", "moons/ceres.jpg",
                               "moons/vesta.jpg", "moon_relief.jpg", "mars_relief.jpg", "mercury_relief.jpg", "earth_relief.jpg",
                               "ceres_relief.jpg", "vesta_relief.jpg", "charon_relief.jpg", "pluto_relief.jpg", "earth_dem.jpg", "sun_map.jpg"})
            pre.push_back({n3, 3, nullptr, 0, 0, false});
        std::mutex preM; std::condition_variable preCv;
        size_t preNext = 0, preUsed = 0;
        auto decode = [](const char* name, int comp, int& w, int& h) -> unsigned char* {
            std::string a = std::string("assets/planets/") + name, b = "../" + a;
            int n = 0;
            unsigned char* px = stbi_load(a.c_str(), &w, &h, &n, comp);
            return px ? px : stbi_load(b.c_str(), &w, &h, &n, comp);
        };
        std::vector<std::thread> preT;
        for (int k = 0; k < 3; k++) preT.emplace_back([&] {
            for (;;) {
                size_t i;
                {
                    std::unique_lock<std::mutex> lk(preM);
                    preCv.wait(lk, [&] { return preNext >= pre.size() || preNext < preUsed + 8; });
                    if (preNext >= pre.size()) return;
                    i = preNext++;
                }
                int w = 0, h = 0;
                unsigned char* px = decode(pre[i].name, pre[i].comp, w, h);
                std::lock_guard<std::mutex> lk(preM);
                pre[i].px = px; pre[i].w = w; pre[i].h = h; pre[i].done = true;
                preCv.notify_all();
            }
        });
        auto load = [&](const char* name, int comp, int& w, int& h) -> unsigned char* {
            unsigned char* px = nullptr;
            size_t i = 0;
            while (i < pre.size() && (std::strcmp(pre[i].name, name) != 0 || pre[i].comp != comp)) i++;
            if (i < pre.size()) {
                std::unique_lock<std::mutex> lk(preM);
                if (preUsed < i + 1) preUsed = i + 1;
                preCv.notify_all();
                preCv.wait(lk, [&] { return pre[i].done; });
                px = pre[i].px; w = pre[i].w; h = pre[i].h;
                pre[i].px = nullptr;
            } else px = decode(name, comp, w, h);
            if (!px) std::cerr << "planet texture not found: " << name << "\n";
            return px;
        };
        // в слой W x H с билинейной выборкой (карты 2k растягиваются без ступенек)
        auto put = [&](unsigned char* dst, const unsigned char* px, int w, int h, int alpha) {
            if (w == W && h == H) {
                for (size_t k = 0; k < (size_t)W * H; k++) { dst[k * 4] = px[k * 3]; dst[k * 4 + 1] = px[k * 3 + 1]; dst[k * 4 + 2] = px[k * 3 + 2]; dst[k * 4 + 3] = (unsigned char)alpha; }
                return;
            }
            for (int y = 0; y < H; y++) {
                float fy = std::fmax((y + 0.5f) * h / H - 0.5f, 0.0f);
                int y0 = (int)fy < h - 1 ? (int)fy : h - 1, y1 = y0 + 1 < h - 1 ? y0 + 1 : h - 1;
                float ty = fy - y0;
                for (int x = 0; x < W; x++) {
                    float fx = (x + 0.5f) * w / W - 0.5f;
                    if (fx < 0.0f) fx += w;
                    int x0 = (int)fx % w, x1 = (x0 + 1) % w;
                    float tx = fx - std::floor(fx);
                    unsigned char* d = dst + ((size_t)y * W + x) * 4;
                    for (int c = 0; c < 3; c++) {
                        float a0 = px[((size_t)y0 * w + x0) * 3 + c] * (1 - tx) + px[((size_t)y0 * w + x1) * 3 + c] * tx;
                        float a1 = px[((size_t)y1 * w + x0) * 3 + c] * (1 - tx) + px[((size_t)y1 * w + x1) * 3 + c] * tx;
                        d[c] = (unsigned char)(a0 * (1 - ty) + a1 * ty + 0.5f);
                    }
                    d[3] = (unsigned char)alpha;
                }
            }
        };
        const char* rgb[] = {"moon.jpg", "mars.jpg", "mercury.jpg", nullptr, "jupiter.jpg",
                             "saturn.jpg", "neptune.jpg", "uranus.jpg", "venus_atmosphere.jpg"};
        for (int l = 0; l < 9; l++) {
            if (!rgb[l]) continue;
            int w, h;
            unsigned char* px = load(rgb[l], 3, w, h);
            if (!px) continue;
            put(&buf[(size_t)W * H * 4 * l], px, w, h, 255);
            stbi_image_free(px);
        }
        {
            int w, h;
            unsigned char* px = load("saturn_ring.png", 4, w, h);
            if (px) {
                // по высоте картинки кольца одно и то же - берём среднее по столбцу
                unsigned char* dst = &buf[(size_t)W * H * 4 * 9];
                for (int x = 0; x < W; x++) {
                    float acc[4] = {0, 0, 0, 0};
                    int sx = x * w / W;
                    for (int y = 0; y < h; y++) for (int c = 0; c < 4; c++) acc[c] += px[((size_t)y * w + sx) * 4 + c];
                    for (int y = 0; y < H; y++) for (int c = 0; c < 4; c++) dst[((size_t)y * W + x) * 4 + c] = (unsigned char)(acc[c] / h);
                }
                stbi_image_free(px);
            }
        }
        glGenTextures(1, &planetArr);
        glBindTexture(GL_TEXTURE_2D_ARRAY, planetArr);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, W, H, L, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY*/, 8.0f);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        // Земля 4k: день с облаками в альфе и ночь
        const int EW = 4096, EH = 2048;
        std::vector<unsigned char> eb((size_t)EW * EH * 4 * 2, 255);
        const char* en[3] = {"earth4k_day.jpg", "earth4k_night.jpg", "earth4k_clouds.jpg"};
        for (int l = 0; l < 3; l++) {
            int w, h;
            unsigned char* px = load(en[l], l == 2 ? 1 : 3, w, h);
            if (!px) continue;
            unsigned char* dst = &eb[(size_t)EW * EH * 4 * (l == 2 ? 0 : l)];
            for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++) {
                size_t si = (size_t)(y * h / EH) * w + (x * w / EW);
                unsigned char* d = dst + ((size_t)y * EW + x) * 4;
                if (l == 2) d[3] = px[si];
                else { d[0] = px[si * 3]; d[1] = px[si * 3 + 1]; d[2] = px[si * 3 + 2]; if (l == 1) d[3] = 255; }
            }
            stbi_image_free(px);
        }
        glGenTextures(1, &earthArr);
        glBindTexture(GL_TEXTURE_2D_ARRAY, earthArr);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, EW, EH, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, eb.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, 8.0f);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        {
            // спутники и карликовые планеты: карты USGS и NASA/JPL (tools/make_moon_maps.py).
            // Порядок слоёв - как в RealMap (Bodies.glsl). Грузим по одному, без общего буфера.
            const char* mn[16] = {"io", "europa", "ganymede", "callisto", "titan", "enceladus", "triton", "charon",
                                  "rhea", "dione", "tethys", "mimas", "iapetus", "pluto", "ceres", "vesta"};
            glGenTextures(1, &moonArr);
            glBindTexture(GL_TEXTURE_2D_ARRAY, moonArr);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, W, H, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            for (int l = 0; l < 16; l++) {
                int w, h;
                unsigned char* px = load((std::string("moons/") + mn[l] + ".jpg").c_str(), 3, w, h);
                if (px && w == W && h == H) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, l, W, H, 1, GL_RGB, GL_UNSIGNED_BYTE, px);
                if (px) stbi_image_free(px);
            }
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, 8.0f);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        // рельеф: ровно (наклон 0) там, где карты нет
        for (size_t k = 0; k < buf.size(); k += 4) { buf[k] = 128; buf[k + 1] = 128; buf[k + 2] = 128; buf[k + 3] = 255; }
        const char* rel[] = {"moon_relief.jpg", "mars_relief.jpg", "mercury_relief.jpg", "earth_relief.jpg",
                             "ceres_relief.jpg", "vesta_relief.jpg", "charon_relief.jpg", "pluto_relief.jpg", "earth_dem.jpg"};
        for (int l = 0; l < 9; l++) {
            if (!rel[l]) continue;
            int w, h;
            unsigned char* px = load(rel[l], 3, w, h);
            if (!px) continue;
            put(&buf[(size_t)W * H * 4 * l], px, w, h, 255);
            stbi_image_free(px);
        }
        {
            // Солнце: карта всей сферы по снимкам SDO (NASA), R - 304 A, G - HMI
            int w, h;
            unsigned char* px = load("sun_map.jpg", 3, w, h);
            glGenTextures(1, &sunMap);
            glBindTexture(GL_TEXTURE_2D, sunMap);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            if (px) { glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px); stbi_image_free(px); }
            else { unsigned char grey[3] = {128, 200, 0}; glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, grey); }
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameterf(GL_TEXTURE_2D, 0x84FE, 8.0f);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        {
            std::lock_guard<std::mutex> lk(preM);
            preUsed = pre.size();
        }
        preCv.notify_all();
        for (std::thread& th : preT) th.join();
        for (Pre& p : pre) if (p.px) stbi_image_free(p.px);
        {
            // объёмы туманностей (tools/make_nebula_volumes.py): 224 слоя мозаикой 15 x 15
            const int VN = 224, VC = 15, VK = 23;
            const char* vn[VK] = {"crab", "horse", "carina", "pillars", "orion", "helix", "ring", "cat", "veil", "cena", "herca", "qso", "m87", "n4449", "n1427a",
                                    "butterfly", "dumbbell", "rosette", "crescent", "jelly", "trunk", "lmc", "smc"};
            std::vector<unsigned char> vb((size_t)VN * VN * VN * VK * 4, 0);
            const int VS = 15;                      // у стольких есть карта поверхностей
            std::vector<unsigned char> vs((size_t)VN * VN * VN * VS * 4, 255);
            std::vector<std::thread> th;
            for (int k = 0; k < 4; k++) th.emplace_back([&, k] {
                for (int l = k; l < VK; l += 4) {
                    // цвет - свечение газа, альфа - пыль (второй файл)
                    for (int part = 0; part < (l < 9 || (l > 14 && l < 21) ? 3 : 2); part++) {
                        std::string a = std::string("assets/sky/volumes/") + vn[l] + (part == 2 ? "_s.jpg" : part ? "_d.jpg" : ".jpg"), b = "../" + a;
                        int w = 0, h = 0, n = 0, ch = part == 1 ? 1 : 3;
                        unsigned char* px = stbi_load(a.c_str(), &w, &h, &n, ch);
                        if (!px) px = stbi_load(b.c_str(), &w, &h, &n, ch);
                        if (px && w == VN * VC && h == VN * VC) {
                            for (int z = 0; z < VN; z++) for (int y = 0; y < VN; y++) {
                                unsigned char* o = &(part == 2 ? vs : vb)[(((size_t)(part == 2 && l > 14 ? l - 6 : l) * VN + z) * VN + y) * VN * 4];
                                const unsigned char* q = px + (((size_t)(z / VC) * VN + y) * w + (size_t)(z % VC) * VN) * ch;
                                for (int x = 0; x < VN; x++) {
                                    if (part == 1) o[x * 4 + 3] = q[x];
                                    else { o[x * 4] = q[x * 3]; o[x * 4 + 1] = q[x * 3 + 1]; o[x * 4 + 2] = q[x * 3 + 2]; }
                                }
                            }
                        } else std::fprintf(stderr, "sky volume not found: %s\n", a.c_str());
                        if (px) stbi_image_free(px);
                    }
                }
            });
            for (std::thread& x : th) x.join();
            glGenTextures(1, &dsVol);
            glBindTexture(GL_TEXTURE_3D, dsVol);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, VN, VN, VN * VK, 0, GL_RGBA, GL_UNSIGNED_BYTE, vb.data());
            dsVolN = VK; dsVolD = VN;
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            glGenTextures(1, &dsSurf);
            glBindTexture(GL_TEXTURE_3D, dsSurf);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, VN, VN, VN * VS, 0, GL_RGBA, GL_UNSIGNED_BYTE, vs.data());
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_3D, 0);
        }
        {
            // гиганты: карты Хаббла по годам (tools/make_giant_maps.py)
            const char* gn[8] = {"jupiter_a", "jupiter_b", "jupiter_c", "jupiter_d", "saturn_a", "neptune_voyager", "neptune_b", "uranus_a"};
            glGenTextures(1, &giantArr);
            glBindTexture(GL_TEXTURE_2D_ARRAY, giantArr);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, W, H, 8, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            for (int l = 0; l < 8; l++) {
                int w = 0, h = 0;
                unsigned char* px = load((std::string("giants/") + gn[l] + ".jpg").c_str(), 3, w, h);
                if (px && w == W && h == H) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, l, W, H, 1, GL_RGB, GL_UNSIGNED_BYTE, px);
                if (px) stbi_image_free(px);
            }
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, 8.0f);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        {
            // диски спиральных галактик, выпрямленные снимки (tools/make_galaxy_disks.py): цвет и пыль в альфе
            const int DN = 4096, DL = 11;
            const char* dn[DL] = {"m101", "m51", "n1232", "m83", "n1300", "n6744", "hoag", "n4449", "n1427a", "m33", "m31"};
            std::vector<unsigned char> db((size_t)DN * DN * 4 * DL, 0);
            std::vector<std::thread> th;
            for (int k = 0; k < 3; k++) th.emplace_back([&, k] {
                for (int l = k; l < DL; l += 3) for (int part = 0; part < 2; part++) {
                    std::string a = std::string("assets/sky/disks/") + dn[l] + (part ? "_dust.jpg" : ".jpg"), b = "../" + a;
                    int w = 0, h = 0, n = 0, c = part ? 1 : 3;
                    unsigned char* px = stbi_load(a.c_str(), &w, &h, &n, c);
                    if (!px) px = stbi_load(b.c_str(), &w, &h, &n, c);
                    if (px && w == DN && h == DN) {
                        unsigned char* d = &db[(size_t)DN * DN * 4 * l];
                        for (size_t i = 0; i < (size_t)DN * DN; i++) {
                            if (part) d[i * 4 + 3] = px[i];
                            else for (int q = 0; q < 3; q++) d[i * 4 + q] = px[i * 3 + q];
                        }
                    } else std::fprintf(stderr, "galaxy disk not found: %s\n", a.c_str());
                    if (px) stbi_image_free(px);
                }
            });
            for (std::thread& x : th) x.join();
            glGenTextures(1, &diskArr);
            glBindTexture(GL_TEXTURE_2D_ARRAY, diskArr);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, 0x8C4F /*SRGB_ALPHA_S3TC_DXT5: вчетверо меньше памяти*/, DN, DN, DL, 0, GL_RGBA, GL_UNSIGNED_BYTE, db.data());
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        {
            // галактики: квадраты 512x512 друг под другом (assets/sky/galaxies.jpg)
            int w = 0, h = 0, n = 0;
            unsigned char* px = stbi_load("assets/sky/galaxies.jpg", &w, &h, &n, 4);
            if (!px) px = stbi_load("../assets/sky/galaxies.jpg", &w, &h, &n, 4);
            galLayers = px && w > 0 ? h / w : 0;
            glGenTextures(1, &galArr);
            glBindTexture(GL_TEXTURE_2D_ARRAY, galArr);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            if (galLayers > 0) glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, w, w, galLayers, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            else { unsigned char z[4] = {0, 0, 0, 0}; glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, z); }
            if (px) stbi_image_free(px);
            else std::cerr << "sky texture not found: galaxies.jpg\n";
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        glGenTextures(1, &reliefArr);
        glBindTexture(GL_TEXTURE_2D_ARRAY, reliefArr);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, W, H, L, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, 8.0f);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    {
        // 3D-текстура значений шума для шейдера диска, джетов и марева (см. PerlinNoise)
        const int N = 128;
        std::vector<float> v((size_t)N * N * N);
        uint32_t st = 0x9E3779B9u;
        for (auto& x : v) {
            st ^= st << 13; st ^= st >> 17; st ^= st << 5;
            x = (st & 0xFFFFFF) / float(0xFFFFFF) * 2.0f - 1.0f;
        }
        {
            // градиентный шум для тел (GNoise в Bodies.glsl)
            const int G = 256, C = 64, Q = G / C;
            std::vector<float> gr(C * C * C * 3);
            unsigned s = 20261221u;
            for (float& x : gr) { s = s * 1664525u + 1013904223u; x = (float)(s >> 8) / 8388607.5f - 1.0f; }
            std::vector<float> gv((size_t)G * G * G);
            float fade[Q], fr[Q];
            for (int i = 0; i < Q; i++) { float f = (float)i / Q; fr[i] = f; fade[i] = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f); }
            auto slab = [&](int z0, int z1) {
                for (int z = z0; z < z1; z++) for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
                    int X = x / Q, Y = y / Q, Z = z / Q, a = x % Q, b = y % Q, c = z % Q;
                    float r[2][2];
                    for (int k = 0; k < 2; k++) for (int j = 0; j < 2; j++) {
                        const float* p = &gr[3 * (((Z + k) % C) * C * C + ((Y + j) % C) * C + X)];
                        const float* q = &gr[3 * (((Z + k) % C) * C * C + ((Y + j) % C) * C + (X + 1) % C)];
                        float yz0 = fr[b] - j, zz0 = fr[c] - k;
                        float n0 = p[0] * fr[a] + p[1] * yz0 + p[2] * zz0;
                        float n1 = q[0] * (fr[a] - 1.0f) + q[1] * yz0 + q[2] * zz0;
                        r[k][j] = n0 + (n1 - n0) * fade[a];
                    }
                    float v0 = r[0][0] + (r[0][1] - r[0][0]) * fade[b], v1 = r[1][0] + (r[1][1] - r[1][0]) * fade[b];
                    gv[((size_t)z * G + y) * G + x] = 1.6f * (v0 + (v1 - v0) * fade[c]);
                }
            };
            std::vector<std::thread> th;
            for (int k = 0; k < 3; k++) th.emplace_back(slab, G * k / 3, G * (k + 1) / 3);
            for (std::thread& t : th) t.join();
            glGenTextures(1, &gnoiseTex);
            glBindTexture(GL_TEXTURE_3D, gnoiseTex);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_R16F, G, G, G, 0, GL_RED, GL_FLOAT, gv.data());
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_REPEAT);
        }
        glGenTextures(1, &noiseTex);
        glBindTexture(GL_TEXTURE_3D, noiseTex);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R16F, N, N, N, 0, GL_RED, GL_FLOAT, v.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
        glBindTexture(GL_TEXTURE_3D, 0);
    }
    float vertices[] = { -1.f,-1.f, 1.f,-1.f, -1.f,1.f, 1.f,-1.f, 1.f,1.f, -1.f,1.f };
    glGenVertexArrays(1, &VAO); glGenBuffers(1, &VBO);
    glBindVertexArray(VAO); glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2*sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glGenTextures(1, &keyboardTex);
    glBindTexture(GL_TEXTURE_2D, keyboardTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 350, 1, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    loadShaders();
    
    currentRenderW = 1280;
    currentRenderH = 720;
    
    fboA[0].init(currentRenderW, currentRenderH, true); fboA[1].init(currentRenderW, currentRenderH, true);
    fboB[0].init(currentRenderW, currentRenderH); fboB[1].init(currentRenderW, currentRenderH);
    fboC.init(currentRenderW, currentRenderH); fboD.init(currentRenderW, currentRenderH);
    
    auto clearFBO = [](GLuint fbo) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    };
    clearFBO(fboA[0].fbo); clearFBO(fboA[1].fbo);
    clearFBO(fboB[0].fbo); clearFBO(fboB[1].fbo);
    clearFBO(fboC.fbo); clearFBO(fboD.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    InitBake();
}

// ---------- запекание процедурных планет ----------

void Renderer::InitBake() {
    std::string src = readFile("assets/PlanetBake.glsl");
    if (src.empty()) src = readFile("../assets/PlanetBake.glsl");
    if (src.empty()) { std::cerr << "no PlanetBake.glsl\n"; return; }
    bakeProg = createProgramCached("#version 330 core\nlayout (location = 0) in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n", src);
    if (!bakeProg) { std::cerr << "PlanetBake link failed\n"; return; }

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

void Renderer::BakePlanet(const Body& b, int slot) {
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    glUseProgram(bakeProg);
    glBindVertexArray(VAO);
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
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, planetArr);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, earthArr);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, reliefArr);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(bakeProg, "u_maps"), 1);
    glUniform1i(glGetUniformLocation(bakeProg, "u_earth"), 2);
    glUniform1i(glGetUniformLocation(bakeProg, "u_rel"), 3);
    glEnable(GL_SCISSOR_TEST);
    // по полосам: один огромный вызов может упереться в сторожевой таймер драйвера
    const int strips = 8;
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
    glBindTexture(GL_TEXTURE_2D, 0);
    for (int u = 1; u <= 3; u++) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D_ARRAY, 0); }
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

void Renderer::UpdateBakes(SimulationState& state) {
    bakeFrame++;
    for (int& s : bakeSlotOf) s = -1;
    if (!bakeProg) return;
    int n = (int)state.bodies.size();
    if (n > 64) n = 64;
    bool used[BAKE_N] = {};
    int baked = 0;
    // в снимке (--shot) кадров мало - запекаем всё сразу
    int budget = state.bakeAll ? 64 : 1;
    for (int i = 0; i < n; i++) {
        Body& b = state.bodies[i];
        if (b.type != bodies::Planet || !bodies::NeedsBake(b.look)) continue;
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

void Renderer::Resize(int windowW, int windowH, float renderScale) {
    int targetW = (int)(windowW * renderScale);
    int targetH = (int)(windowH * renderScale);
    if (targetW > 0 && targetH > 0 && (targetW != currentRenderW || targetH != currentRenderH)) {
        
        float camState0[6 * 4] = {0};
        float camState1[6 * 4] = {0};
        bool hasState = (currentRenderW >= 6 && fboB[0].fbo != 0);
        if (hasState) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[0].fbo);
            glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[1].fbo);
            glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState1);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        }

        // Старые кадры не выбрасываем, а растягиваем в новые буферы: иначе при
        // каждой смене разрешения (авто-качество) пропадали история и свечение,
        // и картинка на кадр моргала. Раскладка свечения задана в долях кадра,
        // так что после растяжения она остаётся на месте.
        FBO* olds[6] = {&fboA[0], &fboA[1], &fboB[0], &fboB[1], &fboC, &fboD};
        for (FBO* o : olds) {
            const bool two = o == &fboA[0] || o == &fboA[1];
            FBO n; n.init(targetW, targetH, two);
            if (o->fbo && o->w > 0) {
                glBindFramebuffer(GL_READ_FRAMEBUFFER, o->fbo);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, n.fbo);
                glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                if (two) {
                    // второй выход переносим отдельно, иначе блит положил бы туда первый
                    const GLenum one = GL_COLOR_ATTACHMENT0, sec[2] = {GL_NONE, GL_COLOR_ATTACHMENT1}, both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
                    glDrawBuffers(1, &one);
                    glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                    glReadBuffer(GL_COLOR_ATTACHMENT1); glDrawBuffers(2, sec);
                    glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                    glReadBuffer(GL_COLOR_ATTACHMENT0); glDrawBuffers(2, both);
                }
            }
            o->destroy();
            *o = n;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        currentRenderW = targetW;
        currentRenderH = targetH;
        
        if (hasState && currentRenderW >= 6) {
            glBindTexture(GL_TEXTURE_2D, fboB[0].tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState0);
            glBindTexture(GL_TEXTURE_2D, fboB[1].tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState1);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }
}

void Renderer::bindUniforms(GLuint prog, int w, int h, float time, float dt, int frame, SimulationState& state) {
    glUseProgram(prog);
    glUniform1f(glGetUniformLocation(prog, "g_camPitch"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_camYaw"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_camRoll"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_forceCamAngles"), 0.0f);
    glUniform3f(glGetUniformLocation(prog, "iResolution"), w, h, 1.0f);
    glUniform1f(glGetUniformLocation(prog, "iTime"), time);
    glUniform1f(glGetUniformLocation(prog, "iTimeDelta"), dt);
    glUniform1i(glGetUniformLocation(prog, "iFrame"), frame);
    glUniform1i(glGetUniformLocation(prog, "g_bSampleGrid"), 16);
    glUniform4f(glGetUniformLocation(prog, "iMouse"), state.mouse.x, state.mouse.y, state.mouse.z, state.mouse.w);
    
    glUniform1f(glGetUniformLocation(prog, "g_iBlackHoleMassSol"), 1e7f); // fixed mass?
    glUniform1f(glGetUniformLocation(prog, "g_iSpin"), state.spin);
    glUniform1f(glGetUniformLocation(prog, "g_iQ"), state.q);
    glUniform1f(glGetUniformLocation(prog, "g_iAccretionRate"), state.accretionRate);
    glUniform1f(glGetUniformLocation(prog, "g_iBrightmut"), state.brightmut);
    glUniform1f(glGetUniformLocation(prog, "g_iDarkmut"), state.darkmut);
    glUniform1f(glGetUniformLocation(prog, "g_iReddening"), state.reddening);
    glUniform1f(glGetUniformLocation(prog, "g_iSaturation"), state.saturation);
    // на 230 ГГц светит в основном газ у самой дыры, джет у кольца почти не виден
    glUniform1f(glGetUniformLocation(prog, "g_iJetBrightmut"), state.ehtMode ? 0.0f : state.jetBrightmut);
    glUniform1f(glGetUniformLocation(prog, "g_jetLength"), state.jetLength);
    glUniform1f(glGetUniformLocation(prog, "g_jetWidth"), state.jetWidth);
    glUniform1f(glGetUniformLocation(prog, "g_iQuality"), state.quality);
    glUniform1f(glGetUniformLocation(prog, "g_iOuterRadiusRs"), state.ehtMode ? std::fmin(state.outerRadiusRs, 6.0f * state.bhSize) : state.outerRadiusRs);
    glUniform1f(glGetUniformLocation(prog, "g_iBhSize"), state.bhSize);
    glUniform1f(glGetUniformLocation(prog, "g_diskRotSpeed"), state.diskRotSpeed);
    glUniform1i(glGetUniformLocation(prog, "g_diskMode"), state.diskMode);
    glUniform1f(glGetUniformLocation(prog, "g_atmGlow"), state.atmGlow);
    glUniform1f(glGetUniformLocation(prog, "g_plasma"), state.plasmaSpeed);

    glUniform1i(glGetUniformLocation(prog, "g_showBackground"), (state.showBackground && !state.ehtMode) ? 1 : 0);
    glUniform1f(glGetUniformLocation(prog, "g_stopBackground"), state.stopBackground);
    {
        // съеденная звезда питает диск: он плавно разгорается (до +45%)
        float fb = (state.starOn || state.tdeOn) ? 1.0f + 0.25f * state.feed : 1.0f;
        glUniform3f(glGetUniformLocation(prog, "g_iDiskColor"), state.diskColor[0] * fb, state.diskColor[1] * fb, state.diskColor[2] * fb);
    }
    glUniform1f(glGetUniformLocation(prog, "g_dopplerColor"), state.dopplerColor ? state.dopplerStrength : 0.0f);
    glUniform1i(glGetUniformLocation(prog, "g_interior"), state.interiorMode);
    glUniform1i(glGetUniformLocation(prog, "g_fracDims"), state.fracDims);
    glUniform1f(glGetUniformLocation(prog, "g_camMoving"), state.camMoving);

    glUniform1f(glGetUniformLocation(prog, "g_moveSpeed"), state.camSpeedEff);
    glUniform1f(glGetUniformLocation(prog, "g_chromAb"), state.chromAb);
    glUniform1i(glGetUniformLocation(prog, "g_thermalMode"), state.thermalMode ? 1 : 0);
    glUniform1i(glGetUniformLocation(prog, "g_telescopeMode"), state.telescopeMode ? 1 : 0);
    glUniform1i(glGetUniformLocation(prog, "g_pixelateMode"), state.pixelateMode ? 1 : 0);

    glUniform1i(glGetUniformLocation(prog, "g_forceCamPos"), state.forceCamPos ? 1 : 0);
    glUniform3f(glGetUniformLocation(prog, "g_overridePos"), state.overridePos[0], state.overridePos[1], state.overridePos[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideFwd"), state.overrideFwd[0], state.overrideFwd[1], state.overrideFwd[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideRight"), state.overrideRight[0], state.overrideRight[1], state.overrideRight[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideUp"), state.overrideUp[0], state.overrideUp[1], state.overrideUp[2]);
    
    {
        // двойная: обе дыры на круговых орбитах вокруг центра масс (Binary.h)
        binary::Derived bd = binary::Compute(state);
        glUniform1i(glGetUniformLocation(prog, "g_binary"), state.binary ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Mass"), bd.m2);
        glUniform3f(glGetUniformLocation(prog, "g_bh1Pos"), bd.r1[0], bd.r1[1], bd.r1[2]);
        // для трассировщика вторая дыра задаётся относительно главной
        glUniform3f(glGetUniformLocation(prog, "g_bh2Pos"), bd.r2[0] - bd.r1[0], bd.r2[1] - bd.r1[1], bd.r2[2] - bd.r1[2]);
        glUniform3f(glGetUniformLocation(prog, "g_bh2Vel"), bd.v2[0], bd.v2[1], bd.v2[2]);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Spin"), state.bh2Spin * bd.m2);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Isco"), binary::Isco(bd.m2, state.bh2Spin));
        glUniform1f(glGetUniformLocation(prog, "g_bh2Horizon"), binary::Horizon(bd.m2, state.bh2Spin));
        glUniform1i(glGetUniformLocation(prog, "g_bh2Disk"), state.bh2Disk ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_bh2DiskOuter"), bd.disk2Outer);
        glUniform1i(glGetUniformLocation(prog, "g_bh2Jets"), state.bh2Jets ? 1 : 0);
        glUniform3f(glGetUniformLocation(prog, "g_bh2Tint"), state.bh2Tint[0], state.bh2Tint[1], state.bh2Tint[2]);
        {
            // звезда-донор и поток газа с неё (Star.h)
            star::Derived sd = star::Compute(state);
            glUniform1i(glGetUniformLocation(prog, "g_starOn"), state.starOn && state.starLife > 0.001f ? 1 : 0);
            glUniform4f(glGetUniformLocation(prog, "g_starA"), sd.a, sd.m2, sd.omega, sd.xcm);
            glUniform4f(glGetUniformLocation(prog, "g_starB"), sd.xL1, sd.phiSurf, sd.rPole, sd.gSurf);
            glUniform4f(glGetUniformLocation(prog, "g_starC"), sd.bound, state.starTemp, state.starBright, state.starOn ? sd.flow : 0.0f);
            glUniform4f(glGetUniformLocation(prog, "g_starD"), state.starPhase, state.starTime, state.starLife, sd.phiL1);
            glUniform4fv(glGetUniformLocation(prog, "g_streamP"), star::kStreamPts, &sd.stream[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_streamV"), star::kStreamPts, &sd.streamV[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_streamC"), 1, sd.streamC);
            glUniform4fv(glGetUniformLocation(prog, "g_starHot"), 1, sd.hot);
            glUniform4fv(glGetUniformLocation(prog, "g_spiral"), 1, sd.spiral);
            glUniform4fv(glGetUniformLocation(prog, "g_spiral2"), 1, sd.spiral2);
            glUniform1i(glGetUniformLocation(prog, "g_spiralOn"), state.starOn && state.spiralLeft > 0.003f ? 1 : 0);
            if (!state.starOn) {
                // температура и яркость нужны и звезде, которую рвёт дыра
                glUniform4f(glGetUniformLocation(prog, "g_starC"), 0.0f, state.starTemp, state.starBright, 0.0f);
            }
            const tde::Sim& ts = tde::G();
            bool tdeOn = state.tdeOn && ts.active;
            glUniform1i(glGetUniformLocation(prog, "g_tdeOn"), tdeOn ? 1 : 0);
            glUniform4f(glGetUniformLocation(prog, "g_tdeStar"), (float)ts.sx[0], (float)ts.sx[1], (float)ts.sx[2], ts.ghostR);
            glUniform4f(glGetUniformLocation(prog, "g_tdeAxis"), ts.axis[0], ts.axis[1], ts.axis[2], ts.stretch);
            glUniform4f(glGetUniformLocation(prog, "g_tdeStarVel"), (float)ts.sv[0], (float)ts.sv[1], (float)ts.sv[2], 0.0f);
            glUniform4fv(glGetUniformLocation(prog, "g_tdeSup"), 8, &ts.sup[0][0]);
            glUniform1fv(glGetUniformLocation(prog, "g_tdeRing"), tde::Sim::RB, ts.ring);
            glUniform1fv(glGetUniformLocation(prog, "g_tdeRingT"), tde::Sim::RB, ts.ringT);
            glUniform4f(glGetUniformLocation(prog, "g_tdeRingP"), ts.ringR0, ts.ringR1, (float)std::fmod(ts.t, 100000.0), (float)ts.rP);
            glUniform4f(glGetUniformLocation(prog, "g_tdeMisc"), ts.disrupted ? ts.streamFade : 0.0f, ts.starFade, (float)state.tdeCount, 0.0f);
        }
        // диск главной обрезан приливом второй
        if (state.binary) glUniform1f(glGetUniformLocation(prog, "g_iOuterRadiusRs"), std::fmax(bd.disk1Outer, 3.0f * state.bhSize));
        glUniform1f(glGetUniformLocation(prog, "g_tessBlend"), state.tessBlend);
        glUniform1f(glGetUniformLocation(prog, "g_tessTime"), state.tessTime);
        glUniform1f(glGetUniformLocation(prog, "g_tessTwist"), state.tessTwist);
        glUniform1i(glGetUniformLocation(prog, "g_tessDims"), state.tessDims);
        glUniform1i(glGetUniformLocation(prog, "g_obsMode"), state.obsMode);
        glUniform1i(glGetUniformLocation(prog, "g_grid"), state.gridMode);
        {
            // тела (Bodies.h): в шейдер - относительно главной дыры
            binary::Derived bd = binary::Compute(state);
            float c1[3] = {0, 0, 0};
            if (state.binary) for (int i = 0; i < 3; i++) c1[i] = bd.r1[i];
            float O[bodies::kMax][4] = {}, Eo[bodies::kMax][4] = {}, C[bodies::kMax][4] = {};
            float K[bodies::kMax][4] = {}, A[bodies::kMax][4] = {}, Hz[bodies::kMax][4] = {}, Rg[bodies::kMax][4] = {};
            float P[bodies::kMax][4] = {}, M[bodies::kMax][4] = {}, S[bodies::kMax][4] = {}, G[bodies::kMax][4] = {}, V[bodies::kMax][4] = {}, F[bodies::kMax][4] = {}, X[bodies::kMax][4] = {}, Y[bodies::kMax][4] = {};
            int n = 0;
            double ts = bodies::TimeScale(state);
            const Body* fol = (state.followBody >= 0 && state.followBody < (int)state.bodies.size()) ? &state.bodies[state.followBody] : nullptr;
            for (const Body& b : state.bodies) {
                if (n >= bodies::kMax) break;
                float sp[3], mg[3];
                bodies::Axes(b, sp, mg);
                for (int k = 0; k < 3; k++) { P[n][k] = (float)(b.pos[k] - c1[k]); S[n][k] = sp[k]; G[n][k] = mg[k]; V[n][k] = (float)b.vel[k]; }
                P[n][3] = b.radius;
                M[n][0] = b.mass; M[n][1] = (float)b.type; M[n][2] = b.temp; M[n][3] = b.bright;
                S[n][3] = b.rotPhase; G[n][3] = b.beamLen; V[n][3] = b.beamWidth;
                F[n][0] = b.magneto; F[n][1] = b.nebula; F[n][2] = b.corona; F[n][3] = (float)b.look;
                if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) bodies::PulsarExtra(b, state.camPos, state.pulsarSlow, X[n]);
                else { bodies::Meridian(b, sp, X[n]); X[n][3] = bodies::HasRings(b) ? 1.0f : 0.0f; }
                double E; int li = bodies::MainLight(state, b.pos, n, E);
                // сколько поверхность сдвигается за кадр: вращение и движение относительно камеры
                double rate = state.bodiesPause ? 0.0 : (state.realUnits && b.type != bodies::Pulsar && b.type != bodies::Magnetar ? state.timeWarp : 1.0);
                double om = 6.283185307 * rate / std::fmax(std::fabs((double)b.period), 1e-3);
                double vr[3] = {b.vel[0] - (fol ? fol->vel[0] : 0.0), b.vel[1] - (fol ? fol->vel[1] : 0.0), b.vel[2] - (fol ? fol->vel[2] : 0.0)};
                double vv = state.bodiesPause ? 0.0 : std::sqrt(vr[0] * vr[0] + vr[1] * vr[1] + vr[2] * vr[2]) * ts;
                // орбита: относительно родителя, по нему же в шейдере центр
                O[n][3] = -1.0f;
                int par = state.bhOn ? -1 : bodies::OrbitParent(state, n);
                double on[3], ev[3], oa;
                if (par >= 0 && par < bodies::kMax && bodies::Osculating(state, n, par, on, ev, oa)) {
                    for (int k = 0; k < 3; k++) { O[n][k] = (float)on[k]; Eo[n][k] = (float)ev[k]; }
                    O[n][3] = (float)par; Eo[n][3] = (float)oa;
                }
                C[n][0] = b.tint[0]; C[n][1] = b.tint[1]; C[n][2] = b.tint[2]; C[n][3] = b.albedo;
                K[n][0] = (n < 64) ? (float)bakeSlotOf[n] : -1.0f; K[n][1] = bodies::BakeHScale(b);
                K[n][2] = b.locked ? 1.0f : 0.0f; K[n][3] = bodies::BakeRkm(b);
                for (int k = 0; k < 4; k++) { A[n][k] = b.atm[k]; Hz[n][k] = b.atm[4 + k]; Rg[n][k] = b.ring[k]; }
                Y[n][0] = (float)(b.seed % 100000); Y[n][1] = b.teq; Y[n][2] = (float)li; Y[n][3] = (float)((om * b.radius + vv) * dt);
                n++;
            }
            glUniform1i(glGetUniformLocation(prog, "g_bodyN"), n);
            {
                // пояс астероидов - только у Солнечной системы (первое тело - Солнце)
                bool belt = state.asteroidBelt && state.realUnits && !state.bhOn && n > 6 && state.bodies[0].type == bodies::Star
                            && std::strncmp(state.bodies[0].name, u8"Солнце", 6) == 0;
                glUniform4f(glGetUniformLocation(prog, "g_belt"), P[0][0], P[0][1], P[0][2], belt ? 1.0f : 0.0f);
            }
            glUniform4fv(glGetUniformLocation(prog, "g_bodyP"), bodies::kMax, &P[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyM"), bodies::kMax, &M[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyS"), bodies::kMax, &S[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyG"), bodies::kMax, &G[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyV"), bodies::kMax, &V[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyF"), bodies::kMax, &F[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyX"), bodies::kMax, &X[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyY"), bodies::kMax, &Y[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyO"), bodies::kMax, &O[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyE"), bodies::kMax, &Eo[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyC"), bodies::kMax, &C[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyK"), bodies::kMax, &K[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyA"), bodies::kMax, &A[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyH"), bodies::kMax, &Hz[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyR"), bodies::kMax, &Rg[0][0]);
            glUniform1i(glGetUniformLocation(prog, "g_orbits"), state.showOrbits ? 1 : 0);
            glUniform1f(glGetUniformLocation(prog, "g_exposure"), state.exposure);
            glUniform3f(glGetUniformLocation(prog, "g_originShift"), (float)state.originShift[0], (float)state.originShift[1], (float)state.originShift[2]);
            glUniform1f(glGetUniformLocation(prog, "g_bhOn"), state.bhOn ? 1.0f : 0.0f);
            float edge = bodies::SheetEdge(state);
            glUniform4f(glGetUniformLocation(prog, "g_sheet"), state.sheetY * state.bhSize, state.sheetDepth, edge, state.sheetStep * state.bhSize);
            // центр сетки - центр масс (в осях главной дыры)
            glUniform4f(glGetUniformLocation(prog, "g_sheetC"), -c1[0], -c1[1], -c1[2], state.sheetBright);
            float sst[2][4] = {};
            int nss = sheet::Stars(state, sst);
            for (int i = nss; i < 2; i++) sst[i][2] = 0.0f;
            glUniform4fv(glGetUniformLocation(prog, "g_sheetS"), 2, &sst[0][0]);
        }
        glUniform1i(glGetUniformLocation(prog, "g_ehtMode"), state.ehtMode ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_ehtSigmaPx"), state.ehtSigmaPx);
        glUniform1f(glGetUniformLocation(prog, "g_gwAmpR"), state.gwShow ? state.gwAmp * state.gwVisBoost : 0.0f);
        glUniform1f(glGetUniformLocation(prog, "g_gwPhase"), state.gwPhase);
        glUniform1f(glGetUniformLocation(prog, "g_gwOmega"), state.gwOmega);
        {
            // волны от пары тел (Gw.h): источник в осях мира; на листе - смещение по высоте
            // история волны пары (Gw.h): на расстоянии R - то, что излучено R назад
            float a2 = state.gwShow && gw::Active() ? state.gwVisBoost : 0.0f;
            const gw::Hist& gh = gw::H();
            glUniform4fv(glGetUniformLocation(prog, "g_gwHA"), gw::kHist / 4, gh.A);
            glUniform4fv(glGetUniformLocation(prog, "g_gwHP"), gw::kHist / 4, gh.P);
            glUniform4f(glGetUniformLocation(prog, "g_gw2A"), state.gw2Pos[0], state.gw2Pos[1], state.gw2Pos[2], a2);
            glUniform4f(glGetUniformLocation(prog, "g_gw2B"), state.gw2Axis[0], state.gw2Axis[1], state.gw2Axis[2], state.gw2Phase);
            float ph1 = state.binary ? 2.0f * std::atan2(-std::cos(state.bh2Phase), -std::sin(state.bh2Phase)) : state.gwPhase;
            glUniform4f(glGetUniformLocation(prog, "g_gw2C"), state.gw2Omega, std::fmax(state.gw2M, 1e-6f), state.gwShow ? state.gwSheet * kGwSheetGain : 0.0f, ph1);
        }
        glUniform3f(glGetUniformLocation(prog, "g_camVel"), state.camVel[0], state.camVel[1], state.camVel[2]);
        glUniform1i(glGetUniformLocation(prog, "g_forcePosOnly"), state.forcePosOnly ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_fovDeg"), state.fovDeg);
        glUniform1f(glGetUniformLocation(prog, "g_setUniSign"), state.uniSignRequest);
        glUniform3fv(glGetUniformLocation(prog, "g_tessU"), 10, &state.tessU[0][0]);
        glUniform1fv(glGetUniformLocation(prog, "g_tessO"), 10, state.tessO);
    }
    glUniform1i(glGetUniformLocation(prog, "iChannel0"), 0);
    glUniform1i(glGetUniformLocation(prog, "iChannel1"), 1);
    glUniform1i(glGetUniformLocation(prog, "iChannel2"), 2);
    glUniform1i(glGetUniformLocation(prog, "iChannel3"), 3);
}

void Renderer::bindTexture(GLuint prog, int channel, GLuint tex, int w, int h) {
    glActiveTexture(GL_TEXTURE0 + channel);
    glBindTexture(GL_TEXTURE_2D, tex);
    std::string resName = "iChannelResolution[" + std::to_string(channel) + "]";
    glUniform3f(glGetUniformLocation(prog, resName.c_str()), w, h, 1.0f);
}

void Renderer::RenderFrame(SimulationState& state, float time, float dt, int frame, uint8_t* keyboardKeys) {
    UpdateBakes(state);
    {
        // насколько сдвинулась камера с прошлого кадра: пока летим, старые кадры не копим
        static float lastPos[3] = {0, 0, 0}, lastFwd[3] = {0, 0, -1};
        float dp = 0, df = 0, r2 = 0;
        for (int i = 0; i < 3; i++) {
            r2 += state.camPos[i] * state.camPos[i];
            dp += (state.camPos[i] - lastPos[i]) * (state.camPos[i] - lastPos[i]);
            df += (state.camFwd[i] - lastFwd[i]) * (state.camFwd[i] - lastFwd[i]);
            lastPos[i] = state.camPos[i]; lastFwd[i] = state.camFwd[i];
        }
        float m = (dp > 1e-8f || df > 1e-8f) ? 1.0f : 0.0f;
        // скачок (телепорт, резкий разворот): прошлые кадры не смешиваем вовсе, иначе старый вид просвечивает
        if (df > 0.02f || dp > 0.0025f * (r2 + 100.0f)) m = 2.0f;
        state.camMoving = m > state.camMoving ? m : state.camMoving * 0.85f;   // после остановки - плавно к накоплению
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_2D, keyboardTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 350, 1, GL_RED, GL_UNSIGNED_BYTE, keyboardKeys);

    glViewport(0, 0, currentRenderW, currentRenderH);
    glBindVertexArray(VAO);

    // Buffer B (Camera updates)
    glBindFramebuffer(GL_FRAMEBUFFER, fboB[frame%2].fbo);
    bindUniforms(progB, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progB, 0, fboA[(frame+1)%2].tex, currentRenderW, currentRenderH);
    bindTexture(progB, 1, fboB[(frame+1)%2].tex, currentRenderW, currentRenderH);
    bindTexture(progB, 3, keyboardTex, 350, 1);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    // сдвиг начала координат буфер B уже учёл
    for (int i = 0; i < 3; i++) state.originShift[i] = 0.0;

    // Buffer A (Main Raytracer)
    glBindFramebuffer(GL_FRAMEBUFFER, fboA[frame%2].fbo);
    bindUniforms(progA, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progA, 2, fboB[frame%2].tex, currentRenderW, currentRenderH);
    bindTexture(progA, 3, fboA[(frame+1)%2].tex, currentRenderW, currentRenderH);
    glActiveTexture(GL_TEXTURE0 + 22);
    glBindTexture(GL_TEXTURE_2D, fboA[(frame+1)%2].layer);
    glUniform1i(glGetUniformLocation(progA, "g_layerTex"), 22);
    glUniform1i(glGetUniformLocation(progA, "g_bodyLens"), state.bodyLens || state.bhOn ? 1 : 0);
    {
        // небо зависит от места в Галактике: у другой туманности полоса Млечного Пути повёрнута
        // и облака в ней другие, а у далёкой галактики её нет вовсе
        double r2 = 0.0; for (int k = 0; k < 3; k++) r2 += (double)state.camPos[k] * state.camPos[k];
        const float rc = (float)std::sqrt(r2);
        if (rc < 60000.0f && state.flyT < 0.0f) state.skyPlace = 0;
        float o = std::fmin(std::fmax((rc - 560000.0f) / 100000.0f, 0.0f), 1.0f);
        glUniform1f(glGetUniformLocation(progA, "g_skyPlace"), (float)state.skyPlace);
        glUniform1f(glGetUniformLocation(progA, "g_skyOut"), std::fmax(state.skyFade, state.skyVolumes ? o * o * (3.0f - 2.0f * o) : 0.0f));
    }
    glActiveTexture(GL_TEXTURE0 + 4);
    glBindTexture(GL_TEXTURE_3D, noiseTex);
    glUniform1i(glGetUniformLocation(progA, "g_noise3D"), 4);
    glActiveTexture(GL_TEXTURE0 + 18);
    glBindTexture(GL_TEXTURE_3D, gnoiseTex);
    glUniform1i(glGetUniformLocation(progA, "g_gnoise"), 18);
    glActiveTexture(GL_TEXTURE0 + 5);
    glBindTexture(GL_TEXTURE_2D, state.skyMode == 2 && cmbTex ? cmbTex : skyTex);
    glUniform1i(glGetUniformLocation(progA, "g_sky"), 5);
    glActiveTexture(GL_TEXTURE0 + 6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, snapArr);
    glUniform1i(glGetUniformLocation(progA, "g_snaps"), 6);
    glUniform1i(glGetUniformLocation(progA, "g_snapCount"), snapCount);
    glActiveTexture(GL_TEXTURE0 + 8);
    glBindTexture(GL_TEXTURE_2D_ARRAY, planetArr);
    glUniform1i(glGetUniformLocation(progA, "g_planets"), 8);
    glActiveTexture(GL_TEXTURE0 + 9);
    glBindTexture(GL_TEXTURE_2D_ARRAY, earthArr);
    glUniform1i(glGetUniformLocation(progA, "g_earth"), 9);
    glActiveTexture(GL_TEXTURE0 + 10);
    glBindTexture(GL_TEXTURE_2D_ARRAY, reliefArr);
    glUniform1i(glGetUniformLocation(progA, "g_relief"), 10);
    glActiveTexture(GL_TEXTURE0 + 17);
    glBindTexture(GL_TEXTURE_2D_ARRAY, moonArr);
    glUniform1i(glGetUniformLocation(progA, "g_moons"), 17);
    glActiveTexture(GL_TEXTURE0 + 11);
    glBindTexture(GL_TEXTURE_2D, sunMap);
    glUniform1i(glGetUniformLocation(progA, "g_sunMap"), 11);
    glActiveTexture(GL_TEXTURE0 + 14);
    glBindTexture(GL_TEXTURE_2D_ARRAY, galArr);
    glUniform1i(glGetUniformLocation(progA, "g_galTex"), 14);
    glUniform1i(glGetUniformLocation(progA, "g_galN"), state.skyPhotos ? galLayers : 0);
    glActiveTexture(GL_TEXTURE0 + 20);
    glBindTexture(GL_TEXTURE_2D_ARRAY, giantArr);
    glUniform1i(glGetUniformLocation(progA, "g_giants"), 20);
    glActiveTexture(GL_TEXTURE0 + 19);
    glBindTexture(GL_TEXTURE_2D_ARRAY, diskArr);
    glUniform1i(glGetUniformLocation(progA, "g_diskTex"), 19);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_3D, dsVol);
    glUniform1i(glGetUniformLocation(progA, "g_dsVol"), 15);
    glActiveTexture(GL_TEXTURE0 + 21);
    glBindTexture(GL_TEXTURE_3D, dsSurf);
    glUniform1i(glGetUniformLocation(progA, "g_dsSurf"), 21);
    glUniform1i(glGetUniformLocation(progA, "g_dsVolN"), dsVolN);
    glUniform1i(glGetUniformLocation(progA, "g_turbo"), state.turbo ? 1 : 0);
    glUniform1f(glGetUniformLocation(progA, "g_reliefK"), state.reliefK);
    glUniform1f(glGetUniformLocation(progA, "g_dsVolD"), (float)dsVolD);
    {
        // объёмные галактики и туманности
        constexpr int VMAX = 256;
        float vol[VMAX][4] = {}, volA[VMAX][4] = {}, volB[VMAX][4] = {};
        int nv = 0;
        for (int i = 0; i < skyobj::kVolN && nv < 32 && state.skyVolumes; i++, nv++) {
            const skyobj::VolDesc& v = skyobj::kVols[i];
            skyobj::VolPlace p = skyobj::Place(v, state.skySeed);
            vol[nv][0] = p.c.x; vol[nv][1] = p.c.y; vol[nv][2] = p.c.z; vol[nv][3] = p.R;
            volA[nv][0] = p.axis.x; volA[nv][1] = p.axis.y; volA[nv][2] = p.axis.z; volA[nv][3] = (float)v.type;
            if (v.type == skyobj::VT_PHOTO) skyobj::PhotoShape(v, volA[nv]);
            volB[nv][0] = (float)(v.obj * 17 % 23) + 0.37f * state.skySeed; volB[nv][1] = v.p1; volB[nv][2] = v.type == skyobj::VT_PHOTO ? skyobj::kVolGain[skyobj::PhotoSlot(v.obj)] : v.p2; volB[nv][3] = v.bright;
        }
        if (state.skyVolumes) {
            for (int q = 0; q < skyobj::kRandNebN && nv < VMAX; q++, nv++) {
                const skyobj::RandNeb rn = skyobj::CatalogObj(q, state.skySeed);
                vol[nv][0] = rn.c.x; vol[nv][1] = rn.c.y; vol[nv][2] = rn.c.z; vol[nv][3] = rn.R;
                volA[nv][0] = rn.axis.x; volA[nv][1] = rn.axis.y; volA[nv][2] = rn.axis.z; volA[nv][3] = (float)rn.type;
                volB[nv][0] = rn.seed; volB[nv][1] = rn.p1; volB[nv][2] = rn.p2; volB[nv][3] = rn.bright;
            }
        }
        if (state.skyVolumes) {
            // к скоплению подлетели - вместо снимка на небе его галактики
            const skyobj::ClusterPlace cl = skyobj::Cluster(state.skySeed);
            float dx = cl.c.x - state.camPos[0], dy = cl.c.y - state.camPos[1], dz = cl.c.z - state.camPos[2];
            if (dx * dx + dy * dy + dz * dz < 64.0f * cl.R * cl.R)
                for (int q = 0; q < skyobj::kClusterN && nv < VMAX; q++, nv++) {
                    const skyobj::RandNeb rn = skyobj::ClusterObj(q, state.skySeed);
                    vol[nv][0] = rn.c.x; vol[nv][1] = rn.c.y; vol[nv][2] = rn.c.z; vol[nv][3] = rn.R;
                    volA[nv][0] = rn.axis.x; volA[nv][1] = rn.axis.y; volA[nv][2] = rn.axis.z; volA[nv][3] = (float)rn.type;
                    volB[nv][0] = rn.seed; volB[nv][1] = rn.p1; volB[nv][2] = rn.p2; volB[nv][3] = rn.bright;
                }
        }
        // Рядом с большой туманностью чужие мелкие туманности гасим: пятнышки у её края
        // читаются как мусор в кадре. Гаснут плавно по мере подлёта.
        {
            auto dist = [&](int i) { float d = 0.0f; for (int k = 0; k < 3; k++) d += (vol[i][k] - state.camPos[k]) * (vol[i][k] - state.camPos[k]); return std::sqrt(d); };
            float keep = 1.0f;
            for (int i = 0; i < nv; i++)
                if ((int)volA[i][3] == skyobj::VT_PHOTO) keep = std::fmin(keep, std::fmax(0.0f, (dist(i) / vol[i][3] - 5.0f) / 5.0f));
            nebFar = keep;
            int near_ = 0;
            for (int i = 1; i < nv; i++) if ((int)volA[i][3] == skyobj::VT_PHOTO && ((int)volA[near_][3] != skyobj::VT_PHOTO || dist(i) / vol[i][3] < dist(near_) / vol[near_][3])) near_ = i;
            int m = 0;
            for (int i = 0; i < nv && keep < 1.0f; i++) {
                bool dim = (int)volA[i][3] != skyobj::VT_SPIRAL && (int)volA[i][3] != skyobj::VT_ELLIPT && i != near_ && dist(i) > 1.5f * vol[i][3];
                if (dim && keep <= 0.0f) continue;
                if (m != i) for (int k = 0; k < 4; k++) { vol[m][k] = vol[i][k]; volA[m][k] = volA[i][k]; volB[m][k] = volB[i][k]; }
                if (dim) volB[m][3] *= keep;
                m++;
            }
            if (keep < 1.0f) nv = m;
        }
        // Без дыры и нейтронных звёзд лучи прямые: что за кадром, то и не считаем.
        bool straight = !state.bhOn && !state.ff.active;
        for (const Body& b : state.bodies) if (b.type != bodies::Planet && b.type != bodies::Star) straight = false;
        if (straight && nv > 1) {
            float tx = std::tan(state.fovDeg * 0.0087266463f), ty = tx * currentRenderH / std::fmax((float)currentRenderW, 1.0f);
            float half = std::atan(std::sqrt(tx * tx + ty * ty)) + 0.15f;     // запас: камера поворачивается за кадр
            int m = 0;
            for (int i = 0; i < nv; i++) {
                float d[3], D = 0.0f, dt = 0.0f;
                for (int k = 0; k < 3; k++) { d[k] = vol[i][k] - state.camPos[k]; D += d[k] * d[k]; dt += d[k] * state.camFwd[k]; }
                D = std::sqrt(D);
                if (D > vol[i][3]) {
                    float th = std::acos(std::fmax(-1.0f, std::fmin(1.0f, dt / D)));
                    if (th > half + std::asin(vol[i][3] / D)) continue;
                }
                if (m != i) for (int k = 0; k < 4; k++) { vol[m][k] = vol[i][k]; volA[m][k] = volA[i][k]; volB[m][k] = volB[i][k]; }
                m++;
            }
            nv = m > 0 ? m : 1;                                                // ноль включил бы старый плоский фон
        }
        // в шейдер входит 48 облаков: берём самые крупные на небе, остальные меньше пикселя-двух
        {
            int ord[VMAX]; float A[VMAX];
            for (int i = 0; i < nv; i++) {
                float D = 0.0f;
                for (int k = 0; k < 3; k++) { float d = vol[i][k] - state.camPos[k]; D += d * d; }
                ord[i] = i; A[i] = vol[i][3] * vol[i][3] / std::fmax(D, 1.0f);
            }
            if (nv > 48) {
                std::partial_sort(ord, ord + 48, ord + nv, [&](int a, int b) { return A[a] > A[b]; });
                float tmp[48][4];
                for (auto* arr : {vol, volA, volB}) {
                    for (int i = 0; i < 48; i++) for (int k = 0; k < 4; k++) tmp[i][k] = arr[ord[i]][k];
                    std::memcpy(arr, tmp, sizeof tmp);
                }
                nv = 48;
            }
        }
        // от ближних к дальним: шейдер складывает их по порядку, и ближнее облако закрывает
        // то, что за ним
        {
            int ord[48]; float D[48];
            for (int i = 0; i < nv; i++) {
                ord[i] = i; D[i] = 0.0f;
                for (int k = 0; k < 3; k++) { float d = vol[i][k] - state.camPos[k]; D[i] += d * d; }
            }
            std::sort(ord, ord + nv, [&](int a, int b) { return D[a] < D[b]; });
            float tmp[48][4];
            for (auto* arr : {vol, volA, volB}) {
                for (int i = 0; i < nv; i++) for (int k = 0; k < 4; k++) tmp[i][k] = arr[ord[i]][k];
                std::memcpy(arr, tmp, sizeof(float) * 4 * nv);
            }
        }
        glUniform1i(glGetUniformLocation(progA, "g_volN"), nv);
        glUniform4fv(glGetUniformLocation(progA, "g_vol"), 48, &vol[0][0]);
        glUniform4fv(glGetUniformLocation(progA, "g_volA"), 48, &volA[0][0]);
        glUniform4fv(glGetUniformLocation(progA, "g_volB"), 48, &volB[0][0]);
    }
    glActiveTexture(GL_TEXTURE0 + 12);
    glBindTexture(GL_TEXTURE_2D_ARRAY, bakeAlb);
    glUniform1i(glGetUniformLocation(progA, "g_bakeAlb"), 12);
    glActiveTexture(GL_TEXTURE0 + 13);
    glBindTexture(GL_TEXTURE_2D_ARRAY, bakeRel);
    glUniform1i(glGetUniformLocation(progA, "g_bakeRel"), 13);
    {
        // куски газа разорванной звезды (Tde.h)
        if (!tdeTex) {
            glGenTextures(1, &tdeTex);
            glBindTexture(GL_TEXTURE_2D, tdeTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, tde::N, 4, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        glActiveTexture(GL_TEXTURE0 + 7);
        glBindTexture(GL_TEXTURE_2D, tdeTex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tde::N, 4, GL_RGBA, GL_FLOAT, &tde::G().tex[0][0][0]);
        glUniform1i(glGetUniformLocation(progA, "g_tdeTex"), 7);
    }
    glUniform1i(glGetUniformLocation(progA, "g_cmb"), state.skyMode == 2 && cmbTex ? 1 : 0);
    glUniform1i(glGetUniformLocation(progA, "g_skyMode"), ((state.skyMode == 1 && skyLoaded) || (state.skyMode == 2 && cmbTex)) ? 1 : 0);
    glUniform1f(glGetUniformLocation(progA, "g_skyExposure"), state.skyExposure * state.skyGain);
    glUniform1f(glGetUniformLocation(progA, "g_skySeed"), (float)state.skySeed);
    {
        // По умолчанию центр Галактики (u=0.742, v=0.656 на карте) стоит за дырой
        // для стартового вида камеры (смотрит вдоль -z, чуть вниз).
        auto norm = [](float v[3]) { float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]); for (int i = 0; i < 3; i++) v[i] /= l; };
        float th = 0.656f * 3.14159265f, ph = (0.742f - 0.5f) * 6.2831853f;
        float g[3] = {std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
        float d[3] = {0.0f, -0.12f, -1.0f}; norm(d);
        float ax[3] = {d[1]*g[2] - d[2]*g[1], d[2]*g[0] - d[0]*g[2], d[0]*g[1] - d[1]*g[0]};
        float s = std::sqrt(ax[0]*ax[0] + ax[1]*ax[1] + ax[2]*ax[2]);
        float c = d[0]*g[0] + d[1]*g[1] + d[2]*g[2];
        float R[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
        if (s > 1e-6f) {
            for (int i = 0; i < 3; i++) ax[i] /= s;
            float k = 1.0f - c;
            float x = ax[0], y = ax[1], z = ax[2];
            float r[3][3] = {{c + x*x*k, x*y*k - z*s, x*z*k + y*s},
                             {y*x*k + z*s, c + y*y*k, y*z*k - x*s},
                             {z*x*k - y*s, z*y*k + x*s, c + z*z*k}};
            for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i][j] = r[i][j];
        }
        // дополнительный поворот из панели: сначала крутим направление вокруг вертикали
        float a = state.skyYaw * 3.14159265f / 180.0f, ca = std::cos(a), sa = std::sin(a);
        float Y[3][3] = {{ca, 0, sa}, {0, 1, 0}, {-sa, 0, ca}};
        float M[3][3];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
            M[i][j] = 0; for (int k2 = 0; k2 < 3; k2++) M[i][j] += R[i][k2] * Y[k2][j];
        }
        // в GLSL mat3 по столбцам: передаём с транспонированием
        glUniformMatrix3fv(glGetUniformLocation(progA, "g_skyRot"), 1, GL_TRUE, &M[0][0]);
    }
    // время прохода трассировки на GPU (результат забираем кадром позже, чтобы не ждать)
    if (!timerQuery[0]) glGenQueries(2, timerQuery);
    GLuint q = timerQuery[frame % 2];
    if (frame >= 2) {
        GLuint64 ns = 0;
        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
        float ms = ns / 1.0e6f;
        gpuTraceMs = gpuTraceMs <= 0.0f ? ms : gpuTraceMs * 0.9f + ms * 0.1f;
    }
    glBeginQuery(GL_TIME_ELAPSED, q);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glEndQuery(GL_TIME_ELAPSED);

    // Buffer C (Blur H)
    glBindFramebuffer(GL_FRAMEBUFFER, fboC.fbo);
    bindUniforms(progC, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progC, 0, fboB[frame%2].tex, currentRenderW, currentRenderH); 
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Buffer D (Blur V)
    glBindFramebuffer(GL_FRAMEBUFFER, fboD.fbo);
    bindUniforms(progD, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progD, 0, fboC.tex, currentRenderW, currentRenderH);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Image (Composite to Screen)
    glBindFramebuffer(GL_FRAMEBUFFER, outFbo.fbo);
    // вне вьюпорта (под панелями) - просто тёмный фон
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.09f, 0.09f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(state.viewX, state.viewY, state.viewW, state.viewH);
    bindUniforms(progImage, state.viewW, state.viewH, time, dt, frame, state);
    // у туманности ореол от bloom - второй, размытый кадр поверх чёткого: мыло и чужой цвет
    glUniform1f(glGetUniformLocation(progImage, "g_bloomK"), state.bhOn ? 0.0015f + 0.0785f * nebFar : 0.0015f);
    glUniform2f(glGetUniformLocation(progImage, "g_viewOffset"), (float)state.viewX, (float)state.viewY);
    glActiveTexture(GL_TEXTURE0 + 5);
    glBindTexture(GL_TEXTURE_2D, fboA[frame%2].layer);
    glUniform1i(glGetUniformLocation(progImage, "g_layerTex"), 5);
    glUniform1i(glGetUniformLocation(progImage, "g_layerShow"), state.layerShow);
    bindTexture(progImage, 0, fboA[frame%2].tex, currentRenderW, currentRenderH);
    bindTexture(progImage, 3, fboD.tex, currentRenderW, currentRenderH);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::ReadCamera(SimulationState& state, int frame) {
    if (currentRenderW < 8) return;
    float px[6 * 4] = {0};
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[frame % 2].fbo);
    glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, px);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    // служебные пиксели справа налево: 1 up, 2 right, 3 pos, 4 fwd, 5 мышь, 6 время и знак вселенной
    for (int i = 0; i < 3; i++) {
        state.camFwd[i] = px[2 * 4 + i];
        if (!state.ff.active) state.camPos[i] = px[3 * 4 + i];
    }
    if (px[0 * 4 + 1] != 0.0f) state.uniSign = px[0 * 4 + 1] < 0.0f ? -1.0f : 1.0f;
}

void Renderer::CaptureSnapshot(const SimulationState& st) {
    int vx = st.viewX, vy = st.viewY, w = st.viewW, h = st.viewH;
    if (!snapArr) {
        glGenTextures(1, &snapArr);
        glBindTexture(GL_TEXTURE_2D_ARRAY, snapArr);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, SNAP_W, SNAP_H, SNAP_N, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenTextures(1, &snapTex);
        glBindTexture(GL_TEXTURE_2D, snapTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SNAP_W, SNAP_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glGenFramebuffers(1, &snapFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, snapFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, snapTex, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    // уменьшаем кадр окна в маленькую текстуру и кладём её в следующий слой массива
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, snapFbo);
    glBlitFramebuffer(vx, vy, vx + w, vy + h, 0, 0, SNAP_W, SNAP_H, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, snapFbo);
    glBindTexture(GL_TEXTURE_2D_ARRAY, snapArr);
    glCopyTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, snapNext, 0, 0, SNAP_W, SNAP_H);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    snapNext = (snapNext + 1) % SNAP_N;
    if (snapCount < SNAP_N) snapCount++;
}

unsigned int Renderer::EhtTexture(int& w, int& h) {
    if (!ehtTried) {
        ehtTried = true;
        const char* paths[] = {"assets/eht/m87_eht2019.jpg", "../assets/eht/m87_eht2019.jpg"};
        int n = 0; unsigned char* px = nullptr;
        for (const char* p : paths) { px = stbi_load(p, &ehtW, &ehtH, &n, 3); if (px) break; }
        if (px) {
            glGenTextures(1, &ehtTex);
            glBindTexture(GL_TEXTURE_2D, ehtTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, ehtW, ehtH, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
            stbi_image_free(px);
        }
    }
    w = ehtW; h = ehtH;
    return ehtTex;
}

bool Renderer::SaveBackBuffer(const char* path, int w, int h) {
    std::vector<unsigned char> pixels((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    if (outFbo.fbo) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, outFbo.fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    } else glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    stbi_flip_vertically_on_write(1);
    std::string ps(path);
    if (ps.size() > 4 && ps.substr(ps.size() - 4) == ".jpg") return stbi_write_jpg(path, w, h, 4, pixels.data(), 95) != 0;
    return stbi_write_png(path, w, h, 4, pixels.data(), w * 4) != 0;
}

void Renderer::CheckAndSaveScreenshot(SimulationState& state, float& screenshotTimer) {
    if (state.takeScreenshot) {
        std::vector<unsigned char> pixels(state.viewW * state.viewH * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(state.viewX, state.viewY, state.viewW, state.viewH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        stbi_flip_vertically_on_write(1);
        
        static int shotCounter = 1;
        char filename[256];
        std::filesystem::create_directories("screenshoots");
        sprintf(filename, "screenshoots/screenshot_%d.png", shotCounter++);
        stbi_write_png(filename, state.viewW, state.viewH, 4, pixels.data(), state.viewW * 4);
        
        state.takeScreenshot = false;
        screenshotTimer = 3.0f;
    }
}

void Renderer::CheckAndRecordVideo(SimulationState& state, float dt) {
    if (state.recording) {
        wasRecording = true;
        recordAccum += dt;
        if (recordAccum > 1.0f / 30.0f) {
            recordAccum -= 1.0f / 30.0f;
                if (!ffmpegPipe) {
                    // без интерфейса пишем только сцену, с интерфейсом - всё окно
                    recordX = state.captureImGui ? 0 : state.viewX;
                    recordY = state.captureImGui ? 0 : state.viewY;
                    recordWidth = (state.captureImGui ? state.windowWidth : state.viewW) & ~1;
                    recordHeight = (state.captureImGui ? state.windowHeight : state.viewH) & ~1;
                    std::filesystem::create_directories("video");
                int vidIdx = 1;
                char outFilename[256];
                while (true) {
                    sprintf(outFilename, "video/video%d.mp4", vidIdx);
                    if (!std::filesystem::exists(outFilename)) break;
                    vidIdx++;
                }
                strcpy(state.lastSavedVideo, outFilename);
                char cmd[512];
                sprintf(cmd, "ffmpeg -y -f rawvideo -vcodec rawvideo -s %dx%d -pix_fmt rgba -r 30 -i - -c:v libx264 -preset ultrafast -pix_fmt yuv420p \"%s\"", recordWidth, recordHeight, outFilename);
#ifdef _WIN32
                ffmpegPipe = _popen(cmd, "wb");
#else
                ffmpegPipe = popen(cmd, "w");
#endif
                std::cout << "Started recording to " << outFilename << "...\n";
            }
            
            std::vector<unsigned char> pixels(recordWidth * recordHeight * 4);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0); // ImGui мог оставить свой шаг строк
            glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
            glPixelStorei(GL_PACK_SKIP_ROWS, 0);
            glReadBuffer(GL_BACK);
            glReadPixels(recordX, recordY, recordWidth, recordHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            
            if (ffmpegPipe) {
                int rowSize = recordWidth * 4;
                std::vector<unsigned char> flipped(recordWidth * recordHeight * 4);
                for (int i = 0; i < recordHeight; ++i) {
                    memcpy(&flipped[i * rowSize], &pixels[(recordHeight - 1 - i) * rowSize], rowSize);
                }
                fwrite(flipped.data(), 1, flipped.size(), ffmpegPipe);
            }
        }
    } else {
        if (wasRecording) {
            wasRecording = false;
            if (ffmpegPipe) {
                std::cout << "Saving MP4 video (flushing pipe)...\n";
#ifdef _WIN32
                _pclose(ffmpegPipe);
#else
                pclose(ffmpegPipe);
#endif
                ffmpegPipe = nullptr;
                state.videoSavedTimer = 3.0f;
                std::cout << "Video saved successfully to " << state.lastSavedVideo << "!\n";
            }
        }
    }
}
