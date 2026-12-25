#include "Renderer.h"
#include "Shader.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "SheetStars.h"
#include "Gw.h"
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <regex>
#include "../extern/glfw/deps/stb_image_write.h"

void Renderer::removeDefines(std::string& code) {
    std::vector<std::string> defs = {
        "iBlackHoleMassSol", "iSpin", "iQ", "iAccretionRate", 
        "iBrightmut", "iDarkmut", "iReddening", "iSaturation", 
        "iJetBrightmut", "iQuality", "iOuterRadiusRs", "iObserverMode", "iCameraVelocity", "iGrid"
    };
    for (const auto& def : defs) {
        std::regex e(R"(#define\s+)" + def + R"(\b[^\n]*\n)");
        code = std::regex_replace(code, e, "");
    }
}

void Renderer::loadShaders() {
    std::string bufferACode = readAsset("BufferA.glsl"), bufferBCode = readAsset("BufferB.glsl");
    std::string bufferCCode = readAsset("BufferC.glsl"), bufferDCode = readAsset("BufferD.glsl");
    std::string imageCode = readAsset("Image.glsl");
    removeDefines(bufferACode);
    removeDefines(bufferBCode);
    removeDefines(bufferCCode);
    removeDefines(bufferDCode);
    removeDefines(imageCode);

    progB = createProgram(bufferBCode);
    progC = createProgram(bufferCCode);
    progD = createProgram(bufferDCode);
    progImage = createProgram(imageCode);
    // Buffer A is by far the largest program. Compile it last so its driver's
    // temporary compiler allocations cannot block creation of the other shaders.
    trace.Load(bufferACode);
}

void Renderer::Init() {
    tex.Load();
    float vertices[] = { -1.f,-1.f, 1.f,-1.f, -1.f,1.f, 1.f,-1.f, 1.f,1.f, -1.f,1.f };
    glGenVertexArrays(1, &VAO); glGenBuffers(1, &VBO);
    glBindVertexArray(VAO); glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2*sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glGenTextures(1, &keyboardTex);
    glBindTexture(GL_TEXTURE_2D, keyboardTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 350, 1, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    loadShaders();
    
    currentRenderW = 1280;
    currentRenderH = 720;
    
    fboA[0].init(currentRenderW, currentRenderH, true); fboA[1].init(currentRenderW, currentRenderH, true);
    fboB[0].init(currentRenderW, currentRenderH); fboB[1].init(currentRenderW, currentRenderH);
    fboC.init(currentRenderW, currentRenderH); fboD.init(currentRenderW, currentRenderH);
    
    auto clearFBO = [](GLuint fbo) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    };
    clearFBO(fboA[0].fbo); clearFBO(fboA[1].fbo);
    clearFBO(fboB[0].fbo); clearFBO(fboB[1].fbo);
    clearFBO(fboC.fbo); clearFBO(fboD.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    planets.Init(VAO);
    nebulae.Init(VAO);
    skyBaker.Init(VAO);
}

void Renderer::Resize(int windowW, int windowH, float renderScale) {
    int targetW = (int)(windowW * renderScale);
    int targetH = (int)(windowH * renderScale);
    if (targetW > 0 && targetH > 0 && (targetW != currentRenderW || targetH != currentRenderH)) {
        
        float camState0[6 * 4] = {0};
        float camState1[6 * 4] = {0};
        bool hasState = (currentRenderW >= 6 && fboB[0].fbo != 0);
        if (hasState) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[0].fbo);
            glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[1].fbo);
            glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState1);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        }

        // Старые кадры не выбрасываем, а растягиваем в новые буферы: иначе при
        // каждой смене разрешения (авто-качество) пропадали история и свечение,
        // и картинка на кадр моргала. Раскладка свечения задана в долях кадра,
        // так что после растяжения она остаётся на месте.
        FBO* olds[6] = {&fboA[0], &fboA[1], &fboB[0], &fboB[1], &fboC, &fboD};
        for (FBO* o : olds) {
            const bool two = o == &fboA[0] || o == &fboA[1];
            FBO n; n.init(targetW, targetH, two);
            if (o->fbo && o->w > 0) {
                glBindFramebuffer(GL_READ_FRAMEBUFFER, o->fbo);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, n.fbo);
                glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                if (two) {
                    // второй выход переносим отдельно, иначе блит положил бы туда первый
                    const GLenum one = GL_COLOR_ATTACHMENT0, sec[2] = {GL_NONE, GL_COLOR_ATTACHMENT1}, both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
                    glDrawBuffers(1, &one);
                    glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                    glReadBuffer(GL_COLOR_ATTACHMENT1); glDrawBuffers(2, sec);
                    glBlitFramebuffer(0, 0, o->w, o->h, 0, 0, targetW, targetH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                    glReadBuffer(GL_COLOR_ATTACHMENT0); glDrawBuffers(2, both);
                }
            }
            o->destroy();
            *o = n;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        currentRenderW = targetW;
        currentRenderH = targetH;
        
        if (hasState && currentRenderW >= 6) {
            glBindTexture(GL_TEXTURE_2D, fboB[0].tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState0);
            glBindTexture(GL_TEXTURE_2D, fboB[1].tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, camState1);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }
}

void Renderer::bindUniforms(GLuint prog, int w, int h, float time, float dt, int frame, SimulationState& state) {
    glUseProgram(prog);
    glUniform1f(glGetUniformLocation(prog, "g_camPitch"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_camYaw"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_camRoll"), 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_forceCamAngles"), 0.0f);
    glUniform3f(glGetUniformLocation(prog, "iResolution"), w, h, 1.0f);
    glUniform1f(glGetUniformLocation(prog, "iTime"), time);
    glUniform1f(glGetUniformLocation(prog, "iTimeDelta"), dt);
    glUniform1i(glGetUniformLocation(prog, "iFrame"), frame);
    glUniform1i(glGetUniformLocation(prog, "g_bSampleGrid"), 16);
    glUniform4f(glGetUniformLocation(prog, "iMouse"), state.mouse.x, state.mouse.y, state.mouse.z, state.mouse.w);
    
    glUniform1f(glGetUniformLocation(prog, "g_iBlackHoleMassSol"), 1e7f); // fixed mass?
    glUniform1f(glGetUniformLocation(prog, "g_iSpin"), state.spin);
    glUniform1f(glGetUniformLocation(prog, "g_iQ"), state.q);
    glUniform1f(glGetUniformLocation(prog, "g_iAccretionRate"), state.accretionRate);
    glUniform1f(glGetUniformLocation(prog, "g_iBrightmut"), state.brightmut * state.diskLevel * (state.diskMode == 2 ? 0.4f : 1.0f));
    glUniform1f(glGetUniformLocation(prog, "g_iDarkmut"), state.darkmut * state.diskLevel);
    glUniform1f(glGetUniformLocation(prog, "g_iReddening"), state.reddening);
    glUniform1f(glGetUniformLocation(prog, "g_iSaturation"), state.saturation);
    // на 230 ГГц светит в основном газ у самой дыры, джет у кольца почти не виден
    glUniform1f(glGetUniformLocation(prog, "g_iJetBrightmut"), state.ehtMode ? 0.0f : state.jetBrightmut * state.jetLevel);
    glUniform1f(glGetUniformLocation(prog, "g_jetLength"), state.jetLength);
    glUniform1f(glGetUniformLocation(prog, "g_jetWidth"), state.jetWidth);
    glUniform1f(glGetUniformLocation(prog, "g_diskThick"), state.diskThick);
    glUniform1f(glGetUniformLocation(prog, "g_iQuality"), state.quality);
    glUniform1f(glGetUniformLocation(prog, "g_iOuterRadiusRs"), state.ehtMode ? std::fmin(state.outerRadiusRs, 6.0f * state.bhSize) : state.outerRadiusRs);
    glUniform1f(glGetUniformLocation(prog, "g_iBhSize"), state.bhSize);
    glUniform1f(glGetUniformLocation(prog, "g_diskRotSpeed"), state.diskRotSpeed);
    glUniform1f(glGetUniformLocation(prog, "g_diskPhase"), (float)state.diskPhase);
    glUniform1i(glGetUniformLocation(prog, "g_diskMode"), state.diskMode);
    glUniform1i(glGetUniformLocation(prog, "g_jetMode"), state.jetMode);
    glUniform4f(glGetUniformLocation(prog, "g_filmA"), state.film.warm, state.film.haze, state.film.thick, state.film.ragged);
    glUniform4f(glGetUniformLocation(prog, "g_filmB"), state.film.inner, state.film.outer, 1.0f + (state.film.sky - 1.0f) * state.diskLevel, 0.0f);
    glUniform1f(glGetUniformLocation(prog, "g_atmGlow"), state.atmGlow);
    glUniform1f(glGetUniformLocation(prog, "g_plasma"), state.plasmaSpeed);

    glUniform1i(glGetUniformLocation(prog, "g_showBackground"), (state.showBackground && !state.ehtMode) ? 1 : 0);
    glUniform1f(glGetUniformLocation(prog, "g_stopBackground"), state.stopBackground);
    {
        // съеденная звезда питает диск: он плавно разгорается (до +45%)
        float fb = (state.starOn || state.tdeOn) ? 1.0f + 0.60f * state.feed : 1.0f;
        glUniform3f(glGetUniformLocation(prog, "g_iDiskColor"), state.diskColor[0] * fb, state.diskColor[1] * fb, state.diskColor[2] * fb);
    }
    glUniform1f(glGetUniformLocation(prog, "g_dopplerColor"), state.dopplerColor ? state.dopplerStrength : 0.0f);
    glUniform1i(glGetUniformLocation(prog, "g_interior"), state.interiorMode);
    glUniform1i(glGetUniformLocation(prog, "g_fracDims"), state.fracDims);
    glUniform1f(glGetUniformLocation(prog, "g_camMoving"), state.camMoving);
    {
        // проход k из n: вес 1/(k+1), сдвиг внутри пикселя по последовательности R2
        const int k = state.accumPass;
        const float a = k * 0.7548777f, b = k * 0.5698403f;
        glUniform3f(glGetUniformLocation(prog, "g_accum"), k >= 0 ? 1.0f / (k + 1) : 0.0f,
                    k > 0 ? a - std::floor(a) - 0.5f : 0.0f, k > 0 ? b - std::floor(b) - 0.5f : 0.0f);
    }

    glUniform1i(glGetUniformLocation(prog, "g_helixKnots"), state.helixKnots ? 1 : 0);
    glUniform1f(glGetUniformLocation(prog, "g_moveSpeed"), state.camSpeedEff);
    glUniform1f(glGetUniformLocation(prog, "g_chromAb"), state.chromAb);
    glUniform1i(glGetUniformLocation(prog, "g_thermalMode"), state.thermalMode ? 1 : 0);
    glUniform1i(glGetUniformLocation(prog, "g_telescopeMode"), state.telescopeMode ? 1 : 0);
    glUniform1i(glGetUniformLocation(prog, "g_viewMode"), state.viewMode);
    glUniform4fv(glGetUniformLocation(prog, "g_shellA"), 1, state.life.shellA);
    glUniform4fv(glGetUniformLocation(prog, "g_shellB"), 1, state.life.shellB);
    glUniform4fv(glGetUniformLocation(prog, "g_shellC"), 1, state.life.shellC);
    glUniform1i(glGetUniformLocation(prog, "g_hubbleSho"), state.hubbleSho ? 1 : 0);
    glUniform1i(glGetUniformLocation(prog, "g_pixelateMode"), state.pixelateMode ? 1 : 0);

    glUniform1i(glGetUniformLocation(prog, "g_forceCamPos"), state.forceCamPos ? 1 : 0);
    glUniform3f(glGetUniformLocation(prog, "g_overridePos"), state.overridePos[0], state.overridePos[1], state.overridePos[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideFwd"), state.overrideFwd[0], state.overrideFwd[1], state.overrideFwd[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideRight"), state.overrideRight[0], state.overrideRight[1], state.overrideRight[2]);
    glUniform3f(glGetUniformLocation(prog, "g_overrideUp"), state.overrideUp[0], state.overrideUp[1], state.overrideUp[2]);
    
    {
        // двойная: обе дыры на круговых орбитах вокруг центра масс (Binary.h)
        binary::Derived bd = binary::Compute(state);
        glUniform1i(glGetUniformLocation(prog, "g_binary"), state.binary ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Mass"), bd.m2);
        glUniform3f(glGetUniformLocation(prog, "g_bh1Pos"), bd.r1[0], bd.r1[1], bd.r1[2]);
        // для трассировщика вторая дыра задаётся относительно главной
        glUniform3f(glGetUniformLocation(prog, "g_bh2Pos"), bd.r2[0] - bd.r1[0], bd.r2[1] - bd.r1[1], bd.r2[2] - bd.r1[2]);
        glUniform3f(glGetUniformLocation(prog, "g_bh2Vel"), bd.v2[0], bd.v2[1], bd.v2[2]);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Spin"), state.bh2Spin * bd.m2);
        glUniform1f(glGetUniformLocation(prog, "g_bh2Isco"), binary::Isco(bd.m2, state.bh2Spin));
        glUniform1f(glGetUniformLocation(prog, "g_bh2Horizon"), binary::Horizon(bd.m2, state.bh2Spin));
        glUniform1i(glGetUniformLocation(prog, "g_bh2Disk"), state.bh2Disk ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_bh2DiskOuter"), bd.disk2Outer);
        glUniform1i(glGetUniformLocation(prog, "g_bh2Jets"), state.bh2Jets ? 1 : 0);
        glUniform3f(glGetUniformLocation(prog, "g_bh2Tint"), state.bh2Tint[0], state.bh2Tint[1], state.bh2Tint[2]);
        {
            // звезда-донор и поток газа с неё (Star.h)
            star::Derived sd = star::Compute(state);
            glUniform1i(glGetUniformLocation(prog, "g_starOn"), state.starOn && state.starLife > 0.001f ? 1 : 0);
            glUniform4f(glGetUniformLocation(prog, "g_starA"), sd.a, sd.m2, sd.omega, sd.xcm);
            glUniform4f(glGetUniformLocation(prog, "g_starB"), sd.xL1, sd.phiSurf, sd.rPole, sd.gSurf);
            glUniform4f(glGetUniformLocation(prog, "g_starC"), sd.bound, state.starTemp, state.starBright, state.starOn ? sd.flow : 0.0f);
            glUniform4f(glGetUniformLocation(prog, "g_starD"), state.starPhase, state.starTime, state.starLife, sd.phiL1);
            glUniform4fv(glGetUniformLocation(prog, "g_streamP"), star::kStreamPts, &sd.stream[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_streamV"), star::kStreamPts, &sd.streamV[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_streamC"), 1, sd.streamC);
            glUniform4fv(glGetUniformLocation(prog, "g_starHot"), 1, sd.hot);
            glUniform4fv(glGetUniformLocation(prog, "g_spiral"), 1, sd.spiral);
            glUniform4fv(glGetUniformLocation(prog, "g_spiral2"), 1, sd.spiral2);
            glUniform1i(glGetUniformLocation(prog, "g_spiralOn"), state.starOn && state.spiralLeft > 0.003f ? 1 : 0);
            if (!state.starOn) {
                // температура и яркость нужны и звезде, которую рвёт дыра
                glUniform4f(glGetUniformLocation(prog, "g_starC"), 0.0f, state.starTemp, state.starBright, 0.0f);
            }
            const tde::Sim& ts = tde::G();
            bool tdeOn = state.tdeOn && ts.active;
            glUniform1i(glGetUniformLocation(prog, "g_tdeOn"), tdeOn ? 1 : 0);
            glUniform4f(glGetUniformLocation(prog, "g_tdeStar"), (float)ts.sx[0], (float)ts.sx[1], (float)ts.sx[2], ts.ghostR);
            glUniform4f(glGetUniformLocation(prog, "g_tdeAxis"), ts.axis[0], ts.axis[1], ts.axis[2], ts.stretch);
            glUniform4f(glGetUniformLocation(prog, "g_tdeStarVel"), (float)ts.sv[0], (float)ts.sv[1], (float)ts.sv[2], 0.0f);
            glUniform4fv(glGetUniformLocation(prog, "g_tdeSup"), 8, &ts.sup[0][0]);
            glUniform1fv(glGetUniformLocation(prog, "g_tdeRing"), tde::Sim::RB, ts.ring);
            glUniform1fv(glGetUniformLocation(prog, "g_tdeRingT"), tde::Sim::RB, ts.ringT);
            glUniform4f(glGetUniformLocation(prog, "g_tdeRingP"), ts.ringR0, ts.ringR1, (float)std::fmod(ts.t, 100000.0), (float)ts.rP);
            glUniform4f(glGetUniformLocation(prog, "g_tdeMisc"), ts.disrupted ? ts.streamFade : 0.0f, ts.starFade, (float)state.tdeCount, 0.0f);
        }
        // диск главной обрезан приливом второй
        if (state.binary) glUniform1f(glGetUniformLocation(prog, "g_iOuterRadiusRs"), std::fmax(bd.disk1Outer, 3.0f * state.bhSize));
        glUniform1f(glGetUniformLocation(prog, "g_tessBlend"), state.tessBlend);
        glUniform1f(glGetUniformLocation(prog, "g_tessTime"), state.tessTime);
        glUniform1f(glGetUniformLocation(prog, "g_tessTwist"), state.tessTwist);
        glUniform1i(glGetUniformLocation(prog, "g_tessDims"), state.tessDims);
        glUniform1i(glGetUniformLocation(prog, "g_obsMode"), state.obsMode);
        glUniform1i(glGetUniformLocation(prog, "g_grid"), state.gridMode);
        {
            // тела (Bodies.h): в шейдер - относительно главной дыры
            binary::Derived bd = binary::Compute(state);
            float c1[3] = {0, 0, 0};
            if (state.binary) for (int i = 0; i < 3; i++) c1[i] = bd.r1[i];
            float O[bodies::kMax][4] = {}, Eo[bodies::kMax][4] = {}, C[bodies::kMax][4] = {};
            float K[bodies::kMax][4] = {}, A[bodies::kMax][4] = {}, Hz[bodies::kMax][4] = {}, Rg[bodies::kMax][4] = {};
            float P[bodies::kMax][4] = {}, M[bodies::kMax][4] = {}, S[bodies::kMax][4] = {}, G[bodies::kMax][4] = {}, V[bodies::kMax][4] = {}, F[bodies::kMax][4] = {}, X[bodies::kMax][4] = {}, Y[bodies::kMax][4] = {};
            int n = 0;
            double ts = bodies::TimeScale(state);
            const Body* fol = (state.followBody >= 0 && state.followBody < (int)state.bodies.size()) ? &state.bodies[state.followBody] : nullptr;
            for (const Body& b : state.bodies) {
                if (n >= bodies::kMax) break;
                float sp[3], mg[3];
                bodies::Axes(b, sp, mg);
                for (int k = 0; k < 3; k++) { P[n][k] = (float)(b.pos[k] - c1[k]); S[n][k] = sp[k]; G[n][k] = mg[k]; V[n][k] = (float)b.vel[k]; }
                P[n][3] = b.radius;
                M[n][0] = b.mass; M[n][1] = (float)b.type; M[n][2] = b.temp; M[n][3] = b.bright;
                S[n][3] = b.rotPhase; G[n][3] = b.beamLen; V[n][3] = b.beamWidth;
                F[n][0] = b.magneto; F[n][1] = b.nebula; F[n][2] = b.corona; F[n][3] = (float)b.look;
                if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) bodies::PulsarExtra(b, state.camPos, state.pulsarSlow, X[n]);
                else { bodies::Meridian(b, sp, X[n]); X[n][3] = bodies::HasRings(b) ? 1.0f : 0.0f; }
                double E; int li = bodies::MainLight(state, b.pos, n, E);
                // сколько поверхность сдвигается за кадр: вращение и движение относительно камеры
                double rate = state.bodiesPause ? 0.0 : (state.realUnits && b.type != bodies::Pulsar && b.type != bodies::Magnetar ? state.timeWarp : 1.0);
                double om = 6.283185307 * rate / std::fmax(std::fabs((double)b.period), 1e-3);
                double vr[3] = {b.vel[0] - (fol ? fol->vel[0] : 0.0), b.vel[1] - (fol ? fol->vel[1] : 0.0), b.vel[2] - (fol ? fol->vel[2] : 0.0)};
                double vv = state.bodiesPause ? 0.0 : std::sqrt(vr[0] * vr[0] + vr[1] * vr[1] + vr[2] * vr[2]) * ts;
                // орбита: относительно родителя, по нему же в шейдере центр
                O[n][3] = -1.0f;
                int par = state.bhOn ? -1 : bodies::OrbitParent(state, n);
                double on[3], ev[3], oa;
                if (par >= 0 && par < bodies::kMax && bodies::Osculating(state, n, par, on, ev, oa)) {
                    for (int k = 0; k < 3; k++) { O[n][k] = (float)on[k]; Eo[n][k] = (float)ev[k]; }
                    O[n][3] = (float)par; Eo[n][3] = (float)oa;
                }
                C[n][0] = b.tint[0]; C[n][1] = b.tint[1]; C[n][2] = b.tint[2]; C[n][3] = b.albedo;
                K[n][0] = planets.SlotOf(n); K[n][1] = bodies::BakeHScale(b);
                K[n][2] = b.locked ? 1.0f : 0.0f; K[n][3] = bodies::BakeRkm(b);
                for (int k = 0; k < 4; k++) { A[n][k] = b.atm[k]; Hz[n][k] = b.atm[4 + k]; Rg[n][k] = b.ring[k]; }
                Y[n][0] = (float)(b.seed % 100000); Y[n][1] = b.teq; Y[n][2] = (float)li; Y[n][3] = (float)((om * b.radius + vv) * dt);
                n++;
            }
            glUniform1i(glGetUniformLocation(prog, "g_bodyN"), n);
            {
                // пояс астероидов - только у Солнечной системы (первое тело - Солнце)
                bool belt = state.asteroidBelt && state.realUnits && !state.bhOn && n > 6 && state.bodies[0].type == bodies::Star
                            && std::strncmp(state.bodies[0].name, u8"Солнце", 6) == 0;
                glUniform4f(glGetUniformLocation(prog, "g_belt"), P[0][0], P[0][1], P[0][2], belt ? 1.0f : 0.0f);
            }
            glUniform4fv(glGetUniformLocation(prog, "g_bodyP"), bodies::kMax, &P[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyM"), bodies::kMax, &M[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyS"), bodies::kMax, &S[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyG"), bodies::kMax, &G[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyV"), bodies::kMax, &V[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyF"), bodies::kMax, &F[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyX"), bodies::kMax, &X[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyY"), bodies::kMax, &Y[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyO"), bodies::kMax, &O[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyE"), bodies::kMax, &Eo[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyC"), bodies::kMax, &C[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyK"), bodies::kMax, &K[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyA"), bodies::kMax, &A[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyH"), bodies::kMax, &Hz[0][0]);
            glUniform4fv(glGetUniformLocation(prog, "g_bodyR"), bodies::kMax, &Rg[0][0]);
            glUniform1i(glGetUniformLocation(prog, "g_orbits"), state.showOrbits ? 1 : 0);
            glUniform1f(glGetUniformLocation(prog, "g_exposure"), state.exposure);
            glUniform3f(glGetUniformLocation(prog, "g_originShift"), (float)state.originShift[0], (float)state.originShift[1], (float)state.originShift[2]);
            glUniform1f(glGetUniformLocation(prog, "g_bhOn"), state.bhOn ? 1.0f : 0.0f);
            float edge = bodies::SheetEdge(state);
            glUniform4f(glGetUniformLocation(prog, "g_sheet"), state.sheetY * state.bhSize, state.sheetDepth, edge, state.sheetStep * state.bhSize);
            // центр сетки - центр масс (в осях главной дыры)
            glUniform4f(glGetUniformLocation(prog, "g_sheetC"), -c1[0], -c1[1], -c1[2], state.sheetBright);
            float sst[2][4] = {};
            int nss = sheet::Stars(state, sst);
            for (int i = nss; i < 2; i++) sst[i][2] = 0.0f;
            glUniform4fv(glGetUniformLocation(prog, "g_sheetS"), 2, &sst[0][0]);
        }
        glUniform1i(glGetUniformLocation(prog, "g_ehtMode"), state.ehtMode ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_ehtSigmaPx"), state.ehtSigmaPx);
        glUniform1f(glGetUniformLocation(prog, "g_gwAmpR"), state.gwShow ? state.gwAmp * state.gwVisBoost : 0.0f);
        glUniform1f(glGetUniformLocation(prog, "g_gwPhase"), state.gwPhase);
        glUniform1f(glGetUniformLocation(prog, "g_gwOmega"), state.gwOmega);
        {
            // волны от пары тел (Gw.h): источник в осях мира; на листе - смещение по высоте
            // история волны пары (Gw.h): на расстоянии R - то, что излучено R назад
            float a2 = state.gwShow && gw::Active() ? state.gwVisBoost : 0.0f;
            const gw::Hist& gh = gw::H();
            glUniform4fv(glGetUniformLocation(prog, "g_gwHA"), gw::kHist / 4, gh.A);
            glUniform4fv(glGetUniformLocation(prog, "g_gwHP"), gw::kHist / 4, gh.P);
            glUniform4f(glGetUniformLocation(prog, "g_gw2A"), state.gw2Pos[0], state.gw2Pos[1], state.gw2Pos[2], a2);
            glUniform4f(glGetUniformLocation(prog, "g_gw2B"), state.gw2Axis[0], state.gw2Axis[1], state.gw2Axis[2], state.gw2Phase);
            float ph1 = state.binary ? 2.0f * std::atan2(-std::cos(state.bh2Phase), -std::sin(state.bh2Phase)) : state.gwPhase;
            glUniform4f(glGetUniformLocation(prog, "g_gw2C"), state.gw2Omega, std::fmax(state.gw2M, 1e-6f), state.gwShow ? state.gwSheet * kGwSheetGain : 0.0f, ph1);
        }
        glUniform3f(glGetUniformLocation(prog, "g_camVel"), state.camVel[0], state.camVel[1], state.camVel[2]);
        glUniform1i(glGetUniformLocation(prog, "g_forcePosOnly"), state.forcePosOnly ? 1 : 0);
        glUniform1f(glGetUniformLocation(prog, "g_fovDeg"), state.fovDeg);
        glUniform1f(glGetUniformLocation(prog, "g_setUniSign"), state.uniSignRequest);
        glUniform3fv(glGetUniformLocation(prog, "g_tessU"), 10, &state.tessU[0][0]);
        glUniform1fv(glGetUniformLocation(prog, "g_tessO"), 10, state.tessO);
    }
    glUniform1i(glGetUniformLocation(prog, "iChannel0"), 0);
    glUniform1i(glGetUniformLocation(prog, "iChannel1"), 1);
    glUniform1i(glGetUniformLocation(prog, "iChannel2"), 2);
    glUniform1i(glGetUniformLocation(prog, "iChannel3"), 3);
}

void Renderer::bindTexture(GLuint prog, int channel, GLuint tex, int w, int h) {
    glActiveTexture(GL_TEXTURE0 + channel);
    glBindTexture(GL_TEXTURE_2D, tex);
    std::string resName = "iChannelResolution[" + std::to_string(channel) + "]";
    glUniform3f(glGetUniformLocation(prog, resName.c_str()), w, h, 1.0f);
}

void Renderer::TrackCamera(SimulationState& state) {
    // насколько сдвинулась камера с прошлого кадра: пока летим, старые кадры не копим
    static float lastPos[3] = {0, 0, 0}, lastFwd[3] = {0, 0, -1};
    float dp = 0, df = 0, r2 = 0;
    for (int i = 0; i < 3; i++) {
        r2 += state.camPos[i] * state.camPos[i];
        dp += (state.camPos[i] - lastPos[i]) * (state.camPos[i] - lastPos[i]);
        df += (state.camFwd[i] - lastFwd[i]) * (state.camFwd[i] - lastFwd[i]);
        lastPos[i] = state.camPos[i]; lastFwd[i] = state.camFwd[i];
    }
    float m = (dp > 1e-8f || df > 1e-8f) ? 1.0f : 0.0f;
    // поворот больше чем на полпикселя: от прошлого кадра звёзды двоятся, картинка будто трясётся
    if (df > 4e-7f) m = 1.5f;
    // скачок (телепорт, резкий разворот): прошлые кадры не смешиваем вовсе, иначе старый вид просвечивает
    if (df > 0.02f || dp > 0.0025f * (r2 + 100.0f)) m = 2.0f;
    state.camMoving = m > state.camMoving ? m : state.camMoving * 0.85f;   // после остановки - плавно к накоплению
    if (state.accumPass >= 0) state.camMoving = 0.0f;
}

void Renderer::UploadTdeGas() {
    // куски газа разорванной звезды (Tde.h)
    if (!tdeTex) {
        glGenTextures(1, &tdeTex);
        glBindTexture(GL_TEXTURE_2D, tdeTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, tde::N, 4, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glActiveTexture(GL_TEXTURE0 + 7);
    glBindTexture(GL_TEXTURE_2D, tdeTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tde::N, 4, GL_RGBA, GL_FLOAT, &tde::G().tex[0][0][0]);
    glUniform1i(glGetUniformLocation(progA, "g_tdeTex"), 7);
}

void Renderer::UploadSkyRotation(const SimulationState& state) {
    // По умолчанию центр Галактики (u=0.742, v=0.656 на карте) стоит за дырой
    // для стартового вида камеры (смотрит вдоль -z, чуть вниз).
    auto norm = [](float v[3]) { float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]); for (int i = 0; i < 3; i++) v[i] /= l; };
    float th = 0.656f * 3.14159265f, ph = (0.742f - 0.5f) * 6.2831853f;
    float g[3] = {std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
    float d[3] = {0.0f, -0.12f, -1.0f}; norm(d);
    float ax[3] = {d[1]*g[2] - d[2]*g[1], d[2]*g[0] - d[0]*g[2], d[0]*g[1] - d[1]*g[0]};
    float s = std::sqrt(ax[0]*ax[0] + ax[1]*ax[1] + ax[2]*ax[2]);
    float c = d[0]*g[0] + d[1]*g[1] + d[2]*g[2];
    float R[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    if (s > 1e-6f) {
        for (int i = 0; i < 3; i++) ax[i] /= s;
        float k = 1.0f - c;
        float x = ax[0], y = ax[1], z = ax[2];
        float r[3][3] = {{c + x*x*k, x*y*k - z*s, x*z*k + y*s},
                         {y*x*k + z*s, c + y*y*k, y*z*k - x*s},
                         {z*x*k - y*s, z*y*k + x*s, c + z*z*k}};
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i][j] = r[i][j];
    }
    // дополнительный поворот из панели: сначала крутим направление вокруг вертикали
    float a = state.skyYaw * 3.14159265f / 180.0f, ca = std::cos(a), sa = std::sin(a);
    float Y[3][3] = {{ca, 0, sa}, {0, 1, 0}, {-sa, 0, ca}};
    float M[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
        M[i][j] = 0; for (int k2 = 0; k2 < 3; k2++) M[i][j] += R[i][k2] * Y[k2][j];
    }
    // в GLSL mat3 по столбцам: передаём с транспонированием
    glUniformMatrix3fv(glGetUniformLocation(progA, "g_skyRot"), 1, GL_TRUE, &M[0][0]);
}

void Renderer::BindScene(const SimulationState& state) {
    glActiveTexture(GL_TEXTURE0 + 4);
    glBindTexture(GL_TEXTURE_3D, tex.noiseTex);
    glUniform1i(glGetUniformLocation(progA, "g_noise3D"), 4);
    glActiveTexture(GL_TEXTURE0 + 18);
    glBindTexture(GL_TEXTURE_3D, tex.gnoiseTex);
    glUniform1i(glGetUniformLocation(progA, "g_gnoise"), 18);
    glActiveTexture(GL_TEXTURE0 + 5);
    glBindTexture(GL_TEXTURE_2D, state.skyMode == 2 && tex.cmbTex ? tex.cmbTex : tex.skyTex);
    glUniform1i(glGetUniformLocation(progA, "g_sky"), 5);
    glActiveTexture(GL_TEXTURE0 + 6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, snaps.Texture());
    glUniform1i(glGetUniformLocation(progA, "g_snaps"), 6);
    glUniform1i(glGetUniformLocation(progA, "g_snapCount"), snaps.Count());
    glActiveTexture(GL_TEXTURE0 + 8);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.planetArr);
    glUniform1i(glGetUniformLocation(progA, "g_planets"), 8);
    glActiveTexture(GL_TEXTURE0 + 9);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.earthArr);
    glUniform1i(glGetUniformLocation(progA, "g_earth"), 9);
    glActiveTexture(GL_TEXTURE0 + 10);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.reliefArr);
    glUniform1i(glGetUniformLocation(progA, "g_relief"), 10);
    glActiveTexture(GL_TEXTURE0 + 17);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.moonArr);
    glUniform1i(glGetUniformLocation(progA, "g_moons"), 17);
    glActiveTexture(GL_TEXTURE0 + 11);
    glBindTexture(GL_TEXTURE_2D, tex.sunMap);
    glUniform1i(glGetUniformLocation(progA, "g_sunMap"), 11);
    glActiveTexture(GL_TEXTURE0 + 14);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.galArr);
    glUniform1i(glGetUniformLocation(progA, "g_galTex"), 14);
    glUniform1i(glGetUniformLocation(progA, "g_galN"), state.skyPhotos ? tex.galLayers : 0);
    glActiveTexture(GL_TEXTURE0 + 20);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.giantArr);
    glUniform1i(glGetUniformLocation(progA, "g_giants"), 20);
    glActiveTexture(GL_TEXTURE0 + 19);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex.diskArr);
    glUniform1i(glGetUniformLocation(progA, "g_diskTex"), 19);
    skyBaker.Bind(progA, 23, state);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_3D, tex.dsVol);
    glUniform1i(glGetUniformLocation(progA, "g_dsVol"), 15);
    nebulae.Bind(progA, 21);
    glUniform1i(glGetUniformLocation(progA, "g_dsVolN"), tex.dsVolN);
    glUniform1i(glGetUniformLocation(progA, "g_turbo"), state.turbo ? 1 : 0);
    glUniform1f(glGetUniformLocation(progA, "g_reliefK"), state.reliefK);
    glUniform1f(glGetUniformLocation(progA, "g_dsVolD"), (float)tex.dsVolD);
    volumes.Upload(progA, state, currentRenderW, currentRenderH);
    glActiveTexture(GL_TEXTURE0 + 12);
    glBindTexture(GL_TEXTURE_2D_ARRAY, planets.bakeAlb);
    glUniform1i(glGetUniformLocation(progA, "g_bakeAlb"), 12);
    glActiveTexture(GL_TEXTURE0 + 13);
    glBindTexture(GL_TEXTURE_2D_ARRAY, planets.bakeRel);
    glUniform1i(glGetUniformLocation(progA, "g_bakeRel"), 13);
    UploadTdeGas();
    glUniform1i(glGetUniformLocation(progA, "g_cmb"), state.skyMode == 2 && tex.cmbTex ? 1 : 0);
    glUniform1i(glGetUniformLocation(progA, "g_skyMode"), ((state.skyMode == 1 && tex.skyLoaded) || (state.skyMode == 2 && tex.cmbTex)) ? 1 : 0);
    glUniform1f(glGetUniformLocation(progA, "g_skyExposure"), state.skyExposure * state.skyGain);
    glUniform1f(glGetUniformLocation(progA, "g_skySeed"), (float)state.skySeed);
    UploadSkyRotation(state);
}

void Renderer::RenderFrame(SimulationState& state, float time, float dt, int frame, uint8_t* keyboardKeys) {
    skyBaker.Update(state);
    if (state.skyVolumes) nebulae.Update(state);
    planets.Update(state);
    TrackCamera(state);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_2D, keyboardTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 350, 1, GL_RED, GL_UNSIGNED_BYTE, keyboardKeys);

    glViewport(0, 0, currentRenderW, currentRenderH);
    glBindVertexArray(VAO);

    // Buffer B (Camera updates)
    glBindFramebuffer(GL_FRAMEBUFFER, fboB[frame%2].fbo);
    bindUniforms(progB, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progB, 0, fboA[(frame+1)%2].tex, currentRenderW, currentRenderH);
    bindTexture(progB, 1, fboB[(frame+1)%2].tex, currentRenderW, currentRenderH);
    bindTexture(progB, 3, keyboardTex, 350, 1);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    // сдвиг начала координат буфер B уже учёл
    for (int i = 0; i < 3; i++) state.originShift[i] = 0.0;

    // Buffer A (Main Raytracer)
    progA = trace.Pick(state);
    glBindFramebuffer(GL_FRAMEBUFFER, fboA[frame%2].fbo);
    bindUniforms(progA, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progA, 2, fboB[frame%2].tex, currentRenderW, currentRenderH);
    bindTexture(progA, 3, fboA[(frame+1)%2].tex, currentRenderW, currentRenderH);
    glActiveTexture(GL_TEXTURE0 + 22);
    glBindTexture(GL_TEXTURE_2D, fboA[(frame+1)%2].layer);
    glUniform1i(glGetUniformLocation(progA, "g_layerTex"), 22);
    glUniform1i(glGetUniformLocation(progA, "g_bodyLens"), state.bodyLens || state.bhOn ? 1 : 0);
    {
        // небо зависит от места в Галактике: у другой туманности полоса Млечного Пути повёрнута
        // и облака в ней другие, а у далёкой галактики её нет вовсе
        double r2 = 0.0; for (int k = 0; k < 3; k++) r2 += (double)state.camPos[k] * state.camPos[k];
        const float rc = (float)std::sqrt(r2);
        if (state.skyPlaceHold > 0) state.skyPlaceHold--;
        else if (rc < 60000.0f && state.flyT < 0.0f) state.skyPlace = 0;
        float o = std::fmin(std::fmax((rc - 560000.0f) / 100000.0f, 0.0f), 1.0f);
        glUniform1f(glGetUniformLocation(progA, "g_skyPlace"), (float)state.skyPlace);
        glUniform1f(glGetUniformLocation(progA, "g_skyOut"), std::fmax(state.skyFade, state.skyVolumes ? o * o * (3.0f - 2.0f * o) : 0.0f));
    }
    BindScene(state);
    // время прохода трассировки на GPU (результат забираем кадром позже, чтобы не ждать)
    if (!timerQuery[0]) glGenQueries(2, timerQuery);
    GLuint q = timerQuery[frame % 2];
    if (frame >= 2) {
        GLuint64 ns = 0;
        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
        float ms = ns / 1.0e6f;
        gpuTraceMs = gpuTraceMs <= 0.0f ? ms : gpuTraceMs * 0.9f + ms * 0.1f;
    }
    glBeginQuery(GL_TIME_ELAPSED, q);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glEndQuery(GL_TIME_ELAPSED);

    // Buffer C (Blur H)
    glBindFramebuffer(GL_FRAMEBUFFER, fboC.fbo);
    bindUniforms(progC, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progC, 0, fboB[frame%2].tex, currentRenderW, currentRenderH); 
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Buffer D (Blur V)
    glBindFramebuffer(GL_FRAMEBUFFER, fboD.fbo);
    bindUniforms(progD, currentRenderW, currentRenderH, time, dt, frame, state);
    bindTexture(progD, 0, fboC.tex, currentRenderW, currentRenderH);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Image (Composite to Screen)
    glBindFramebuffer(GL_FRAMEBUFFER, outFbo.fbo);
    // вне вьюпорта (под панелями) - просто тёмный фон
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.09f, 0.09f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(state.viewX, state.viewY, state.viewW, state.viewH);
    bindUniforms(progImage, state.viewW, state.viewH, time, dt, frame, state);
    // у туманности ореол от bloom - второй, размытый кадр поверх чёткого: мыло и чужой цвет
    glUniform1f(glGetUniformLocation(progImage, "g_bloomK"), 0.045f * (state.bhOn && state.diskMode == 2 ? state.film.bloom * 2.0f : 1.0f));
    glUniform2f(glGetUniformLocation(progImage, "g_viewOffset"), (float)state.viewX, (float)state.viewY);
    glActiveTexture(GL_TEXTURE0 + 5);
    glBindTexture(GL_TEXTURE_2D, fboA[frame%2].layer);
    glUniform1i(glGetUniformLocation(progImage, "g_layerTex"), 5);
    glUniform1i(glGetUniformLocation(progImage, "g_layerShow"), state.layerShow);
    bindTexture(progImage, 0, fboA[frame%2].tex, currentRenderW, currentRenderH);
    bindTexture(progImage, 3, fboD.tex, currentRenderW, currentRenderH);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::ReadCamera(SimulationState& state, int frame) {
    if (currentRenderW < 8) return;
    float px[6 * 4] = {0};
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fboB[frame % 2].fbo);
    glReadPixels(currentRenderW - 6, 0, 6, 1, GL_RGBA, GL_FLOAT, px);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    // служебные пиксели справа налево: 1 up, 2 right, 3 pos, 4 fwd, 5 мышь, 6 время и знак вселенной
    for (int i = 0; i < 3; i++) {
        state.camFwd[i] = px[2 * 4 + i];
        if (!state.ff.active) state.camPos[i] = px[3 * 4 + i];
    }
    if (px[0 * 4 + 1] != 0.0f) state.uniSign = px[0 * 4 + 1] < 0.0f ? -1.0f : 1.0f;
}

bool Renderer::SaveBackBuffer(const char* path, int w, int h) {
    std::vector<unsigned char> pixels((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    if (outFbo.fbo) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, outFbo.fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    } else glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    stbi_flip_vertically_on_write(1);
    std::string ps(path);
    if (ps.size() > 4 && ps.substr(ps.size() - 4) == ".jpg") return stbi_write_jpg(path, w, h, 4, pixels.data(), 95) != 0;
    return stbi_write_png(path, w, h, 4, pixels.data(), w * 4) != 0;
}
