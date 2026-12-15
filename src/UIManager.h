#pragma once
#include "State.h"
#include "ui/ClocksPanel.h"
#include "ui/MapPanel.h"
#include "ui/BodiesPanel.h"

struct GLFWwindow;

class UIManager {
public:
    void Init(GLFWwindow* window);
    void Shutdown();
    void NewFrame();
    void Render(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame, unsigned int fboB_id, int renderW);
    void EndFrame();
    unsigned int ehtTex = 0;
    float menuH = 21.0f, statusH = 23.0f, panelW = 340.0f;
    int ehtW = 0, ehtH = 0;
private:
    ClocksPanel clocks;
    MapPanel map;
    BodiesPanel bodiesPanel;
};
