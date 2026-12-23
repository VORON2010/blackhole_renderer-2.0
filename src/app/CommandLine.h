#pragma once
#include "State.h"
#include "ShotOptions.h"
#include "CameraRig.h"

// Разбор командной строки: --set ключ=значение, виды из файла, параметры съёмки.
class CommandLine {
public:
    CommandLine(SimulationState& s, ShotOptions& o, CameraRig& c) : state(s), opt(o), cam(c) {}
    bool Parse(int argc, char** argv);
    bool Set(const char* kv);        // ключ=значение
    static bool Parse3(const char* s, float out[3]);
private:
    bool SetBody(const std::string& k, float v);
    bool LoadViews(const char* path);
    SimulationState& state;
    ShotOptions& opt;
    CameraRig& cam;
};
