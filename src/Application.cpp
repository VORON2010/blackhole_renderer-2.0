#include "Application.h"
#include <thread>
#include <chrono>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <cctype>
#include <algorithm>
#include <imgui.h>
#include "Tesseract.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "Gw.h"
#include "FreeFall.h"
#include "SkyObjects.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

Application::Application() {}
Application::~Application() {
    ui.Shutdown();
    if (window) glfwDestroyWindow(window);
    glfwTerminate();
}

void Application::keyCallbackStatic(GLFWwindow* window, int key, int scancode, int action, int mods) {
    Application* app = (Application*)glfwGetWindowUserPointer(window);
    if (app) app->keyCallback(key, action);
}

void Application::keyCallback(int key, int action) {
    if (action == GLFW_PRESS) {
        if (key == GLFW_KEY_B) state.showSettings = !state.showSettings;
        if (key == GLFW_KEY_M) state.showMap = !state.showMap;
        if (key == GLFW_KEY_N) state.showMonitor = !state.showMonitor;
        if (key == GLFW_KEY_K) state.showSingMap = !state.showSingMap;
        if (key == GLFW_KEY_G) state.ffRequest = state.ff.active ? -1 : 1;
        if (key == GLFW_KEY_T) {
            // вручную: провалиться в тессеракт или выбраться обратно
            if (state.tessBlend > 0.5f || tessDir > 0.0f) { tessDir = -1.0f; state.tessForce = false; }
            else { tessDir = 1.0f; tessTeleported = false; }
        }
        if (key == GLFW_KEY_F12) state.takeScreenshot = true;
        if (key == GLFW_KEY_F11) ToggleFullscreen();
        if (key == GLFW_KEY_R && (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)) state.resetRequest = true;
        if (key == GLFW_KEY_F5) {
            state.recording = !state.recording;
        }
        if (key == GLFW_KEY_F6) {
            // ключевой кадр по хоткею
            Keyframe kf;
            unsigned int fbo = renderer.GetCurrentCameraFBO(frame);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
            float camData[4];
            int w = (int)(state.viewW * state.renderScale);
            if (state.recording && state.offlineRender) w = state.viewW; // при записи кадр всегда в полный размер
            glReadPixels(w - 3, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.pos[0] = camData[0]; kf.pos[1] = camData[1]; kf.pos[2] = camData[2];
            glReadPixels(w - 4, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.fwd[0] = camData[0]; kf.fwd[1] = camData[1]; kf.fwd[2] = camData[2];
            glReadPixels(w - 2, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.right[0] = camData[0]; kf.right[1] = camData[1]; kf.right[2] = camData[2];
            glReadPixels(w - 1, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.up[0] = camData[0]; kf.up[1] = camData[1]; kf.up[2] = camData[2];
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

            kf.spin = state.spin; kf.q = state.q; kf.acc = state.accretionRate;
            kf.bright = state.brightmut; kf.dark = state.darkmut; kf.redden = state.reddening;
            kf.sat = state.saturation; kf.jetBright = state.jetBrightmut; kf.jetLength = state.jetLength; kf.jetWidth = state.jetWidth;
            kf.color[0] = state.diskColor[0]; kf.color[1] = state.diskColor[1]; kf.color[2] = state.diskColor[2];
            kf.radius = state.outerRadiusRs; kf.bhSize = state.bhSize; kf.rot = state.diskRotSpeed;
            kf.time = state.keyframes.empty() ? 0.0f : state.keyframes.back().time + 3.0f; 
            state.keyframes.push_back(kf);
        }
        if (key == GLFW_KEY_F7) {
            if (state.keyframes.size() >= 2) {
                state.playCinematic = !state.playCinematic;
                state.cinematicTime = 0.0f;
                state.forceCamPos = state.playCinematic;
            }
        }
    }
}

void Application::ToggleFullscreen() {
    static bool fullscreen = false;
    static int wx, wy, ww, wh;
    fullscreen = !fullscreen;
    if (fullscreen) {
        glfwGetWindowPos(window, &wx, &wy);
        glfwGetWindowSize(window, &ww, &wh);
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window, nullptr, wx, wy, ww, wh, 0);
    }
}

// Всё как при запуске: параметры по умолчанию, камера на старте, наша вселенная.
void Application::ResetScene() {
    int w = state.windowWidth, h = state.windowHeight;
    bool panel = state.showSettings;
    state = SimulationState();
    state.windowWidth = w; state.windowHeight = h; state.showSettings = panel;
    tessDir = 0.0f; tessTeleported = false;
    float p[3] = {-2.0f, -3.6f, 22.0f}, t[3] = {-2.0f, -0.3f, 0.0f};
    PlaceCamera(p, t);
    releaseFrames = 3;
    state.uniSignRequest = 1.0f;
}

static bool parse3(const char* s, float out[3]) {
    return s && std::sscanf(s, "%f,%f,%f", &out[0], &out[1], &out[2]) == 3;
}

bool Application::ApplySet(const char* kv) {
    const char* eq = std::strchr(kv, '=');
    if (!eq) return false;
    std::string k(kv, eq - kv);
    float v = (float)std::atof(eq + 1);
    struct F { const char* name; float* p; };
    F fs[] = {
        {"spin", &state.spin}, {"q", &state.q}, {"acc", &state.accretionRate},
        {"bright", &state.brightmut}, {"dark", &state.darkmut}, {"jet", &state.jetBrightmut},
        {"radius", &state.outerRadiusRs}, {"size", &state.bhSize}, {"rot", &state.diskRotSpeed},
        {"quality", &state.quality}, {"bh2mass", &state.bh2Mass}, {"bh2dist", &state.bh2Dist},
        {"bh2disk", &state.bh2DiskOuter}, {"bh2spin", &state.bh2Spin}, {"gwboost", &state.gwBoost}, {"orbit", &state.orbitSpeed}, {"phase", &state.bh2Phase},
        {"skyexp", &state.skyExposure}, {"ffspeed", &state.ffSpeed}, {"fftime", &state.ffTimeScale}, {"skyyaw", &state.skyYaw},
        {"stardist", &state.starDist}, {"starq", &state.starQ}, {"starfill", &state.starFill},
        {"starbright", &state.starBright}, {"starorbit", &state.starOrbitSpeed}, {"starphase", &state.starPhase}, {"starlife", &state.starLife},
        {"startime", &state.starTime}, {"tdeskip", &state.tdeSkip}, {"tdespeed", &state.tdeSpeed}, {"tdeincl", &state.tdeIncl}, {"tdeomega", &state.tdeOmega}, {"tdebeta", &state.tdeBeta}, {"tdestar", &state.tdeStarR}, {"tdecirc", &state.tdeCirc}, {"spiral", &state.spiralLeft}, {"feed", &state.feed}, {"dcr", &state.diskColor[0]}, {"dcg", &state.diskColor[1]}, {"dcb", &state.diskColor[2]}, {"redden", &state.reddening}, {"sat", &state.saturation}, {"consumespeed", &state.starConsumeSpeed},
        {"twist", &state.tessTwist}, {"blend", &state.tessBlend}, {"tesstime", &state.tessTime}, {"time", &startTime},
    };
    for (auto& f : fs) if (k == f.name) { *f.p = v; return true; }
    if (k == "ringview" || k == "beltview") { state.sceneViewRequest = k == "ringview" ? 1 : 2; ringBody = (int)v; return true; }
    if (k == "atm") { state.atmGlow = v; return true; }
    if (k == "plasma") { state.plasmaSpeed = v; return true; }
    if (k == "diskmode") { state.diskMode = (int)v; return true; }
    if (k == "binary") { state.binary = v > 0.5f; return true; }
    if (k == "bh2jets") { state.bh2Jets = v > 0.5f; return true; }
    if (k == "inspiral") { state.inspiral = v > 0.5f; return true; }
    if (k == "enter") { enterAtFrame = (int)v; return true; }
    if (k == "holdw") { holdKeyFrom = (int)v; return true; }
    if (k == "snapint") { state.snapInterval = v; return true; }
    if (k == "reset") { state.resetRequest = v > 0.5f; return true; }
    if (k == "grid") { state.gridMode = (int)v; return true; }
    if (k == "eht") { state.ehtMode = v > 0.5f; return true; }
    if (k == "tde") { state.tdeOn = v > 0.5f; state.tdeRequest = state.tdeOn; return true; }
    if (k == "tdeview") { state.tdeViewRequest = v > 0.5f; return true; }
    if (k == "tdefollow") { state.tdeFollow = v > 0.5f; return true; }
    if (k == "autoq") { state.autoQuality = v > 0.5f; return true; }
    if (k == "startemp") { state.starTemp = v; state.starRandomColor = false; return true; }
    if (k == "tab") { state.openTab = (int)v; return true; }
    if (k == "turbo") { state.turbo = v > 0.5f; return true; }
    if (k == "relief") { state.reliefK = v; return true; }
    if (k == "vol") { state.skyVolumes = v > 0.5f; return true; }
    if (k == "photos") { state.skyPhotos = v > 0.5f; return true; }
    if (k == "fps") { state.targetFps = v; return true; }
    if (k == "res") {   // высота кадра рендера; 0 - авто
        state.resPreset = v > 0.5f ? 6 : 0; state.resHeight = (int)v;
        if (state.resPreset == 0) { state.autoQuality = true; state.renderScale = 1.0f; }
        return true;
    }
    if (k == "star") { state.starOn = v > 0.5f; return true; }
    if (k == "consume") { state.starConsume = v > 0.5f; return true; }
    if (k == "starview") { state.starViewRequest = v > 0.5f; return true; }
    if (k == "tdemode") { state.tdeMode = (int)v; return true; }
    if (k == "static") { state.staticEatRequest = v > 0.5f; return true; }
    if (k == "starstatic") { state.starStatic = v > 0.5f; return true; }
    if (k == "binview") { state.binViewRequest = v > 0.5f; return true; }
    if (k == "doppler") { state.dopplerColor = v > 0.0f; if (v > 0.0f) state.dopplerStrength = v; return true; }
    if (k == "interior") { state.interiorMode = (int)v; return true; }
    if (k == "m87view") { state.ehtViewRequest = v > 0.5f; return true; }
    if (k == "ehtroll") { state.ehtRoll = v; return true; }
    if (k == "freefall") { state.ffRequest = v > 1.5f ? 2 : (v > 0.5f ? 1 : 0); return true; }
    if (k == "map") { state.showMap = v > 0.5f; return true; }
    if (k == "singmap") { state.showSingMap = v > 0.5f; return true; }
    if (k == "panel") { state.showSettings = v > 0.5f; return true; }
    if (k == "dims") { state.tessDims = (int)v; return true; }
    if (k == "fdims") { state.fracDims = (int)v; return true; }
    if (k == "sky") { state.skyMode = (int)v; return true; }
    if (k == "skyseed") { state.skySeed = (int)v; return true; }
    if (k == "fov") { state.fovDeg = v; return true; }
    if (k == "around") { state.teleportOrbit = v; return true; }
    if (k == "near") { state.teleportNear = v; return true; }
    if (k == "bodylens") { state.bodyLens = v > 0.5f; return true; }
    if (k == "layer") { state.layerShow = (int)v; return true; }
    if (k == "fly") { state.flyRequest = (int)v; state.skyObject = (int)v; return true; }
    if (k == "flyat") { state.flyHold = v; return true; }
    if (k == "goto") { state.teleportRequest = (int)v; state.skyObject = (int)v; return true; }
    // юлианская дата для Солнечной системы (ставить до bodies=4)
    if (k == "jd") { state.jd = v; return true; }
    if (k == "bg") { state.showBackground = v > 0.5f; return true; }
    if (k == "bodies") {
        bodies::Preset(state, (int)v);
        // список тел - для тестов из командной строки (номер для bodyview)
        for (int i = 0; i < (int)state.bodies.size(); i++) {
            const Body& b = state.bodies[i];
            std::cerr << i << " " << b.name << " look " << b.look << " teq " << (int)b.teqBake << " R " << b.radius * 1000.0f << " km\n";
        }
        return true;
    }
    if (k == "bodyadd") { state.bodyAddRequest = (int)v; return true; }
    if (k == "bodyview") { state.bodyViewRequest = (int)v; return true; }
    if (k == "bh") { state.bhOn = v > 0.5f; return true; }
    if (k == "bodyspeed") { state.bodiesSpeed = v; return true; }
    if (k == "bodypause") { state.bodiesPause = v > 0.5f; return true; }
    if (k == "sheety") { state.sheetY = v; return true; }
    if (k == "sheetdepth") { state.sheetDepth = v; return true; }
    if (k == "sheetstep") { state.sheetStep = v; return true; }
    if (k == "sheetbright") { state.sheetBright = v; return true; }
    if (k == "mapyaw") { state.mapYaw = v; state.mapFollow = false; return true; }
    if (k == "mappitch") { state.mapPitch = v; return true; }
    if (k == "warp") { state.timeWarp = v; return true; }
    if (k == "slow") { state.pulsarSlow = v; return true; }
    if (k == "orbits") { state.showOrbits = v > 0.5f; return true; }
    if (k == "follow") { state.followBody = (int)v; return true; }
    if (k == "expo") { state.exposureBias = v; return true; }
    if (k == "autoexpo") { state.autoExposure = v > 0.5f; return true; }
    if (k == "seed") { state.addSeed = (int)v; return true; }
    if (k == "addmass") { state.addMass = v; return true; }
    if (k == "addunit") { state.addMassUnit = (int)v; return true; }
    if (k == "adddist") { state.addDist = v; return true; }
    if (k == "addbymass") { state.bodyAddByMass = v > 0.5f; return true; }
    if (k == "viewphase") { viewPhase = v; return true; }
    if (k == "viewdist") { viewDist = v; return true; }
    if (k == "viewup") { viewUp = v; return true; }
    if (k == "viewaim") { viewAim = v; return true; }        // на сколько радиусов поднять прицел: вид на горизонт с низкой орбиты
    if (k == "lookat") { lookAt = (int)v; return true; }
    if (k == "gw") { state.gwShow = v > 0.5f; return true; }
    if (k == "gwsheet") { state.gwSheet = v; return true; }
    if (k == "gwboost") { state.gwVisBoost = v; return true; }
    if (k.compare(0, 4, "body") == 0 && k.size() > 5 && std::isdigit((unsigned char)k[4]) && k.find('.') != std::string::npos) {
        // body0.radius=... - поле тела по номеру (для тестов)
        size_t dot = k.find('.');
        int i = std::atoi(k.substr(4, dot - 4).c_str());
        if (i >= (int)state.bodies.size()) return false;
        Body& b = state.bodies[i];
        std::string f = k.substr(dot + 1);
        if (f == "x" || f == "y" || f == "z") { b.pos[f[0] - 'x'] = v; return true; }
        struct BF { const char* name; float* p; } bf[] = {
            {"mass", &b.mass}, {"radius", &b.radius}, {"temp", &b.temp}, {"bright", &b.bright}, {"period", &b.period},
            {"mag", &b.magTilt}, {"tilt", &b.axisTilt}, {"yaw", &b.axisYaw}, {"beam", &b.beamLen}, {"beamw", &b.beamWidth},
            {"bend", &b.bend}, {"magneto", &b.magneto}, {"nebula", &b.nebula}, {"corona", &b.corona}, {"phase", &b.rotPhase},
        };
        for (auto& e : bf) if (f == e.name) { *e.p = v; return true; }
        if (f == "look") { b.look = (int)v; return true; }
        return false;
    }
    std::cerr << "unknown --set key: " << k << "\n";
    return false;
}

bool Application::LoadViews(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        View v{};
        char out[512];
        int used = 0;
        if (std::sscanf(line, "%511s %f %f %f %f %f %f %f%n", out, &v.p[0], &v.p[1], &v.p[2], &v.l[0], &v.l[1], &v.l[2], &v.fov, &used) < 8) continue;
        v.out = out;
        char kv[256];
        const char* rest = line + used;
        int adv = 0;
        while (std::sscanf(rest, "%255s%n", kv, &adv) == 1) { v.sets.push_back(kv); rest += adv; }
        views.push_back(v);
    }
    std::fclose(f);
    return !views.empty();
}

bool Application::ParseArgs(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        const char* n = (i + 1 < argc) ? argv[i + 1] : nullptr;
        if (!std::strcmp(a, "--shot") && n) { shotPath = n; i++; }
        else if (!std::strcmp(a, "--frames") && n) { shotFrames = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--autoq-test")) autoqTest = true;
        else if (!std::strcmp(a, "--size") && n) { std::sscanf(n, "%dx%d", &state.windowWidth, &state.windowHeight); i++; }
        else if (!std::strcmp(a, "--pos") && n) { shotCam = parse3(n, shotPos); i++; }
        else if (!std::strcmp(a, "--look") && n) { parse3(n, shotTarget); shotCam = true; i++; }
        else if (!std::strcmp(a, "--set") && n) { if (!std::strncmp(n, "panel=", 6)) panelArg = true; ApplySet(n); i++; }
        else if (!std::strcmp(a, "--binary")) { state.binary = true; }
        else if (!std::strcmp(a, "--tess")) { state.tessForce = true; }
        else if (!std::strcmp(a, "--seq") && n) { seqDir = n; i++; }
        else if (!std::strcmp(a, "--warm") && n) { seqWarm = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gallery") && n) { galleryDir = n; i++; }
        else if (!std::strcmp(a, "--views") && n) { if (!LoadViews(n)) std::cerr << "bad views " << n << "\n"; i++; }
        else if (!std::strcmp(a, "--quiet") && n) { quietMs = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--hold") && n) { viewHold = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gn") && n) { galleryN = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gseed") && n) { gallerySeed = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--campath") && n) { if (!LoadCamPath(n)) std::cerr << "bad campath " << n << "\n"; i++; }
        else { std::cerr << "unknown arg: " << a << "\n"; }
    }
    if (!galleryDir.empty()) { shotPath = galleryDir + "/last.png"; shotFrames = 1 << 30; }
    if (!views.empty()) { shotPath = views.back().out; shotFrames = 1 << 30; }
    if (!seqDir.empty()) {
        // --frames для последовательности - сколько кадров записать (без разгона)
        if (shotPath.empty()) shotPath = seqDir + "/last.jpg";
        shotFrames += seqWarm;
    }
    return true;
}

bool Application::LoadCamPath(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        CamKey k{}; k.fov = 0;
        int got = std::sscanf(line, "%f %f %f %f %f %f %f %f %f", &k.t, &k.p[0], &k.p[1], &k.p[2],
                              &k.l[0], &k.l[1], &k.l[2], &k.roll, &k.fov);
        if (got >= 7) { if (got < 8) k.roll = 0; camKeys.push_back(k); }
    }
    std::fclose(f);
    return camKeys.size() >= 1;
}

void Application::ApplyCamPath(float t) {
    // Катмулл-Ром по ключам: и позиция, и точка взгляда
    const int n = (int)camKeys.size();
    int i = 0;
    while (i + 1 < n && camKeys[i + 1].t <= t) i++;
    const CamKey& k1 = camKeys[i];
    const CamKey& k2 = camKeys[(std::min)(i + 1, n - 1)];
    const CamKey& k0 = camKeys[(std::max)(i - 1, 0)];
    const CamKey& k3 = camKeys[(std::min)(i + 2, n - 1)];
    float u = (k2.t > k1.t) ? std::fmin(std::fmax((t - k1.t) / (k2.t - k1.t), 0.0f), 1.0f) : 0.0f;
    auto cr = [u](float a, float b, float c, float d) {
        return 0.5f * (2.0f * b + (-a + c) * u + (2.0f * a - 5.0f * b + 4.0f * c - d) * u * u + (-a + 3.0f * b - 3.0f * c + d) * u * u * u);
    };
    float p[3], l[3];
    for (int j = 0; j < 3; j++) {
        p[j] = cr(k0.p[j], k1.p[j], k2.p[j], k3.p[j]);
        l[j] = cr(k0.l[j], k1.l[j], k2.l[j], k3.l[j]);
    }
    float s = u * u * (3.0f - 2.0f * u);
    float roll = k1.roll + (k2.roll - k1.roll) * s;
    if (k1.fov > 0 && k2.fov > 0) state.fovDeg = k1.fov + (k2.fov - k1.fov) * s;
    PlaceCamera(p, l, roll * 0.01745329f);
}

// Камера-оператор для разрыва звезды: до разрыва держит в кадре звезду и дыру,
// после - плавно подъезжает к дыре, где газ закручивается. Направление взгляда
// выбирается один раз на запуск: сбоку от орбиты и сверху.
void Application::UpdateTdeCamera(float dt) {
    const tde::Sim& g = tde::G();
    if (!state.tdeOn || !state.tdeFollow || !g.active) { tdeCamInit = false; return; }
    float sx = (float)g.sx[0], sy = (float)g.sx[1], sz = (float)g.sx[2];
    float sr = std::sqrt(sx * sx + sy * sy + sz * sz) + 1e-3f;
    if (!tdeCamInit) {
        float h = std::sqrt(sx * sx + sz * sz) + 1e-3f;
        float dx = sx / h, dz = sz / h;
        float d[3] = {-dz - 0.25f * dx, 0.5f, dx - 0.25f * dz};
        float l = std::sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
        for (int i = 0; i < 3; i++) tdeCamDir[i] = d[i] / l;
    }
    float tgt[3], D;
    float B = state.bhSize;
    if (!g.disrupted) {
        for (int i = 0; i < 3; i++) tgt[i] = 0.42f * (float)g.sx[i];
        D = std::fmax(0.8f * sr + 22.0f * B, 42.0f * B);
    } else {
        float age = (float)(g.t - g.tDis);
        float k = std::fmin(1.0f, age / 500.0f); k = k * k * (3 - 2 * k);
        for (int i = 0; i < 3; i++) tgt[i] = (1.0f - k) * 0.3f * (float)g.sx[i];
        D = (1.0f - k) * 40.0f * B + k * 48.0f * B;
    }
    float pos[3];
    for (int i = 0; i < 3; i++) pos[i] = tgt[i] + tdeCamDir[i] * D;
    float a = tdeCamInit ? std::fmin(1.0f, 1.6f * dt) : 1.0f;
    for (int i = 0; i < 3; i++) { tdeCamP[i] += (pos[i] - tdeCamP[i]) * a; tdeCamT[i] += (tgt[i] - tdeCamT[i]) * a; }
    tdeCamInit = true;
    PlaceCamera(tdeCamP, tdeCamT); releaseFrames = 2;
}

void Application::PlaceCamera(const float pos[3], const float target[3], float roll) {
    float f[3] = {target[0] - pos[0], target[1] - pos[1], target[2] - pos[2]};
    float fl = std::sqrt(f[0]*f[0] + f[1]*f[1] + f[2]*f[2]);
    if (fl < 1e-6f) { f[0] = 0; f[1] = 0; f[2] = -1; fl = 1; }
    for (float& x : f) x /= fl;
    // right = fwd x worldUp, up = right x fwd
    float r[3] = {-f[2], 0.0f, f[0]};
    float rl = std::sqrt(r[0]*r[0] + r[2]*r[2]);
    if (rl < 1e-5f) { r[0] = 1; r[2] = 0; rl = 1; }
    r[0] /= rl; r[2] /= rl;
    float u[3] = {r[1]*f[2] - r[2]*f[1], r[2]*f[0] - r[0]*f[2], r[0]*f[1] - r[1]*f[0]};
    if (roll != 0.0f) {
        // поворот кадра вокруг направления взгляда
        float c = std::cos(roll), s = std::sin(roll), r2[3], u2[3];
        for (int i = 0; i < 3; i++) { r2[i] = c * r[i] + s * u[i]; u2[i] = c * u[i] - s * r[i]; }
        for (int i = 0; i < 3; i++) { r[i] = r2[i]; u[i] = u2[i]; }
    }
    for (int i = 0; i < 3; i++) {
        state.overridePos[i] = pos[i];
        state.overrideFwd[i] = f[i];
        state.overrideRight[i] = r[i];
        state.overrideUp[i] = u[i];
    }
    state.forceCamPos = true;
}

// Сколько до ближайшего объекта неба или до сцены в начале координат; внутри объекта - доля его размера.
static float NearestSky(const SimulationState& st) {
    const float* c = st.camPos;
    float best = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) - 400.0f;
    if (best < 0.0f) return 0.0f;
    for (int i = 0; i < skyobj::kVolN + skyobj::kRandNebN; i++) {
        skyobj::V3 p; float R;
        if (i < skyobj::kVolN) { skyobj::VolPlace v = skyobj::Place(skyobj::kVols[i], st.skySeed); p = v.c; R = v.R; }
        else { skyobj::RandNeb v = skyobj::CatalogObj(i - skyobj::kVolN, st.skySeed); p = v.c; R = v.R; }
        const skyobj::V3 d = p - skyobj::V3{c[0], c[1], c[2]};
        best = std::fmin(best, std::fmax(std::sqrt(skyobj::Dot(d, d)) - 0.6f * R, 0.35f * R));
    }
    return best;
}

// Перелёт: у концов пути медленно, в пустоте скорость растёт вместе с расстоянием до обоих
// концов. Камера сначала поворачивается к цели, потом летит по пологой дуге.
void Application::StepSkyFlight(float dt) {
    if (state.flyT < 0.0f) return;
    state.flyT = state.flyHold >= 0.0f ? state.flyHold : std::fmin(state.flyT + dt / 9.0f, 1.0f);
    const float s = state.flyT;
    auto ease = [](float a, float b, float x) { x = std::fmin(std::fmax((x - a) / (b - a), 0.0f), 1.0f); return x * x * (3.0f - 2.0f * x); };
    const skyobj::V3 p0{flyP0[0], flyP0[1], flyP0[2]}, p1{flyP1[0], flyP1[1], flyP1[2]}, c{flyC[0], flyC[1], flyC[2]};
    const skyobj::V3 way = p1 - p0;
    const float L = std::fmax(std::sqrt(skyobj::Dot(way, way)), 1e-3f);
    auto w = [&](float x) { return std::asinh(x / flyA) + std::asinh(L / flyB) - std::asinh((L - x) / flyB); };
    const float goal = ease(0.10f, 1.0f, s) * w(L);
    float lo = 0.0f, hi = L;
    for (int i = 0; i < 40; i++) { float m = 0.5f * (lo + hi); (w(m) < goal ? lo : hi) = m; }
    const float u = s >= 1.0f ? 1.0f : lo / L;
    skyobj::V3 side = skyobj::Norm(skyobj::Cross(way, std::fabs(way.y) < 0.9f * L ? skyobj::V3{0, 1, 0} : skyobj::V3{1, 0, 0}));
    const skyobj::V3 p = p0 + way * u + side * (0.24f * L * u * (1.0f - u));
    // поворот по кратчайшей дуге; если цель ровно за спиной - через бок
    const skyobj::V3 f0 = skyobj::Norm({flyF0[0], flyF0[1], flyF0[2]}), f1 = skyobj::Norm(c - p);
    const float cs = std::fmin(std::fmax(skyobj::Dot(f0, f1), -1.0f), 1.0f), an = std::acos(cs), q = ease(0.0f, 0.30f, s);
    skyobj::V3 ort = f1 - f0 * cs;
    if (skyobj::Dot(ort, ort) < 1e-6f) ort = skyobj::Cross(f0, skyobj::V3{0.1f, 1.0f, 0.0f});
    const skyobj::V3 f = f0 * std::cos(an * q) + skyobj::Norm(ort) * std::sin(an * q);
    const float r = std::fmax(1.0f, 0.01f * std::sqrt(skyobj::Dot(p, p)));      // цель не ближе, чем позволяет точность float
    float pos[3] = {p.x, p.y, p.z}, tgt[3] = {p.x + f.x * r, p.y + f.y * r, p.z + f.z * r};
    PlaceCamera(pos, tgt); releaseFrames = 3;
    state.fovDeg = flyFov0 + (60.0f - flyFov0) * ease(0.0f, 0.4f, s);
    state.skyFade = ease(0.25f, 0.45f, s) * (1.0f - ease(0.60f, 0.85f, s));
    if (s > 0.52f) state.skyPlace = flyPlace;
    if (s >= 1.0f) { state.flyT = -1.0f; state.skyFade = 0.0f; }
}

void Application::UpdateFlight(float dt) {
    // запросы из панели / клавиши (позиция камеры с GPU появляется через пару кадров)
    if (state.ffRequest != 0 && frame < 8) return;
    if (state.ffRequest != 0 && !shotPath.empty()) state.forceCamPos = false;   // в тесте отпускаем стартовую камеру
    if (state.ffRequest == 1) { freefall::Start(state, state.camFwd, state.ffSpeed); state.freeFall = true; }
    if (state.ffRequest == 2) { if (freefall::StartOrbit(state)) state.freeFall = true; }
    if (state.ffRequest == -1) { state.ff.active = false; state.freeFall = false; state.forcePosOnly = false; }
    state.ffRequest = 0;
    state.uniSignRequest = 0.0f;

    float thrust[3] = {0, 0, 0};
    if (state.ff.active && window) {
        // двигатель: WASD/RF толкают вдоль взгляда камеры
        float f[3] = {state.camFwd[0], state.camFwd[1], state.camFwd[2]};
        float r[3] = {-f[2], 0.0f, f[0]};
        float rl = std::sqrt(r[0]*r[0] + r[2]*r[2]) + 1e-6f; r[0] /= rl; r[2] /= rl;
        float u[3] = {r[1]*f[2] - r[2]*f[1], r[2]*f[0] - r[0]*f[2], r[0]*f[1] - r[1]*f[0]};
        auto key = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS && !ImGui::GetIO().WantCaptureKeyboard; };
        float a = state.ffThrust;
        for (int i = 0; i < 3; i++) {
            if (key(GLFW_KEY_W)) thrust[i] += a * f[i];
            if (key(GLFW_KEY_S)) thrust[i] -= a * f[i];
            if (key(GLFW_KEY_D)) thrust[i] += a * r[i];
            if (key(GLFW_KEY_A)) thrust[i] -= a * r[i];
            if (key(GLFW_KEY_R)) thrust[i] += a * u[i];
            if (key(GLFW_KEY_F)) thrust[i] -= a * u[i];
        }
    }
    if (state.ff.active) {
        freefall::Step(state, dt, state.ffTimeScale, thrust);
        for (int i = 0; i < 3; i++) state.overridePos[i] = state.camPos[i];
        state.forcePosOnly = true;
    }

    // часы: своё время и время далёкого наблюдателя, в секундах при массе massSun
    freefall::Readout ro = freefall::Read(state);
    double tUnit = 9.85e-6 * state.massSun;            // Rs/c главной дыры при bhSize = 1
    double dTau = (double)dt * state.ffTimeScale;
    if (state.tessBlend < 0.5f) {
        state.clockTau += dTau * tUnit;
        state.clockFar += dTau * (ro.dtdtau > 0.0 ? ro.dtdtau : 0.0) * tUnit;
    }
    state.readR = (float)ro.r; state.readDtdtau = (float)ro.dtdtau; state.readCanHover = ro.canHover;
    // прилив на тело длиной 2 м, в g
    double L = 2953.0 * state.massSun / 1.0;            // единица длины в метрах
    state.readTidalG = (float)(ro.tidal / (tUnit * tUnit) * L * (2.0 / L) / 9.81);

    // как камера видит мир: со своей скоростью, падающая с нуля или неподвижная
    if (state.ff.active) {
        freefall::Holes hs = freefall::MakeHoles(state);
        double dx[4], dp[3]; freefall::Deriv(hs, state.ff.x, state.ff.p, dx, dp);
        for (int i = 0; i < 3; i++) state.camVel[i] = (float)(dx[i] / dx[3]);
        state.obsMode = 2;
    } else {
        state.obsMode = ro.canHover ? 0 : 1;   // в эргосфере и под горизонтом висеть нельзя
    }
}

void Application::UpdateTesseract(float dt) {
    // по физике за сингулярность не проваливаемся: дальше только то, что считает ОТО
    if (state.interiorMode == 2 && state.tessRequest > 0) state.tessRequest = 0;
    if (state.tessRequest > 0 && state.tessBlend < 0.5f) { tessDir = 1.0f; tessTeleported = false; }
    if (state.tessRequest < 0) { tessDir = -1.0f; state.tessForce = false; }
    state.tessRequest = 0;
    if (state.tessForce) { state.tessBlend = 1.0f; tessDir = 0.0f; }

    // Падение начинается, когда камера ушла под внешний горизонт глубже чем на 15%.
    float m = 0.5f * state.bhSize;
    float a = state.spin * m, q = state.q * m;
    float disc = m * m - a * a - q * q;
    float rPlus = disc > 0.0f ? m + std::sqrt(disc) : m;
    // в двойной камера считается от каждой дыры: под горизонт можно нырнуть в любую
    binary::Derived bd = binary::Compute(state);
    float c1[3], c2[3];
    for (int i = 0; i < 3; i++) {
        c1[i] = state.camPos[i] - (state.binary ? bd.r1[i] : 0.0f);
        c2[i] = state.camPos[i] - bd.r2[i];
    }
    float r = std::sqrt(c1[0]*c1[0] + c1[1]*c1[1] + c1[2]*c1[2]);
    float rTo2 = std::sqrt(c2[0]*c2[0] + c2[1]*c2[1] + c2[2]*c2[2]);
    bool under2 = state.binary && rTo2 < 0.85f * binary::Horizon(bd.m2, state.bh2Spin);
    (void)rPlus; (void)under2;
    // Тессеракт начинается только там, где кончается ОТО: в самой сингулярности.
    // При падении по геодезической это кольцо, при полёте на WASD - близость к нему.
    float aRing = state.spin * m;
    float rho = std::sqrt(c1[0]*c1[0] + c1[2]*c1[2]);
    float dRing = std::sqrt(c1[1]*c1[1] + (rho - aRing)*(rho - aRing));
    bool atSingularity = state.ff.hitSingularity || (!state.ff.active && dRing < 0.03f * m && r < m);
    if (state.tessEnabled && state.interiorMode != 2 && tessDir == 0.0f && state.tessBlend < 0.01f && frame > 10 && atSingularity) {
        tessDir = 1.0f; tessTeleported = false;
        state.ff.active = false; state.ff.hitSingularity = false; state.freeFall = false; state.forcePosOnly = false;
    }

    const float fallTime = 2.6f;   // сколько длится провал
    if (tessDir != 0.0f) {
        state.tessBlend += tessDir * dt / fallTime;
        if (state.tessBlend >= 1.0f) { state.tessBlend = 1.0f; tessDir = 0.0f; }
        if (state.tessBlend <= 0.0f) { state.tessBlend = 0.0f; tessDir = 0.0f; }
    }
    // На входе: когда картинка снаружи уже не видна, переносим камеру в начало решётки.
    if (state.tessBlend >= 1.0f && !tessTeleported && !state.playCinematic && !shotCam) {
        if (state.interiorMode == 1) {   // фрактал: в центральной полости губки (она пустая при любом числе измерений)
            float p[3] = {0.12f, 0.18f, 0.6f}, t[3] = {1.2f, -0.2f, -0.4f};
            PlaceCamera(p, t);
        } else {
            float p[3] = {0.31f, 0.17f, 0.23f}, t[3] = {0.31f, 0.17f, -1.0f};
            PlaceCamera(p, t);
        }
        tessTeleported = true; releaseFrames = 2;
    }
    // На выходе: возвращаем камеру наружу, лицом к дыре.
    if (tessDir < 0.0f && tessTeleported) {
        float p[3] = {-2.0f, 2.5f, 24.0f}, t[3] = {0.0f, 0.0f, 0.0f};
        PlaceCamera(p, t);
        state.uniSignRequest = state.exitOtherUniverse ? -1.0f : 1.0f;
        tessTeleported = false; releaseFrames = 2;
    }
    if (state.quasarViewRequest) {
        state.quasarViewRequest = false;
        float R = state.outerRadiusRs;
        float p[3] = {-0.15f * R, 0.55f * R, 1.45f * R}, tg[3] = {0.0f, 0.0f, 0.0f};
        if (state.diskMode == 0) { p[0] = -2.0f; p[1] = 2.5f; p[2] = 24.0f; }
        PlaceCamera(p, tg);
        releaseFrames = 2;
    }
    if (releaseFrames > 0 && --releaseFrames == 0 && !state.playCinematic && (shotPath.empty() || holdKeyFrom > 0)) state.forceCamPos = false;

    if (state.tessBlend > 0.0f) state.tessTime += dt;
    tess::ComputeFrame(state);
}

bool Application::Init(int argc, char** argv) {
    ParseArgs(argc, argv);
    // --fftest x,y,z: посчитать падение без окна и напечатать траекторию
    for (int i = 1; i + 1 < argc; i++) {
        if (std::strcmp(argv[i], "--fftest") != 0) continue;
        float p[3]; if (!parse3(argv[i + 1], p)) return false;
        for (int k = 0; k < 3; k++) state.camPos[k] = p[k];
        float fwd[3] = {0, 0, -1};
        freefall::Start(state, fwd, state.ffSpeed);
        float zero[3] = {0, 0, 0};
        for (int step = 0; step < 4000 && state.ff.active && !state.ff.hitSingularity; step++) {
            freefall::Step(state, 0.01f, 1.0f, zero);
            if (step % 20 == 0) {
                freefall::Readout ro = freefall::Read(state);
                freefall::Holes hs = freefall::MakeHoles(state);
                std::fprintf(stderr, "tau %.2f x %.4f %.4f %.4f r %.4f dtdtau %.3f H %.5f uni %d\n", state.ff.tau,
                             state.ff.x[0], state.ff.x[1], state.ff.x[2], ro.r, ro.dtdtau,
                             freefall::Hamiltonian(hs, state.ff.x, state.ff.p), state.ff.universe);
            }
        }
        std::fprintf(stderr, "end sing %d\n", (int)state.ff.hitSingularity);
        exitCode = 0;
        return false;
    }
    if (!shotPath.empty() && !panelArg) state.showSettings = false;
    if (!shotPath.empty()) state.bakeAll = true;
    if (!glfwInit()) return false;
    if (!shotPath.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window = glfwCreateWindow(state.windowWidth, state.windowHeight, "BHEngine", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(window);
    glfwSetWindowUserPointer(window, this);
    glfwSetKeyCallback(window, keyCallbackStatic);
    glfwSwapInterval(0); // VSync off

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        return false;
    }
    renderer.Init();
    if (!seqDir.empty()) renderer.SetOffscreen(state.windowWidth, state.windowHeight);
    ui.Init(window);
    if (shotPath.empty()) {
        if (!audio.LoadDrone("assets/sound/abyss_drone.wav")) audio.LoadDrone("../assets/sound/abyss_drone.wav");
        audio.Start();
    }
    time = startTime;
    if (shotCam) PlaceCamera(shotPos, shotTarget);
    return true;
}

void Application::UpdateInput() {
    double mx, my; 
    glfwGetCursorPos(window, &mx, &my);
    my = state.windowHeight - my;
    
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS && !ImGui::GetIO().WantCaptureMouse) {
        if (state.mouse.z <= 0.0f) { state.mouse.z = mx; state.mouse.w = my; }
        state.mouse.x = mx; state.mouse.y = my;
    } else {
        state.mouse.z = -1.0f; state.mouse.w = -1.0f;
    }
}

void Application::Run() {
    double lastTime = glfwGetTime();
    
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        float dt = (float)(currentTime - lastTime);
        lastTime = currentTime;
        
        if (!shotPath.empty()) dt = 1.0f / 30.0f;   // одинаковый результат при каждом запуске
        float actualRenderScale = state.renderScale;
        if (state.recording && state.offlineRender) {
            dt = 1.0f / 30.0f; // при записи шаг ровный, без рывков
            actualRenderScale = 1.0f; // Force 100% scale
        }
        
        time += dt;

        if (shotPath.empty()) glfwGetFramebufferSize(window, &state.windowWidth, &state.windowHeight);
        binary::UpdateGw(state, dt);
        if (state.gwSound && (state.gwAmp > 0.0f) && state.tessBlend < 0.5f) {
            // слышимая частота: частота волны (omega / 2pi в единицах времени) * множитель
            float f = state.gwOmega / 6.2831853f * state.gwPitch;
            float m = 0.5f * state.bhSize * (state.binary ? 1.0f + state.bh2Mass : 1.0f);
            float loud = std::fmin(state.gwAmp / (0.25f * m) * 2.5f, 1.0f);   // 1 - около слияния
            audio.Set(std::fmin(std::fmax(f, 20.0f), 4000.0f), state.gwVolume * loud);
        } else audio.Set(40.0f, 0.0f);
        {
            // Гул - внешний мир, каким ты его слышишь. Высота тона = во сколько раз
            // приходящий снаружи свет смещён для тебя:
            //  - на месте: dt/dτ (синее смещение для неподвижного у дыры);
            //  - в свободном падении: 1/(1 + sqrt(2M/r)) - свет, догоняющий сзади при
            //    радиальном падении с покоя на бесконечности; у горизонта ровно 1/2.
            float m = 0.5f * state.bhSize, r = std::fmax(std::fabs(state.readR), 1e-4f);
            float g;
            if (state.tessBlend > 0.5f) g = 0.5f;                  // за сингулярностью время стоит
            else if (state.ff.active || !state.readCanHover) g = 1.0f / (1.0f + std::sqrt(2.0f * m / r));
            else g = state.readDtdtau > 0.0f ? state.readDtdtau : 1.0f;
            g = std::fmin(std::fmax(g, 0.2f), 4.0f);
            state.droneShift = g;
            float closeK = std::exp(-r / (15.0f * m));               // у дыры громче
            const float base = 2.0f;                               // запись очень низкая - на октаву выше
            audio.SetDrone(base * g, state.droneSound ? state.droneVolume * (0.35f + 0.65f * closeK) : 0.0f);
        }
        if (!views.empty() && viewT <= 0) {
            if (viewIdx + 1 >= (int)views.size()) viewT = -2;
            else {
                const View& v = views[++viewIdx];
                for (const std::string& kv : v.sets) ApplySet(kv.c_str());
                if (v.fov > 0.0f) state.fovDeg = v.fov;
                PlaceCamera(v.p, v.l);
                viewT = viewHold;
            }
        }
        if (!galleryDir.empty() && galT <= 0) {
            // следующая планета; кончились - следующая система
            while (galPlanet >= (int)galList.size() && galSys < galleryN) {
                state.addSeed = gallerySeed + galSys++;
                bodies::Preset(state, 7);
                galList.clear();
                for (int i = 0; i < (int)state.bodies.size(); i++)
                    if (state.bodies[i].type == bodies::Planet) galList.push_back(i);
                galPlanet = 0;
            }
            if (galPlanet < (int)galList.size()) { state.bodyViewRequest = galList[galPlanet]; galT = 12; }
            else galT = -2;   // всё снято
        }
        const bool fly = state.flyRequest >= 0 && frame > 4;
        if (fly) { state.teleportRequest = state.flyRequest; state.flyRequest = -1; }
        else if (state.teleportRequest >= 0) state.flyT = -1.0f, state.skyFade = 0.0f;
        if (state.teleportRequest >= 0) {
            // объект на бесконечности: камеру ставим на том же расстоянии от дыры, но со
            // стороны объекта - дыра остаётся за спиной, и смотрим прямо на него
            float R = 0.01f;
            int cat = state.teleportRequest - skyobj::kCount;         // объект каталога этого неба
            if (cat >= skyobj::kRandNebN) { cat = -1; state.teleportRequest = 0; }
            if (cat >= 0) state.skyVolumes = true;
            skyobj::V3 d = cat >= 0 ? skyobj::Norm(skyobj::CatalogObj(cat, state.skySeed).c) : skyobj::Dir(state.teleportRequest, state.skySeed, R);
            int vi = cat >= 0 ? 0 : (state.skyVolumes ? skyobj::VolOf(state.teleportRequest) : -1);
            const bool clus = cat < 0 && state.teleportRequest == 1 && state.skyVolumes;   // скопление галактик
            if (clus) vi = 0;
            if (vi >= 0) {
                // объект стоит в пространстве: подлетаем к нему со стороны дыры
                skyobj::VolPlace vp = skyobj::Place(skyobj::kVols[vi], state.skySeed);
                if (cat >= 0) { skyobj::RandNeb rn = skyobj::CatalogObj(cat, state.skySeed); vp = {rn.c, rn.R, rn.axis}; }
                if (clus) { const skyobj::ClusterPlace cl = skyobj::Cluster(state.skySeed); vp = {cl.c, cl.R, d}; }
                // галактику видно целиком, туманность - крупно
                int ty = cat >= 0 ? skyobj::CatalogObj(cat, state.skySeed).type : clus ? (int)skyobj::VT_PHOTO : skyobj::kVols[vi].type;
                float k = (ty == skyobj::VT_SPIRAL || ty == skyobj::VT_ELLIPT || ty == skyobj::VT_QSO) ? 2.0f : 2.4f;
                if (ty == skyobj::VT_PHOTO) k = 2.1f;    // облако целиком в кадре
                if (ty == skyobj::VT_ELLIPT) k = 1.35f;
                if (clus) k = 1.7f;
                k *= state.teleportNear;
                // orbit: обойти объект на угол вокруг вертикали (для снимков сбоку)
                skyobj::V3 o = d * (-vp.R * k);
                float oa = state.teleportOrbit * 0.017453293f, co = std::cos(oa), so = std::sin(oa);
                o = skyobj::V3{o.x * co + o.z * so, o.y, -o.x * so + o.z * co};
                if (ty == skyobj::VT_SPIRAL && state.teleportOrbit != 0.0f) {
                    // у спирали угол - от вида плашмя (0) до вида ребром (90)
                    skyobj::V3 u = skyobj::Norm(skyobj::Cross(vp.axis, skyobj::V3{0.3f, 0.9f, 0.2f}));
                    o = (vp.axis * co + u * so) * (vp.R * k);
                }
                float pos[3] = {vp.c.x + o.x, vp.c.y + o.y, vp.c.z + o.z};
                float tgt[3] = {vp.c.x, vp.c.y, vp.c.z};
                if (fly) {
                    // старт: шаг у концов пути - по расстоянию до ближайшего объекта и размеру цели
                    for (int j = 0; j < 3; j++) { flyP0[j] = state.camPos[j]; flyF0[j] = state.camFwd[j]; flyP1[j] = pos[j]; flyC[j] = tgt[j]; }
                    flyA = std::fmax(0.3f * NearestSky(state), 20.0f); flyB = 0.6f * vp.R * k; flyFov0 = state.fovDeg;
                    state.flyT = 0.0f; flyPlace = state.teleportRequest + 1;
                    if (state.freeFall) state.ffRequest = -1;
                } else {
                    PlaceCamera(pos, tgt); releaseFrames = frame < 5 ? 8 - frame : 3;   // первые кадры камеру сбрасывает шейдер
                    state.fovDeg = 60.0f;
                    state.skyPlace = state.teleportRequest + 1;
                }
                state.skyMode = 0;
                state.teleportRequest = -1;
            }
        }
        if (state.teleportRequest >= 0) {
            float R = 0.01f;
            skyobj::V3 d = skyobj::Dir(state.teleportRequest, state.skySeed, R);
            float r = std::sqrt(state.camPos[0] * state.camPos[0] + state.camPos[1] * state.camPos[1] + state.camPos[2] * state.camPos[2]);
            if (!(r > 60.0f)) r = 400.0f;
            float pos[3] = {d.x * r, d.y * r, d.z * r};
            float tgt[3] = {pos[0] + d.x * 1000.0f, pos[1] + d.y * 1000.0f, pos[2] + d.z * 1000.0f};
            PlaceCamera(pos, tgt); releaseFrames = frame < 5 ? 8 - frame : 3;   // первые кадры камеру сбрасывает шейдер
            // угол по горизонтали: объект занимает около 70% высоты кадра
            state.fovDeg = std::fmax(0.2f, 2.0f * R * 57.29578f * 1.45f * 1.7f);
            state.skyMode = 0;
            state.teleportRequest = -1;
        }
        if (state.bodyPresetRequest >= 0) {
            bodies::Preset(state, state.bodyPresetRequest);
            // кольца J1407b - сразу к планете, остальное - вся сцена
            if (!shotCam) state.bodyViewRequest = state.bodyPresetRequest == 8 ? 1 : 100;
            state.bodyPresetRequest = -1;
        }
        if (!state.bhOn) { state.binary = false; state.starOn = false; state.tdeOn = false; }
        if (state.bodyAddRequest >= 0 && (int)state.bodies.size() < bodies::kMax) {
            // как в gravity_sim: новое тело - перед камерой, на круговой орбите
            Body b = bodies::Make(state.bodyAddRequest);
            if (b.type == bodies::Hole && state.realUnits) { b.mass = (float)(10.0 * bodies::kMsun); b.radius = 2.0f * b.mass; }
            float d = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.5f * b.beamLen : 9.0f * b.radius;
            d = std::fmax(d, 12.0f);
            for (int i = 0; i < 3; i++) b.pos[i] = state.camPos[i] + d * state.camFwd[i];
            state.bodies.push_back(b);
            Body& nb = state.bodies.back();
            bodies::CircularVelocity(state, nb.pos, (int)state.bodies.size() - 1, nb.vel);
            state.bodySel = (int)state.bodies.size() - 1;
        }
        state.bodyAddRequest = -1;
        if (state.bodyAddByMass && (int)state.bodies.size() < bodies::kMax) {
            // тело по одной массе: вокруг выбранного тела на заданном расстоянии или перед камерой
            static const double unit[3] = {1.0, 317.83, 332946.0};
            double me = state.addMass * unit[state.addMassUnit < 0 || state.addMassUnit > 2 ? 0 : state.addMassUnit];
            double p[3];
            int par = state.bodySel;
            if (state.addAroundSel && par >= 0 && par < (int)state.bodies.size()) {
                const Body& pb = state.bodies[par];
                double dist = state.realUnits ? state.addDist * bodies::kAU : state.addDist;
                dist = std::fmax(dist, 3.0 * pb.radius);
                // в плоскости xz, со стороны камеры и чуть вбок - чтобы сразу было видно
                double cx = state.camPos[0] - pb.pos[0], cz = state.camPos[2] - pb.pos[2];
                double a = std::atan2(cz, cx) + 0.6;
                p[0] = pb.pos[0] + dist * std::cos(a); p[1] = pb.pos[1]; p[2] = pb.pos[2] + dist * std::sin(a);
            } else {
                double R = bodies::PlanetRadiusRe(std::fmin(me, 4000.0)) * bodies::kRearth;
                double dd = std::fmax(25.0 * R, 12.0);
                for (int i = 0; i < 3; i++) p[i] = state.camPos[i] + dd * state.camFwd[i];
            }
            uint32_t seed = (uint32_t)state.addSeed * 2246822519u + (uint32_t)state.bodies.size() * 374761393u;
            Body b = bodies::MakeByMass(me, seed, bodies::Teq(state, p, -1));
            for (int i = 0; i < 3; i++) b.pos[i] = p[i];
            state.bodies.push_back(b);
            Body& nb = state.bodies.back();
            bodies::CircularVelocity(state, nb.pos, (int)state.bodies.size() - 1, nb.vel);
            state.bodySel = (int)state.bodies.size() - 1;
            state.addSeed++;
        }
        state.bodyAddByMass = false;
        if (bodies::Step(state, dt) > 0) std::cerr << "body fell into the hole at frame " << frame << "\n";
        gw::Update(state, state.bodiesPause ? 0.0 : dt * bodies::TimeScale(state));
        if (state.sceneViewRequest) {
            int q = state.sceneViewRequest, n = (int)state.bodies.size();
            state.sceneViewRequest = 0;
            auto ringed = [&](int i) { return i >= 0 && i < n && bodies::HasRings(state.bodies[i]); };
            int vi = ringed(ringBody) ? ringBody : (ringed(state.bodySel) ? state.bodySel : -1);
            for (int i = 0; i < n && vi < 0; i++) if (ringed(i)) vi = i;
            ringBody = -1;
            if (q == 1 && vi >= 0) {
                // над самой плоскостью кольца, взгляд вдоль него
                const Body& b = state.bodies[vi];
                { const double o[3] = {b.pos[0], b.pos[1], b.pos[2]}; if (!state.bhOn) bodies::Rebase(state, o); }
                float sp[3], mg[3], mx[4];
                bodies::Axes(b, sp, mg); bodies::Meridian(b, sp, mx);
                float e2[3] = {sp[1] * mx[2] - sp[2] * mx[1], sp[2] * mx[0] - sp[0] * mx[2], sp[0] * mx[1] - sp[1] * mx[0]};
                float rm = b.ring[1] > 0.0f ? 0.5f * (b.ring[0] + b.ring[1]) : 1.75f, p[3], tg[3];
                // сторона кольца, на которую светит звезда
                double E; int li = bodies::MainLight(state, b.pos, vi, E);
                float up = 1.0f;
                if (li >= 0) { double d = 0; for (int k = 0; k < 3; k++) d += (state.bodies[li].pos[k] - b.pos[k]) * sp[k]; if (d < 0) up = -1.0f; }
                for (int k = 0; k < 3; k++) {
                    p[k] = (float)b.pos[k] + b.radius * (rm * mx[k] + up * 0.0011f * sp[k]);
                    tg[k] = p[k] + b.radius * (e2[k] - 0.35f * mx[k] - up * 0.10f * sp[k]);
                }
                state.followBody = vi;
                PlaceCamera(p, tg); releaseFrames = 3;
            } else if (q == 2 && n > 0) {
                float p[3], tg[3];
                const double* s0 = state.bodies[0].pos;
                double at[3] = {s0[0] + 2.7 * bodies::kAU, s0[1], s0[2]};
                if (!state.bhOn) bodies::Rebase(state, at);
                p[0] = p[1] = p[2] = 0.0f;
                tg[0] = p[0] + 0.3f; tg[1] = p[1] + 0.05f; tg[2] = p[2] + 1.0f;
                state.followBody = -1;
                PlaceCamera(p, tg); releaseFrames = 3;
            }
        }
        if (state.bodyViewRequest >= 0) {
            int vi = state.bodyViewRequest;
            state.bodyViewRequest = -1;
            float c[3] = {0, 0, 0}, D = 30.0f;
            if (vi < (int)state.bodies.size()) {
                const Body& b = state.bodies[vi];
                if (state.realUnits) { const double o[3] = {b.pos[0], b.pos[1], b.pos[2]}; if (!state.bhOn) bodies::Rebase(state, o); }
                for (int i = 0; i < 3; i++) c[i] = (float)b.pos[i];
                if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) D = std::fmax(1.15f * b.beamLen, 14.0f);
                else if (b.type == bodies::Planet) D = (bodies::HasRings(b) ? std::fmax(7.0f, 2.4f * b.ring[1]) : 4.0f) * b.radius;
                else if (b.type == bodies::WhiteDwarf) D = 12.0f * b.radius;
                else D = 5.5f * b.radius;
                if (viewDist > 0.0f) D = viewDist * b.radius;
                if (!state.bhOn) state.followBody = vi;
                double E; int li = bodies::MainLight(state, b.pos, vi, E);
                if (lookAt >= 0 && lookAt < (int)state.bodies.size() && lookAt != vi) {
                    // встаём над точкой, откуда видно другое тело, и смотрим на него
                    const Body& T = state.bodies[lookAt];
                    double l[3] = {T.pos[0] - b.pos[0], T.pos[1] - b.pos[1], T.pos[2] - b.pos[2]};
                    double ll = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) + 1e-30;
                    float p[3], t[3];
                    for (int i = 0; i < 3; i++) { p[i] = c[i] + (float)(l[i] / ll) * D; t[i] = (float)T.pos[i]; }
                    // чуть выше направления на тело - горизонт спутника внизу кадра
                    t[1] += (float)(viewUp * ll);
                    PlaceCamera(p, t); releaseFrames = 3;
                    vi = -100;
                } else if (b.type == bodies::Planet && li >= 0 && (viewPhase >= 0.0f || state.realUnits)) {
                    // со стороны звезды, под углом фазы: 0 - полностью освещена, 90 - половина, 160 - серп
                    const Body& L = state.bodies[li];
                    double l[3] = {L.pos[0] - b.pos[0], L.pos[1] - b.pos[1], L.pos[2] - b.pos[2]};
                    double ll = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
                    for (double& x : l) x /= ll;
                    double ph = (viewPhase >= 0.0f ? viewPhase : 35.0f) * 0.017453292519943;
                    double up[3] = {0, 1, 0};
                    double ax[3] = {l[1] * up[2] - l[2] * up[1], l[2] * up[0] - l[0] * up[2], l[0] * up[1] - l[1] * up[0]};
                    double al = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]) + 1e-12;
                    double dir[3];
                    // соседние тела, разрезанные краем кадра, портят вид: берём ближайшую к заданной
                    // фазу, при которой каждый сосед либо целиком в кадре, либо целиком вне его
                    const double tx = std::tan(state.fovDeg * 0.5 * 0.017453292519943), ty = tx * state.windowHeight / (state.windowWidth > 0 ? state.windowWidth : 1);
                    auto cutBodies = [&](double q) {
                        double f[3], fl = 0.0;
                        for (int i = 0; i < 3; i++) { f[i] = l[i] * std::cos(q) + ax[i] / al * std::sin(q) + up[i] * viewUp; fl += f[i] * f[i]; }
                        for (double& x : f) x /= std::sqrt(fl);
                        double rt[3] = {f[2], 0.0, -f[0]}, rl = std::sqrt(rt[0] * rt[0] + rt[2] * rt[2]) + 1e-12;
                        for (double& x : rt) x /= rl;
                        const double u[3] = {f[1] * rt[2] - f[2] * rt[1], f[2] * rt[0] - f[0] * rt[2], f[0] * rt[1] - f[1] * rt[0]};
                        double bad = 0.0;
                        for (int k = 0; k < (int)state.bodies.size(); k++) {
                            if (k == vi) continue;
                            const Body& o = state.bodies[k];
                            double z = 0, x = 0, y = 0;
                            for (int i = 0; i < 3; i++) { double w = o.pos[i] - b.pos[i] - f[i] * D; z -= w * f[i]; x += w * rt[i]; y += w * u[i]; }
                            if (z <= 0.0) continue;
                            const double r = o.radius * (o.ring[1] > 1.0f ? o.ring[1] : 1.1) / z;
                            x = std::fabs(x / z); y = std::fabs(y / z);
                            if (r < 0.006 * tx) continue;                              // точка, резать нечего
                            if (x - r > tx || y - r > ty) continue;                    // вне кадра
                            if (x + r > tx || y + r > ty) bad += r / tx;               // разрезано краем
                            else if (std::sqrt(x * x + y * y) < r + b.radius / D) bad += 0.5 * r / tx;   // налезает на цель
                        }
                        return bad;
                    };
                    double best = cutBodies(ph), ph0 = ph;
                    for (int s = 2; s < 42 && best > 0.0; s++) {
                        double q = ph0 + (s & 1 ? -1.0 : 1.0) * (s / 2) * 2.5 * 0.017453292519943, e = cutBodies(q);
                        if (e < best - 1e-9) { best = e; ph = q; }
                    }
                    for (int i = 0; i < 3; i++) dir[i] = l[i] * std::cos(ph) + ax[i] / al * std::sin(ph) + up[i] * viewUp;
                    if (b.look == bodies::LUranus || b.look == bodies::LNeptune) {
                        // тонкие кольца смотрим не с ребра
                        float sp[3], mg[3]; bodies::Axes(b, sp, mg);
                        double o = dir[0] * sp[0] + dir[1] * sp[1] + dir[2] * sp[2], w = 0.55 - std::fabs(o);
                        if (w > 0) for (int i = 0; i < 3; i++) dir[i] += sp[i] * (o < 0 ? -w : w);
                    }
                    double dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                    float p[3];
                    for (int i = 0; i < 3; i++) p[i] = c[i] + (float)(dir[i] / dl) * D;
                    float tg[3] = {c[0], c[1], c[2]};
                    if (viewAim != 0.0f) {
                        double uy = dir[1] / dl, n[3] = {-dir[0] / dl * uy, 1.0 - uy * uy, -dir[2] / dl * uy};
                        double nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12;
                        for (int i = 0; i < 3; i++) tg[i] += (float)(n[i] / nl * viewAim * b.radius);
                    }
                    PlaceCamera(p, tg); releaseFrames = 3;
                    vi = -100;
                }
            } else if (!state.bodies.empty()) {
                // вся сцена: центр и размер по телам (и дыре, если есть)
                int n = 0;
                float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
                auto add = [&](const float* p, float r) { for (int i = 0; i < 3; i++) { mn[i] = std::fmin(mn[i], p[i] - r); mx[i] = std::fmax(mx[i], p[i] + r); } n++; };
                float zero[3] = {0, 0, 0};
                if (state.bhOn) add(zero, state.outerRadiusRs);
                for (const Body& b : state.bodies) {
                    float r = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.45f * b.beamLen : 2.0f * b.radius;
                    float bp[3] = {(float)b.pos[0], (float)b.pos[1], (float)b.pos[2]};
                    add(bp, r);
                }
                float ext = 0.0f;
                for (int i = 0; i < 3; i++) { c[i] = 0.5f * (mn[i] + mx[i]); ext = std::fmax(ext, mx[i] - mn[i]); }
                D = std::fmax(1.25f * ext, 14.0f);
            }
            if (vi != -100) {
                float va = viewPhase >= 0.0f ? viewPhase * 0.0174533f : 0.3419f;      // облёт вокруг вертикали
                float p[3] = {c[0] + 0.955f * D * std::sin(va), c[1] + 0.3f * D, c[2] + 0.955f * D * std::cos(va)};
                PlaceCamera(p, c); releaseFrames = 3;
            }
        }
        if (!state.bhOn && state.realUnits && !state.ff.active) {
            // начало координат держим у камеры: в реальном масштабе числа огромные
            // камера встаёт на 200 единиц над началом: в самом нуле у метрики деление на r
            double rel[3] = {state.camPos[0], state.camPos[1] - 200.0, state.camPos[2]};
            double r2 = rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2];
            if (r2 > 400.0 * 400.0) bodies::Rebase(state, rel);
        }
        if (state.realUnits && state.autoCamSpeed) state.camSpeedEff = bodies::CamSpeed(state);
        else state.camSpeedEff = state.moveSpeed;
        if (state.skyVolumes && !state.realUnits) {
            // скорость - по расстоянию до ближайшего: у туманности облёт за полминуты, а в пустоте
            // между галактиками разгон, поэтому до соседней долетаешь сам. У дыры и звёзд - как обычно
            const float want = std::fmax(state.moveSpeed, 0.12f * NearestSky(state) * state.moveSpeed / 10.0f);
            static float eff = 10.0f;
            eff *= std::exp(std::log(want / std::fmax(eff, 1e-3f)) * std::fmin(1.0f, 4.0f * dt));
            state.camSpeedEff = eff;
        }
        StepSkyFlight(dt);
        bodies::UpdateExposure(state, shotPath.empty() ? dt : 10.0f);   // в снимке глаз уже привык
        star::Step(state, dt);
        tde::Step(state, dt);
        if (binary::Step(state, dt))
            std::cerr << "merge: mass " << state.merged.mass << " spin " << state.merged.spin
                      << " radiated " << state.merged.radiated << " at frame " << frame << "\n";
        if (state.merged.timer > 0.0f) state.merged.timer -= dt;
        UpdateFlight(dt);
        if (state.ehtViewRequest) {
            state.ehtViewRequest = false;
            float inc = 17.0f * 3.14159265f / 180.0f, R = 12.0f * state.bhSize;
            float p[3] = {0.0f, R * std::cos(inc), R * std::sin(inc)}, t[3] = {0, 0, 0};
            // кадр повёрнут так, чтобы яркая сторона была снизу, как на снимке M87*
            PlaceCamera(p, t, state.ehtRoll); releaseFrames = 3;
        }
        if (state.binViewRequest) {
            state.binViewRequest = false;
            float a = state.bh2Dist;
            float p[3] = {-0.75f * a, 0.23f * a, 4.2f * a}, t[3] = {0, 0, 0};
            PlaceCamera(p, t); releaseFrames = 3;
        }
        UpdateTdeCamera(dt);
        if (state.tdeViewRequest) {
            // спереди и сверху: дыра в центре, звезда прилетает сбоку
            state.tdeViewRequest = false;
            // откуда прилетит звезда: та же парабола, что в tde::Start
            const tde::Sim& ts = tde::G();
            double sp[3];
            if (ts.active && !ts.disrupted) { for (int i = 0; i < 3; i++) sp[i] = ts.sx[i]; }
            else { tde::Sim keep = tde::G(); tde::Start(state); for (int i = 0; i < 3; i++) sp[i] = tde::G().sx[i]; tde::G() = keep; }
            float sr = (float)std::sqrt(sp[0]*sp[0] + sp[2]*sp[2]) + 1e-3f;
            float dx = (float)sp[0] / sr, dz = (float)sp[2] / sr;     // к звезде по горизонтали
            float px = -dz, pz = dx;                                    // поперёк
            float t[3] = {0.3f * (float)sp[0], 0.0f, 0.3f * (float)sp[2]};
            float D = 0.95f * sr + 25.0f * state.bhSize;
            float p[3] = {t[0] + px * D - dx * 0.2f * D, 0.38f * D, t[2] + pz * D - dz * 0.2f * D};
            PlaceCamera(p, t); releaseFrames = 3;
        }
        if (state.staticEatRequest) {
            // звезда заполнила полость Роша и без конца перетекает в диск; орбита не сжимается
            state.staticEatRequest = false;
            state.tdeOn = false;
            state.starOn = true; state.starConsume = true; state.starStatic = true;
            state.starConsumeSpeed = 0.35f;
            state.starFill = 1.0f; state.starLife = 1.0f;
            state.spiralLeft = 1.0f; state.feed = std::fmax(state.feed, 0.6f);
            state.starViewRequest = true;
        }
        if (state.starViewRequest) {
            // сбоку и чуть сверху: звезда, поток и дыра с диском в одном кадре
            state.starViewRequest = false;
            float A = state.starDist, ph = state.starPhase;
            float sx = A * std::cos(ph), sz = -A * std::sin(ph);
            float px = std::sin(ph), pz = std::cos(ph);
            float t[3] = {0.48f * sx, 0.0f, 0.48f * sz};
            float p[3] = {t[0] + 1.15f * A * px - 0.25f * sx, 0.3f * A, t[2] + 1.15f * A * pz - 0.25f * sz};
            PlaceCamera(p, t); releaseFrames = 3;
        }
        if (state.ehtMode) {
            // Диаметр тени ~ 2 sqrt(27) M / R, луч EHT ~ 0.48 от него (20 мкс при тени 42 мкс).
            float m = 0.5f * state.bhSize;
            float c[3]; binary::Derived bd = binary::Compute(state);
            for (int i = 0; i < 3; i++) c[i] = state.camPos[i] - (state.binary ? bd.r1[i] : 0.0f);
            float R = std::fmax(std::sqrt(c[0]*c[0] + c[1]*c[1] + c[2]*c[2]), 3.0f * m);
            float shadow = 2.0f * std::sqrt(27.0f) * m / R;
            float sigma = 0.48f * shadow / 2.355f;
            state.ehtSigmaPx = sigma * state.viewW / (2.0f * std::tan(30.0f * 3.14159265f / 180.0f));
        }
        UpdateTesseract(dt);
        if (!camKeys.empty()) ApplyCamPath(std::fmax(0.0f, (float)(frame - seqWarm)) / 30.0f);
        if (state.resetRequest) ResetScene();
        if (state.quitRequest) glfwSetWindowShouldClose(window, 1);
        if (state.fullscreenRequest) { state.fullscreenRequest = false; ToggleFullscreen(); }
        state.gpuTraceMs = renderer.GpuTraceMs();
        // сцена на всё окно, панель плавает поверх
        state.viewX = 0; state.viewY = 0; state.viewW = state.windowWidth; state.viewH = state.windowHeight;
        // фиксированное разрешение рендера: масштаб от высоты окна, выше 1 - суперсэмплинг
        if (state.resPreset > 0 && state.viewH > 0 && !(state.recording && state.offlineRender)) {
            state.autoQuality = false;
            float k = (float)state.resHeight / (float)state.viewH;
            state.renderScale = k < 0.1f ? 0.1f : (k > 4.0f ? 4.0f : k);
            actualRenderScale = state.renderScale;
        }
        // за сингулярностью свет трассируется путями - это дорого, считаем в половину экрана
        if (state.interiorMode <= 1 && state.tessBlend > 0.99f && !(state.recording && state.offlineRender))
            actualRenderScale = std::fmin(actualRenderScale, 0.5f);
        // Авто-качество: время трассировки растёт как площадь кадра, поэтому масштаб
        // меняем как корень из отношения бюджета к замеру. Шагами по 0.05 и не чаще
        // раза в 0.7 с - пересоздание буферов не бесплатно.
        {
            static float ema = 0.0f, since = 0.0f;
            bool live = (shotPath.empty() || autoqTest) && !(state.recording && state.offlineRender);
            if (state.autoQuality && live && state.gpuTraceMs > 0.0f) {
                ema = ema <= 0.0f ? state.gpuTraceMs : ema + (state.gpuTraceMs - ema) * 0.1f;
                since += dt;
                if (since > 0.7f) {
                    since = 0.0f;
                    float budget = 1000.0f / std::fmax(state.targetFps, 10.0f) * 0.8f;
                    float want = state.autoScale * std::sqrt(budget / std::fmax(ema, 0.1f));
                    want = std::fmin(std::fmax(want, 0.5f), state.renderScale);
                    want = std::floor(want * 20.0f + 0.5f) / 20.0f;
                    // вверх осторожнее, чтобы не качало туда-сюда
                    if (want < state.autoScale - 0.04f || want > state.autoScale + 0.09f) {
                        if (want > state.autoScale) want = state.autoScale + 0.05f;
                        state.autoScale = want;
                        ema = 0.0f;
                        if (autoqTest) std::fprintf(stderr, "autoq frame %d scale %.2f\n", frame, want);
                    }
                }
                actualRenderScale = std::fmin(actualRenderScale, state.autoScale);
            } else {
                state.autoScale = state.renderScale;
            }
        }
        renderer.Resize(state.viewW, state.viewH, actualRenderScale);

        glfwPollEvents();
        UpdateInput();
        
        cinematic.Update(state, dt);

        uint8_t keys[350] = {0};
        for (int i=0; i<350; i++) {
            if (glfwGetKey(window, i) == GLFW_PRESS) keys[i] = 255;
        }
        if (holdKeyFrom > 0 && frame >= holdKeyFrom) keys[GLFW_KEY_W] = 255;
        
        ui.NewFrame();
        
        float ramMB = 0.0f;
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS pmc;
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
            ramMB = pmc.WorkingSetSize / 1024.0f / 1024.0f;
        }
#endif
        
        {
            int ew = 0, eh = 0;
            ui.ehtTex = renderer.EhtTexture(ew, eh); ui.ehtW = ew; ui.ehtH = eh;
        }
        ui.Render(state, ImGui::GetIO().Framerate, ramMB, screenshotTimer, frame, renderer.GetCurrentCameraFBO(frame), (int)(state.viewW * state.renderScale));
        
        renderer.RenderFrame(state, time, dt, frame, keys);
        renderer.ReadCamera(state, frame);
        // моменты прошлого для тессеракта: пока камера снаружи, раз в несколько секунд
        snapTimer += dt;
        if (state.tessBlend < 0.01f && !state.ehtMode && frame > 8 && snapTimer >= state.snapInterval) {
            snapTimer = 0.0f;
            renderer.CaptureSnapshot(state);
        }
        if (enterAtFrame > 0 && frame == enterAtFrame) state.tessRequest = 1;

        if (!seqDir.empty() && frame >= seqWarm) {
            char name[64];
            std::snprintf(name, sizeof name, "/%05d.jpg", frame - seqWarm);
            if (!renderer.SaveBackBuffer((seqDir + name).c_str(), state.windowWidth, state.windowHeight))
                std::cerr << "FAILED " << seqDir << name << "\n";
        }
        if (!views.empty()) {
            if (viewT == -2) { exitCode = 0; ui.EndFrame(); break; }
            if (viewT > 0 && --viewT == 0) {
                renderer.SaveBackBuffer(views[viewIdx].out.c_str(), state.windowWidth, state.windowHeight);
                std::cerr << "view " << views[viewIdx].out << "\n";
            }
        }
        if (!galleryDir.empty()) {
            if (galT == -2) { exitCode = 0; ui.EndFrame(); break; }
            if (galT > 0 && --galT == 0) {
                const Body& gb = state.bodies[galList[galPlanet]];
                char name[96];
                std::snprintf(name, sizeof name, "/s%02d_p%d_look%d.png", gallerySeed + galSys - 1, galPlanet, gb.look);
                renderer.SaveBackBuffer((galleryDir + name).c_str(), state.windowWidth, state.windowHeight);
                std::cerr << "gallery " << name << " teq " << gb.teq << " R " << gb.radius * 1000.0f << " km\n";
                galPlanet++;
            }
        }
        if (!shotPath.empty() && frame + 1 >= shotFrames) {
            bool withUi = state.showSingMap || state.showSettings || state.showMap;   // окна снимаем вместе с кадром
            if (withUi) ui.EndFrame();
            bool ok = renderer.SaveBackBuffer(shotPath.c_str(), state.windowWidth, state.windowHeight);
            if (state.gw2Amp > 0.0f) std::cerr << "gw pair hR " << state.gw2Amp << " omega " << state.gw2Omega << (state.gwMergeFlash > 0.0f ? " ringdown" : "") << " bodies " << state.bodies.size() << "\n";
            std::cerr << (ok ? "saved " : "FAILED ") << shotPath << " cam " << state.camPos[0] << "," << state.camPos[1] << "," << state.camPos[2]
                      << " tess " << state.tessBlend << " trace_ms " << renderer.GpuTraceMs()
                      << " r " << state.readR << " dtdtau " << state.readDtdtau << " uni " << state.uniSign
                      << " ff " << state.ff.active << " sing " << state.ff.hitSingularity << " obs " << state.obsMode
                      << " vel " << state.camVel[0] << "," << state.camVel[1] << "," << state.camVel[2] << " univ " << state.ff.universe << "\n";
            exitCode = ok ? 0 : 1;
            if (!withUi) ui.EndFrame();
            break;
        }
        
        renderer.CheckAndSaveScreenshot(state, screenshotTimer);
        if (screenshotTimer > 0.0f) screenshotTimer -= dt;
        if (state.videoSavedTimer > 0.0f) state.videoSavedTimer -= dt;
        
        if (!state.captureImGui) renderer.CheckAndRecordVideo(state, dt);

        ui.EndFrame();
        
        if (state.captureImGui) renderer.CheckAndRecordVideo(state, dt);
        
        glfwSwapBuffers(window);
        if (quietMs > 0) { glFinish(); std::this_thread::sleep_for(std::chrono::milliseconds(quietMs)); }
        frame++;
    }
}
