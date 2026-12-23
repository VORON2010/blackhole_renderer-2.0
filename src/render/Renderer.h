#pragma once

#include <glad/glad.h>
#include <string>
#include "State.h"
#include "Fbo.h"
#include "TextureLibrary.h"
#include "PlanetBaker.h"
#include "NebulaBaker.h"
#include "SkyBaker.h"
#include "SkyVolumes.h"
#include "TracePrograms.h"
#include "SnapshotRing.h"

// Кадр: камера (B), трассировка (A), размытие для свечения (C, D), сборка на экран (Image).
class Renderer {
public:
    void Init();
    void Resize(int windowW, int windowH, float renderScale);
    void Shooting(bool waitVariant) { trace.Shooting(waitVariant); }
    void RenderFrame(SimulationState& state, float time, float dt, int frame, uint8_t* keyboardKeys);

    GLuint GetCurrentCameraFBO(int frame) { return fboB[(frame+1)%2].fbo; }
    // Позиция/взгляд камеры из служебных пикселей буфера B (после RenderFrame).
    void ReadCamera(SimulationState& state, int frame);
    // Сохранить то, что сейчас в заднем буфере окна, в PNG.
    bool SaveBackBuffer(const char* path, int w, int h);
    // итоговый кадр рисуется в свою текстуру, а не в окно (кадры больше экрана)
    void SetOffscreen(int w, int h) { outFbo.init(w, h); }
    float GpuTraceMs() const { return gpuTraceMs; }
    GLuint EhtTexture(int& w, int& h) { return tex.Eht(w, h); }
    // запомнить текущий кадр (задний буфер) как «момент прошлого» для тессеракта
    void CaptureSnapshot(const SimulationState& st) { snaps.Capture(st); }

private:
    void loadShaders();
    void removeDefines(std::string& code);
    void bindUniforms(GLuint prog, int w, int h, float time, float dt, int frame, SimulationState& state);
    void bindTexture(GLuint prog, int channel, GLuint tex, int w, int h);
    void TrackCamera(SimulationState& state);              // движется ли камера: копить ли кадры
    void BindScene(const SimulationState& state);          // карты, объёмы и небо для трассировки
    void UploadTdeGas();
    void UploadSkyRotation(const SimulationState& state);

    TextureLibrary tex;
    PlanetBaker planets{tex};
    NebulaBaker nebulae{tex};
    SkyBaker skyBaker{tex};
    SkyVolumes volumes;
    TracePrograms trace;
    SnapshotRing snaps;

    GLuint progA = 0, progB = 0, progC = 0, progD = 0, progImage = 0;
    FBO fboA[2], fboB[2], fboC, fboD;
    FBO outFbo;
    int currentRenderW = 0;
    int currentRenderH = 0;
    GLuint VAO = 0, VBO = 0;
    GLuint timerQuery[2] = {0, 0};
    GLuint tdeTex = 0;
    GLuint keyboardTex = 0;
    float gpuTraceMs = 0.0f;
};
