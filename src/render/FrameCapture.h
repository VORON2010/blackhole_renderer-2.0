#pragma once
#include "State.h"
#include <cstdio>

// Скриншоты по F12 и запись видео по F5 (кадры уходят в ffmpeg).
class FrameCapture {
public:
    void Screenshot(SimulationState& state, float& screenshotTimer);
    void Video(SimulationState& state, float dt);
private:
    float recordAccum = 0.0f;
    bool wasRecording = false;
    FILE* ffmpegPipe = nullptr;
    int recordX = 0, recordY = 0;
    int recordWidth = 0;
    int recordHeight = 0;
};
