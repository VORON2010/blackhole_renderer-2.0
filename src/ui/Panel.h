#pragma once
#include "../State.h"

// Окно поверх кадра: часы, карта, разделы панели. Каждое рисует себя само.
class Panel {
public:
    virtual ~Panel() = default;
    virtual void Draw(SimulationState& s) = 0;
};
