#include "FrameCapture.h"
#include <glad/glad.h>
#include <vector>
#include <cstring>
#include <iostream>
#include <filesystem>
#include "../extern/glfw/deps/stb_image_write.h"

void FrameCapture::Screenshot(SimulationState& state, float& screenshotTimer) {
    if (state.takeScreenshot) {
        std::vector<unsigned char> pixels(state.viewW * state.viewH * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(state.viewX, state.viewY, state.viewW, state.viewH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        stbi_flip_vertically_on_write(1);
        
        static int shotCounter = 1;
        char filename[256];
        std::filesystem::create_directories("screenshoots");
        sprintf(filename, "screenshoots/screenshot_%d.png", shotCounter++);
        stbi_write_png(filename, state.viewW, state.viewH, 4, pixels.data(), state.viewW * 4);
        
        state.takeScreenshot = false;
        screenshotTimer = 3.0f;
    }
}

void FrameCapture::Video(SimulationState& state, float dt) {
    if (state.recording) {
        wasRecording = true;
        recordAccum += dt;
        if (recordAccum > 1.0f / 30.0f) {
            recordAccum -= 1.0f / 30.0f;
                if (!ffmpegPipe) {
                    // без интерфейса пишем только сцену, с интерфейсом - всё окно
                    recordX = state.captureImGui ? 0 : state.viewX;
                    recordY = state.captureImGui ? 0 : state.viewY;
                    recordWidth = (state.captureImGui ? state.windowWidth : state.viewW) & ~1;
                    recordHeight = (state.captureImGui ? state.windowHeight : state.viewH) & ~1;
                    std::filesystem::create_directories("video");
                int vidIdx = 1;
                char outFilename[256];
                while (true) {
                    sprintf(outFilename, "video/video%d.mp4", vidIdx);
                    if (!std::filesystem::exists(outFilename)) break;
                    vidIdx++;
                }
                strcpy(state.lastSavedVideo, outFilename);
                char cmd[512];
                sprintf(cmd, "ffmpeg -y -f rawvideo -vcodec rawvideo -s %dx%d -pix_fmt rgba -r 30 -i - -c:v libx264 -preset ultrafast -pix_fmt yuv420p \"%s\"", recordWidth, recordHeight, outFilename);
#ifdef _WIN32
                ffmpegPipe = _popen(cmd, "wb");
#else
                ffmpegPipe = popen(cmd, "w");
#endif
                std::cout << "Started recording to " << outFilename << "...\n";
            }
            
            std::vector<unsigned char> pixels(recordWidth * recordHeight * 4);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0); // ImGui мог оставить свой шаг строк
            glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
            glPixelStorei(GL_PACK_SKIP_ROWS, 0);
            glReadBuffer(GL_BACK);
            glReadPixels(recordX, recordY, recordWidth, recordHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            
            if (ffmpegPipe) {
                int rowSize = recordWidth * 4;
                std::vector<unsigned char> flipped(recordWidth * recordHeight * 4);
                for (int i = 0; i < recordHeight; ++i) {
                    memcpy(&flipped[i * rowSize], &pixels[(recordHeight - 1 - i) * rowSize], rowSize);
                }
                fwrite(flipped.data(), 1, flipped.size(), ffmpegPipe);
            }
        }
    } else {
        if (wasRecording) {
            wasRecording = false;
            if (ffmpegPipe) {
                std::cout << "Saving MP4 video (flushing pipe)...\n";
#ifdef _WIN32
                _pclose(ffmpegPipe);
#else
                pclose(ffmpegPipe);
#endif
                ffmpegPipe = nullptr;
                state.videoSavedTimer = 3.0f;
                std::cout << "Video saved successfully to " << state.lastSavedVideo << "!\n";
            }
        }
    }
}
