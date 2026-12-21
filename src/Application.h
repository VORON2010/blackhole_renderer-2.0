#pragma once

#include "State.h"
#include "Renderer.h"
#include "UIManager.h"
#include "Cinematic.h"
#include <string>
#include <vector>
#include "GwAudio.h"

struct GLFWwindow;

class Application {
public:
    const SimulationState& State() const { return state; }
    Application();
    ~Application();

    bool Init(int argc = 0, char** argv = nullptr);
    void Run();
    int ExitCode() const { return exitCode; }
    
private:
    static void keyCallbackStatic(GLFWwindow* window, int key, int scancode, int action, int mods);
    void keyCallback(int key, int action);
    void UpdateInput();
    bool ParseArgs(int argc, char** argv);
    bool ApplySet(const char* kv);
    void UpdateTesseract(float dt);
    void UpdateFlight(float dt);
    void ResetScene();
    void ToggleFullscreen();
    float tdeCamP[3] = {0, 0, 0}, tdeCamT[3] = {0, 0, 0}, tdeCamDir[3] = {0, 0, 1}; bool tdeCamInit = false;
    void UpdateTdeCamera(float dt);
    void PlaceCamera(const float pos[3], const float target[3], float roll = 0.0f);

    GLFWwindow* window = nullptr;
    SimulationState state;
    Renderer renderer;
    UIManager ui;
    CinematicManager cinematic;
    GwAudio audio;
    
    float time = 0.0f;
    int frame = 0;
    float screenshotTimer = 0.0f;
    int exitCode = 0;

    // --shot: отрендерить N кадров в скрытом окне и сохранить последний
    std::string shotPath;
    int shotFrames = 40;
    bool autoqTest = false;
    bool shotCam = false;
    float shotPos[3] = {-2.0f, 3.0f, 26.0f};
    float shotTarget[3] = {0.0f, 0.0f, 0.0f};
    float startTime = 0.0f;
    float tessDir = 0.0f;   // +1 падаем внутрь, -1 выходим, 0 стоим
    bool tessTeleported = false;
    int releaseFrames = 0;
    int ringBody = -1; // к чьим кольцам лететь (--set ringview=N); -1 - выбранное тело или первое с кольцами
    int lookAt = -1;   // вид с тела bodyview на другое тело (со стороны, обращённой к нему)
    float viewPhase = -1.0f, viewDist = 0.0f, viewUp = 0.25f, viewAim = 0.0f;   // вид на тело: угол от направления на звезду, расстояние в радиусах
    bool panelArg = false;
    float snapTimer = 0.0f;
    int enterAtFrame = 0;
    int holdKeyFrom = 0;   // тест: с этого кадра держим W (проверка стен за сингулярностью)
    // --seq: записать кадры подряд (для роликов); --campath: камера по ключам из файла
    struct CamKey { float t, p[3], l[3], roll, fov; };
    std::vector<CamKey> camKeys;
    std::string seqDir;
    int seqWarm = 20;
    // --gallery DIR: снимки всех планет случайных систем подряд за один запуск
    // (шейдер компилируется один раз); --gn - сколько систем, --gseed - первое семя
    std::string galleryDir;
    int galleryN = 4, gallerySeed = 0, galSys = 0, galPlanet = 0, galT = -1;
    std::vector<int> galList;
    // --views FILE: несколько кадров за один запуск. Строка: файл px py pz lx ly lz fov [ключ=значение ...]
    struct View { std::string out; float p[3], l[3], fov; std::vector<std::string> sets; };
    std::vector<View> views;
    int viewIdx = -1, viewT = 0, viewHold = 16;
    // перелёт между объектами неба: откуда, куда, на что смотреть, масштабы у концов пути
    float flyP0[3] = {}, flyF0[3] = {0, 0, -1}, flyP1[3] = {}, flyC[3] = {}, flyA = 100.0f, flyB = 100.0f, flyFov0 = 60.0f;
    int flyPlace = 0;
    void StepSkyFlight(float dt);
    int quietMs = 0;              // --quiet N: пауза между кадрами, чтобы съёмка не мешала другим программам
    bool LoadViews(const char* path);
    bool LoadCamPath(const char* path);
    void ApplyCamPath(float t);
};
