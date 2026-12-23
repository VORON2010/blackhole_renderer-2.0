#pragma once
#include <vector>
#include "State.h"
#include "ShotOptions.h"
#include "CameraRig.h"
#include "CommandLine.h"
#include "Renderer.h"
#include "UIManager.h"

// Съёмка без окна: одиночный кадр, список видов, галерея планет, последовательность кадров.
class ShotRunner {
public:
    ShotRunner(SimulationState& s, ShotOptions& o, CameraRig& c, CommandLine& l, Renderer& r, UIManager& u)
        : state(s), opt(o), cam(c), cmd(l), renderer(r), ui(u) {}
    void BeforeFrame();                  // следующий вид из списка или планета галереи
    bool AfterFrame(int frame);          // сохранить, что пора; true - всё снято (кадр ui уже закрыт)
    int ExitCode() const { return exitCode; }
private:
    SimulationState& state;
    ShotOptions& opt;
    CameraRig& cam;
    CommandLine& cmd;
    Renderer& renderer;
    UIManager& ui;
    int exitCode = 0;
    int viewIdx = -1, viewT = 0;
    int galSys = 0, galPlanet = 0, galT = -1;
    std::vector<int> galList;
};
