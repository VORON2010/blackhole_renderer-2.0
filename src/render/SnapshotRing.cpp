#include "SnapshotRing.h"

void SnapshotRing::Capture(const SimulationState& st) {
    int vx = st.viewX, vy = st.viewY, w = st.viewW, h = st.viewH;
    if (!snapArr) {
        glGenTextures(1, &snapArr);
        glBindTexture(GL_TEXTURE_2D_ARRAY, snapArr);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, SNAP_W, SNAP_H, SNAP_N, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenTextures(1, &snapTex);
        glBindTexture(GL_TEXTURE_2D, snapTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SNAP_W, SNAP_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glGenFramebuffers(1, &snapFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, snapFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, snapTex, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    // уменьшаем кадр окна в маленькую текстуру и кладём её в следующий слой массива
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, snapFbo);
    glBlitFramebuffer(vx, vy, vx + w, vy + h, 0, 0, SNAP_W, SNAP_H, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, snapFbo);
    glBindTexture(GL_TEXTURE_2D_ARRAY, snapArr);
    glCopyTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, snapNext, 0, 0, SNAP_W, SNAP_H);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    snapNext = (snapNext + 1) % SNAP_N;
    if (snapCount < SNAP_N) snapCount++;
}
