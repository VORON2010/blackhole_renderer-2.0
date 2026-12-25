#pragma once
#include "State.h"
#include "ClocksPanel.h"
#include "MapPanel.h"
#include "BodiesPanel.h"
#include "LifePanel.h"
#include "HolePanel.h"
#include "FlightPanel.h"
#include "GraphicsPanel.h"
#include "PlacesPanel.h"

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
    void ControlPanel(SimulationState& state);      // вкладки
    void Notices(SimulationState& state, float fps, float ramMB, float screenshotTimer, int currentFrame);
    ClocksPanel clocks;
    MapPanel map;
    BodiesPanel bodiesPanel;
    LifePanel lifePanel;
    struct ImFont* nameFont = nullptr;      // крупный шрифт для названий
    HolePanel holePanel;
    FlightPanel flightPanel;
    GraphicsPanel graphicsPanel;
    PlacesPanel placesPanel;
};
