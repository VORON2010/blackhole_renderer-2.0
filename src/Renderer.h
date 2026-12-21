#pragma once

#include <glad/glad.h>
#include "State.h"
#include <string>
#include <stdio.h>

struct FBO {
    GLuint fbo = 0;
    GLuint tex = 0;
    GLuint layer = 0;      // второй выход: свет компактных источников, в альфе - поверхности
    int w = 0, h = 0;
    void destroy();
    void init(int width, int height, bool twoLayers = false);
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    void Init();
    void Resize(int windowW, int windowH, float renderScale);
    void RenderFrame(SimulationState& state, float time, float dt, int frame, uint8_t* keyboardKeys);
    
    void CheckAndSaveScreenshot(SimulationState& state, float& screenshotTimer);
    void CheckAndRecordVideo(SimulationState& state, float dt);
    
    GLuint GetCurrentCameraFBO(int frame) { return fboB[(frame+1)%2].fbo; }

    // Позиция/взгляд камеры из служебных пикселей буфера B (после RenderFrame).
    void ReadCamera(SimulationState& state, int frame);
    // Сохранить то, что сейчас в заднем буфере окна, в PNG.
    bool SaveBackBuffer(const char* path, int w, int h);
    // итоговый кадр рисуется в свою текстуру, а не в окно (кадры больше экрана)
    void SetOffscreen(int w, int h) { outFbo.init(w, h); }
    float GpuTraceMs() const { return gpuTraceMs; }
    // снимок M87* (EHT 2019) для сравнения, 0 если файла нет
    unsigned int EhtTexture(int& w, int& h);
    // запомнить текущий кадр (задний буфер) как «момент прошлого» для тессеракта
    void CaptureSnapshot(const SimulationState& st);
    int SnapshotCount() const { return snapCount; }
    
private:
    void bindUniforms(GLuint prog, int w, int h, float time, float dt, int frame, SimulationState& state);
    void bindTexture(GLuint prog, int channel, GLuint tex, int w, int h);
    void removeDefines(std::string& code);
    void loadShaders();
    
    GLuint progA, progB, progC, progD, progImage;
    FBO fboA[2], fboB[2], fboC, fboD;
    FBO outFbo;
    
    int currentRenderW = 0;
    int currentRenderH = 0;
    
    GLuint VAO, VBO;
    GLuint timerQuery[2] = {0, 0};
    GLuint noiseTex = 0;
    unsigned int giantArr = 0;      // карты планет-гигантов (Хаббл, OPAL)
    unsigned int diskArr = 0;       // диски спиральных галактик по снимкам
    unsigned int gnoiseTex = 0;      // градиентный шум 256^3
    GLuint tdeTex = 0;
    GLuint skyTex = 0, cmbTex = 0;
    GLuint planetArr = 0;     // карты планет (assets/planets), слои - см. Renderer::Init
    GLuint earthArr = 0;      // Земля 4k: день с облаками и ночь
    GLuint sunMap = 0;        // карта Солнца по снимкам SDO
    GLuint galArr = 0;        // снимки галактик (Хаббл и др.) - для процедурного неба
    GLuint dsVol = 0;         // объёмы туманностей (tools/make_nebula_volumes.py)
    GLuint dsSurf = 0;        // расстояния до их тонких поверхностей, первые 9 туманностей
    float nebFar = 1.0f;          // 0 - камера у туманности, 1 - далеко от всех
    int dsVolN = 0, dsVolD = 1;
    int galLayers = 0;
    GLuint moonArr = 0;       // карты спутников и карликовых планет (assets/planets/moons)
    GLuint reliefArr = 0;     // рельеф планет: наклоны и высота
    // запечённые процедурные планеты (PlanetBake.glsl): цвет+облака и рельеф, по слою на планету
    static const int BAKE_W = 2048, BAKE_H = 1024, BAKE_N = 12;
    GLuint bakeProg = 0, bakeAlb = 0, bakeRel = 0, bakeHeight = 0, bakeFbo0 = 0, bakeFbo1 = 0;
    unsigned long long bakeKey[BAKE_N] = {};
    int bakeLastUse[BAKE_N] = {};
    int bakeSlotOf[64];
    int bakeFrame = 0;
    void InitBake();
    void UpdateBakes(SimulationState& state);
    void BakePlanet(const Body& b, int slot);
    GLuint ehtTex = 0;
    GLuint snapArr = 0, snapFbo = 0, snapTex = 0;
    int snapCount = 0, snapNext = 0;
    static const int SNAP_W = 320, SNAP_H = 180, SNAP_N = 12;
    int ehtW = 0, ehtH = 0;
    bool ehtTried = false;
    bool skyLoaded = false;
    float gpuTraceMs = 0.0f;
    GLuint keyboardTex;
    
    float recordAccum = 0.0f;
    bool wasRecording = false;
    FILE* ffmpegPipe = nullptr;
    int recordX = 0, recordY = 0;
    int recordWidth = 0;
    int recordHeight = 0;
};
