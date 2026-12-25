#include "Application.h"
#include "Feeding.h"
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
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "Gw.h"
#include "FreeFall.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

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
        if (key == GLFW_KEY_T) fall.ToggleTesseract();
        if (key == GLFW_KEY_F12) state.takeScreenshot = true;
        if (key == GLFW_KEY_F11) ToggleFullscreen();
        if (key == GLFW_KEY_R && (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)) state.resetRequest = true;
        if (key == GLFW_KEY_F5) {
            state.recording = !state.recording;
        }
        if (key == GLFW_KEY_F6) {
            AddKeyframe();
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

void Application::AddKeyframe() {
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
    fall.Reset();
    float p[3] = {-2.0f, -3.6f, 22.0f}, t[3] = {-2.0f, -0.3f, 0.0f};
    cam.Place(p, t);
    cam.releaseFrames = 3;
    state.uniSignRequest = 1.0f;
}

// --fftest x,y,z: посчитать падение без окна и напечатать траекторию
bool Application::FallTest(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) {
        if (std::strcmp(argv[i], "--fftest") != 0) continue;
        float p[3]; if (!CommandLine::Parse3(argv[i + 1], p)) return true;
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
        return true;
    }
    return false;
}

bool Application::Init(int argc, char** argv) {
    cmd.Parse(argc, argv);
    if (FallTest(argc, argv)) return false;
    if (!opt.shotPath.empty() && !opt.panelArg) state.showSettings = false;
    if (!opt.shotPath.empty()) state.bakeAll = true;
    if (!glfwInit()) return false;
    if (!opt.shotPath.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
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
    if (!opt.Live()) renderer.Shooting(!opt.asyncVariants);
    renderer.Init();
    if (!opt.seqDir.empty()) renderer.SetOffscreen(state.windowWidth, state.windowHeight);
    ui.Init(window);
    if (opt.shotPath.empty()) sound.Start();
    time = opt.startTime;
    state.diskPhase = (double)time * state.diskRotSpeed;
    if (opt.shotCam) cam.Place(opt.shotPos, opt.shotTarget);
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

void Application::UpdateScene(float dt) {
    binary::UpdateGw(state, dt);
    sound.Update(state);
    shots.BeforeFrame();
    lifeDirector.Update(dt);
    feeding::Step(state, dt);
    travel.HandleRequests(frame);
    bodyDirector.HandleRequests();
    if (bodies::Step(state, dt) > 0) std::cerr << "body fell into the hole at frame " << frame << "\n";
    gw::Update(state, state.bodiesPause ? 0.0 : dt * bodies::TimeScale(state));
    bodyDirector.UpdateViews();
    bodyDirector.KeepOriginNearCamera();
    travel.UpdateSpeed(dt);
    travel.Step(dt);
    bodies::UpdateExposure(state, opt.shotPath.empty() ? dt : 10.0f);   // в снимке глаз уже привык
    star::Step(state, dt);
    tde::Step(state, dt);
    if (binary::Step(state, dt))
        std::cerr << "merge: mass " << state.merged.mass << " spin " << state.merged.spin
                  << " radiated " << state.merged.radiated << " at frame " << frame << "\n";
    if (state.merged.timer > 0.0f) state.merged.timer -= dt;
    fall.UpdateFlight(window, frame, dt);
    holeDirector.UpdateViews(dt);
    holeDirector.UpdateEhtBeam();
    fall.UpdateTesseract(frame, dt);
    if (cam.HasPath()) cam.ApplyPath((float)opt.SeqIndex(frame) / opt.seqFps);
    if (state.resetRequest) ResetScene();
    if (state.quitRequest) glfwSetWindowShouldClose(window, 1);
    if (state.fullscreenRequest) { state.fullscreenRequest = false; ToggleFullscreen(); }
}

void Application::DrawFrame(float dt) {
    cinematic.Update(state, dt);

    uint8_t keys[350] = {0};
    for (int i=0; i<350; i++) {
        if (glfwGetKey(window, i) == GLFW_PRESS) keys[i] = 255;
    }
    if (opt.holdKeyFrom > 0 && frame >= opt.holdKeyFrom) keys[GLFW_KEY_W] = 255;
    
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
    if (opt.enterAtFrame > 0 && frame == opt.enterAtFrame) state.tessRequest = 1;

}

void Application::Run() {
    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        float dt = (float)(currentTime - lastTime);
        lastTime = currentTime;
        
        if (!opt.shotPath.empty()) dt = 1.0f / opt.seqFps;   // одинаковый результат при каждом запуске
        const int pass = opt.SeqPass(frame);
        if (opt.seqAccum > 1) state.accumPass = frame >= opt.seqWarm ? pass : -1;
        if (pass > 0) dt = 0.0f;                                     // внутри кадра ролика время стоит
        float actualRenderScale = state.renderScale;
        if (state.recording && state.offlineRender) {
            dt = 1.0f / 30.0f; // при записи шаг ровный, без рывков
            actualRenderScale = 1.0f; // Force 100% scale
        }
        
        time += dt;
        state.diskPhase += (double)dt * state.diskRotSpeed;

        if (opt.shotPath.empty()) glfwGetFramebufferSize(window, &state.windowWidth, &state.windowHeight);
        if (pass == 0) UpdateScene(dt);
        state.gpuTraceMs = renderer.GpuTraceMs();
        // сцена на всё окно, панель плавает поверх
        state.viewX = 0; state.viewY = 0; state.viewW = state.windowWidth; state.viewH = state.windowHeight;
        actualRenderScale = pacer.RenderScale(actualRenderScale, frame, dt);
        renderer.Resize(state.viewW, state.viewH, actualRenderScale);

        glfwPollEvents();
        UpdateInput();
        DrawFrame(dt);
        if (shots.AfterFrame(frame)) break;

        capture.Screenshot(state, screenshotTimer);
        if (screenshotTimer > 0.0f) screenshotTimer -= dt;
        if (state.videoSavedTimer > 0.0f) state.videoSavedTimer -= dt;
        
        if (!state.captureImGui) capture.Video(state, dt);

        ui.EndFrame();
        
        if (state.captureImGui) capture.Video(state, dt);
        
        glfwSwapBuffers(window);
        if (opt.quietMs > 0) { glFinish(); std::this_thread::sleep_for(std::chrono::milliseconds(opt.quietMs)); }
        if (opt.shotPath.empty() && opt.views.empty() && opt.galleryDir.empty() && opt.seqDir.empty() && !state.recording) pacer.Wait(window);
        frame++;
    }
}
