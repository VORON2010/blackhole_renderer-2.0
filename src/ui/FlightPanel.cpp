#include "FlightPanel.h"
#include <glad/glad.h>
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <string>
#include "SingularityMap.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "SkyObjects.h"

void FlightPanel::Draw(SimulationState& state) {
    if (ImGui::CollapsingHeader(u8"Полёт и часы", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (!state.ff.active) {
            if (ImGui::Button(u8"Свободное падение (G)")) state.ffRequest = 1;
            ImGui::SameLine();
            if (ImGui::Button(u8"Круговая орбита здесь")) state.ffRequest = 2;
            ImGui::SliderFloat(u8"Начальная скорость, c", &state.ffSpeed, 0.0f, 0.9f);
        } else {
            if (ImGui::Button(u8"Включить двигатели и зависнуть (G)")) state.ffRequest = -1;
            ImGui::SliderFloat(u8"Тяга WASD", &state.ffThrust, 0.0f, 0.2f, "%.3f");
        }
        ImGui::SliderFloat(u8"Скорость времени", &state.ffTimeScale, 0.2f, 40.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat(u8"Масса дыры, Солнц", &state.massSun, 10.0f, 1.0e10f, "%.3g", ImGuiSliderFlags_Logarithmic);
        ImGui::Checkbox(u8"Часы на экране", &state.showClocks);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"обнулить часы")) { state.clockTau = 0; state.clockFar = 0; }
        ImGui::Checkbox(u8"Гул по физике", &state.droneSound);
        if (state.droneSound) {
            ImGui::SameLine();
            ImGui::TextDisabled(u8"тон x%.2f", state.droneShift);
            ImGui::SliderFloat(u8"Громкость гула", &state.droneVolume, 0.0f, 1.0f);
        }
    }

    if (ImGui::CollapsingHeader(u8"Камера", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat(u8"Скорость камеры", &state.moveSpeed, 0.1f, 50.0f);
        ImGui::Checkbox(u8"Карта (M)", &state.showMap);

        ImGui::Separator();
        ImGui::Text(u8"Кинематографическая камера");
        if (ImGui::Button(u8"Сохранить кадр (Keyframe)")) {
            Keyframe kf;
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB_id);
            float camData[4];
            glReadPixels(renderW - 3, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.pos[0] = camData[0]; kf.pos[1] = camData[1]; kf.pos[2] = camData[2];
            glReadPixels(renderW - 4, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.fwd[0] = camData[0]; kf.fwd[1] = camData[1]; kf.fwd[2] = camData[2];
            glReadPixels(renderW - 2, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.right[0] = camData[0]; kf.right[1] = camData[1]; kf.right[2] = camData[2];
            glReadPixels(renderW - 1, 0, 1, 1, GL_RGBA, GL_FLOAT, camData);
            kf.up[0] = camData[0]; kf.up[1] = camData[1]; kf.up[2] = camData[2];
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

            kf.spin = state.spin; kf.q = state.q; kf.acc = state.accretionRate;
            kf.bright = state.brightmut; kf.dark = state.darkmut; kf.redden = state.reddening;
            kf.sat = state.saturation; kf.jetBright = state.jetBrightmut; kf.jetLength = state.jetLength; kf.jetWidth = state.jetWidth;
            kf.color[0] = state.diskColor[0]; kf.color[1] = state.diskColor[1]; kf.color[2] = state.diskColor[2];
            kf.radius = state.outerRadiusRs; kf.bhSize = state.bhSize; kf.rot = state.diskRotSpeed;
            kf.time = state.keyframes.empty() ? 0.0f : state.keyframes.back().time + 3.0f;
            state.keyframes.push_back(kf);
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"Очистить")) { state.keyframes.clear(); state.playCinematic = false; state.forceCamPos = false; }

        ImGui::SliderFloat(u8"Скорость", &state.cinematicSpeed, 0.1f, 5.0f);

        if (state.keyframes.size() >= 2) {
            if (ImGui::Button(state.playCinematic ? u8"Стоп" : u8"PLAY (Синематик)")) {
                state.playCinematic = !state.playCinematic;
                state.cinematicTime = 0.0f;
                state.forceCamPos = state.playCinematic;
            }
        }
        ImGui::Text(u8"Ключевых кадров: %d", (int)state.keyframes.size());
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), u8"Хоткеи: F6 (добавить), F7 (старт/стоп)");
    }
}
