#include "TextureLibrary.h"
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstring>
#include <string>
#include <iostream>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include "stb_image.h"

void TextureLibrary::Load() {
    LoadSky();
    LoadPlanets();
    BuildNoise();
}

void TextureLibrary::LoadSky() {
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
}

void TextureLibrary::LoadPlanets() {
    // Карты планет: Solar System Scope (CC BY 4.0), Луна - LRO (NASA), 4096x2048. Слои:
    // 0 луна, 1 марс, 2 меркурий, 3 пусто, 4 юпитер,
    // 5 сатурн, 6 нептун, 7 уран, 8 венера, 9 кольцо сатурна (строка по радиусу).
    // g_earth, 8192x4096: 0 - Земля днём (в альфе облака), 1 - ночью, 2 - Луна, 3 - Марс.
    // Рельеф - g_relief, те же слои: R, G - наклон на восток и на север (t / (1 + |t|)),
    // B - высота 0..1. Луна - LOLA, Марс - MOLA, слой 3 - Земля (B - маска воды).
    const int W = 4096, H = 2048, L = 10;
    std::vector<unsigned char> buf((size_t)W * H * 4 * L, 0);
    // Карты распаковываются заранее в три потока, в том же порядке, в каком их ждёт
    // загрузка ниже; вперёд - не больше восьми, чтобы не занимать лишнюю память.
    struct Pre { const char* name; int comp; unsigned char* px; int w, h; bool done; };
    std::vector<Pre> pre;
    for (const char* n3 : {"moon.jpg", "mars.jpg", "mercury.jpg", "jupiter.jpg", "saturn.jpg", "neptune.jpg", "uranus.jpg",
                           "venus_atmosphere.jpg", "earth8k_day.jpg", "earth8k_clouds.jpg", "earth8k_night.jpg", "moon8k.jpg", "mars8k.jpg",
                           "moons/io.jpg", "moons/europa.jpg", "moons/ganymede.jpg", "moons/callisto.jpg", "moons/titan.jpg",
                           "moons/enceladus.jpg", "moons/triton.jpg", "moons/charon.jpg", "moons/rhea.jpg", "moons/dione.jpg",
                           "moons/tethys.jpg", "moons/mimas.jpg", "moons/iapetus.jpg", "moons/pluto.jpg", "moons/ceres.jpg",
                           "moons/vesta.jpg", "moon_relief.jpg", "mars_relief.jpg", "mercury_relief.jpg", "earth_relief.jpg",
                           "ceres_relief.jpg", "vesta_relief.jpg", "charon_relief.jpg", "pluto_relief.jpg", "earth_dem.jpg", "sun_map.jpg"})
        pre.push_back({n3, std::strcmp(n3, "earth8k_clouds.jpg") == 0 ? 1 : 3, nullptr, 0, 0, false});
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
        unsigned char* px = load("saturn_ring4k.png", 4, w, h);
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

    // то, к чему подлетают вплотную, - в 8k. Слои грузим по одному, без общего буфера
    const int EW = 8192, EH = 4096;
    glGenTextures(1, &earthArr);
    glBindTexture(GL_TEXTURE_2D_ARRAY, earthArr);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, EW, EH, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    {
        std::vector<unsigned char> eb((size_t)EW * EH * 4);
        const char* en[4] = {"earth8k_day.jpg", "earth8k_night.jpg", "moon8k.jpg", "mars8k.jpg"};
        for (int l = 0; l < 4; l++) {
            int w = 0, h = 0, cw = 0, ch = 0;
            unsigned char* px = load(en[l], 3, w, h);
            unsigned char* cl = l == 0 ? load("earth8k_clouds.jpg", 1, cw, ch) : nullptr;
            bool okC = cl && cw == EW && ch == EH;
            if (px && w == EW && h == EH) {
                for (size_t k = 0; k < (size_t)EW * EH; k++) {
                    unsigned char* d = &eb[k * 4];
                    d[0] = px[k * 3]; d[1] = px[k * 3 + 1]; d[2] = px[k * 3 + 2]; d[3] = okC ? cl[k] : (l == 0 ? 0 : 255);
                }
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, l, EW, EH, 1, GL_RGBA, GL_UNSIGNED_BYTE, eb.data());
            }
            if (px) stbi_image_free(px);
            if (cl) stbi_image_free(cl);
        }
    }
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
        const int VN = 224, VC = 15, VK = 27;
        const char* vn[VK] = {"crab", "horse", "carina", "pillars", "orion", "helix", "ring", "cat", "veil", "cena", "herca", "qso", "m87", "n4449", "n1427a",
                                "butterfly", "dumbbell", "rosette", "crescent", "jelly", "trunk", "lmc", "smc", "trifid", "bubble", "bug", "dumbbell"};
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
        const int DN = 4096, DL = 13;
        const char* dn[DL] = {"m101", "m51", "n1232", "m83", "n1300", "n6744", "hoag", "n4449", "n1427a", "m33", "m31", "lmc", "smc"};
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

void TextureLibrary::BuildNoise() {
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

GLuint TextureLibrary::Eht(int& w, int& h) {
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
