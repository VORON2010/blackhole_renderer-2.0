#pragma once
#include "Panel.h"

// Вкладка «Полёт»: падение, часы, камера и ключевые кадры ролика.
class FlightPanel : public Panel {
public:
    void Draw(SimulationState& state) override;
    // откуда читать камеру для ключевого кадра: буфер B и его ширина
    unsigned int fboB_id = 0;
    int renderW = 0;
};
