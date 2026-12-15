#pragma once
#include "Panel.h"

// Окошко с часами и приборами поверх кадра: своё время, время вдали, r, прилив.
class ClocksPanel : public Panel {
public:
    void Draw(SimulationState& s) override;
};
