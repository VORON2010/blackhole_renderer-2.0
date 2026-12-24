#pragma once

#include "State.h"
#include "ShotOptions.h"
#include "CameraRig.h"
#include "CommandLine.h"
#include "SkyTravel.h"
#include "BodyDirector.h"
#include "HoleDirector.h"
#include "FallDirector.h"
#include "LifeDirector.h"
#include "SoundDirector.h"
#include "FramePacer.h"
#include "ShotRunner.h"
#include "Cinematic.h"
#include "Renderer.h"
#include "FrameCapture.h"
#include "UIManager.h"

struct GLFWwindow;

// Окно и главный цикл. Сама ничего не считает: физика - в src/physics, камера и запросы из
// панели - в «режиссёрах» рядом, картинка - в Renderer.
class Application {
public:
    Application() = default;
    ~Application();

    bool Init(int argc = 0, char** argv = nullptr);
    void Run();
    int ExitCode() const { return shots.ExitCode(); }
    const SimulationState& State() const { return state; }

private:
    static void keyCallbackStatic(GLFWwindow* window, int key, int scancode, int action, int mods);
    void keyCallback(int key, int action);
    bool FallTest(int argc, char** argv);
    void UpdateInput();
    void UpdateScene(float dt);
    void DrawFrame(float dt);
    void AddKeyframe();
    void ResetScene();
    void ToggleFullscreen();

    GLFWwindow* window = nullptr;
    SimulationState state;
    ShotOptions opt;
    CameraRig cam{state};
    CommandLine cmd{state, opt, cam};
    SkyTravel travel{state, cam};
    BodyDirector bodyDirector{state, opt, cam};
    HoleDirector holeDirector{state, cam};
    FallDirector fall{state, opt, cam};
    LifeDirector lifeDirector{state, cam};
    SoundDirector sound;
    FramePacer pacer{state, opt};
    CinematicManager cinematic;
    Renderer renderer;
    FrameCapture capture;
    UIManager ui;
    ShotRunner shots{state, opt, cam, cmd, renderer, ui};

    float time = 0.0f;
    int frame = 0;
    float screenshotTimer = 0.0f;
    float snapTimer = 0.0f;
};
