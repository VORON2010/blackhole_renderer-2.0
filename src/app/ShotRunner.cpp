#include "ShotRunner.h"
#include "Bodies.h"
#include <iostream>
#include <cstdio>

void ShotRunner::BeforeFrame() {
    if (!opt.views.empty() && viewT <= 0) {
        if (viewIdx + 1 >= (int)opt.views.size()) viewT = -2;
        else {
            const ShotView& v = opt.views[++viewIdx];
            for (const std::string& kv : v.sets) cmd.Set(kv.c_str());
            if (v.fov > 0.0f) state.fovDeg = v.fov;
            cam.Place(v.p, v.l);
            viewT = opt.viewHold;
        }
    }
    if (!opt.galleryDir.empty() && galT <= 0) {
        // следующая планета; кончились - следующая система
        while (galPlanet >= (int)galList.size() && galSys < opt.galleryN) {
            state.addSeed = opt.gallerySeed + galSys++;
            bodies::Preset(state, 7);
            galList.clear();
            for (int i = 0; i < (int)state.bodies.size(); i++)
                if (state.bodies[i].type == bodies::Planet) galList.push_back(i);
            galPlanet = 0;
        }
        if (galPlanet < (int)galList.size()) { state.bodyViewRequest = galList[galPlanet]; galT = 8; }
        else galT = -2;   // всё снято
    }
}

bool ShotRunner::AfterFrame(int frame) {
    if (!opt.seqDir.empty() && frame >= opt.seqWarm && opt.SeqPass(frame) == opt.seqAccum - 1) {
        char name[64];
        std::snprintf(name, sizeof name, "/%05d.jpg", opt.SeqIndex(frame));
        if (!renderer.SaveBackBuffer((opt.seqDir + name).c_str(), state.windowWidth, state.windowHeight))
            std::cerr << "FAILED " << opt.seqDir << name << "\n";
    }
    if (!opt.views.empty()) {
        if (viewT == -2) { exitCode = 0; ui.EndFrame(); return true; }
        if (viewT > 0 && --viewT == 0) {
            renderer.SaveBackBuffer(opt.views[viewIdx].out.c_str(), state.windowWidth, state.windowHeight);
            std::cerr << "view " << opt.views[viewIdx].out << "\n";
        }
    }
    if (!opt.galleryDir.empty()) {
        if (galT == -2) { exitCode = 0; ui.EndFrame(); return true; }
        if (galT > 0 && --galT == 0) {
            const Body& gb = state.bodies[galList[galPlanet]];
            char name[96];
            std::snprintf(name, sizeof name, "/s%02d_p%d_look%d.png", opt.gallerySeed + galSys - 1, galPlanet, gb.look);
            renderer.SaveBackBuffer((opt.galleryDir + name).c_str(), state.windowWidth, state.windowHeight);
            std::cerr << "gallery " << name << " teq " << gb.teq << " R " << gb.radius * 1000.0f << " km\n";
            galPlanet++;
        }
    }
    if (!opt.shotPath.empty() && frame + 1 >= opt.shotFrames) {
        bool withUi = state.showSingMap || state.showSettings || state.showMap || state.life.on || (state.nameShow && state.skyPlace > 0);   // окна снимаем вместе с кадром
        if (withUi) ui.EndFrame();
        bool ok = renderer.SaveBackBuffer(opt.shotPath.c_str(), state.windowWidth, state.windowHeight);
        if (state.gw2Amp > 0.0f) std::cerr << "gw pair hR " << state.gw2Amp << " omega " << state.gw2Omega << (state.gwMergeFlash > 0.0f ? " ringdown" : "") << " bodies " << state.bodies.size() << "\n";
        std::cerr << (ok ? "saved " : "FAILED ") << opt.shotPath << " cam " << state.camPos[0] << "," << state.camPos[1] << "," << state.camPos[2]
                  << " tess " << state.tessBlend << " trace_ms " << renderer.GpuTraceMs()
                  << " r " << state.readR << " dtdtau " << state.readDtdtau << " uni " << state.uniSign
                  << " ff " << state.ff.active << " sing " << state.ff.hitSingularity << " obs " << state.obsMode
                  << " vel " << state.camVel[0] << "," << state.camVel[1] << "," << state.camVel[2] << " univ " << state.ff.universe << "\n";
        exitCode = ok ? 0 : 1;
        if (!withUi) ui.EndFrame();
        return true;
    }
    
    return false;
}
