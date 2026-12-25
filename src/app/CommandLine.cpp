#include "CommandLine.h"
#include "Bodies.h"
#include <iostream>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <cctype>
#include <algorithm>

bool CommandLine::Parse3(const char* s, float out[3]) {
    return s && std::sscanf(s, "%f,%f,%f", &out[0], &out[1], &out[2]) == 3;
}

bool CommandLine::Set(const char* kv) {
    const char* eq = std::strchr(kv, '=');
    if (!eq) return false;
    std::string k(kv, eq - kv);
    float v = (float)std::atof(eq + 1);
    struct F { const char* name; float* p; };
    F fs[] = {
        {"spin", &state.spin}, {"q", &state.q}, {"acc", &state.accretionRate},
        {"bright", &state.brightmut}, {"dark", &state.darkmut}, {"jet", &state.jetBrightmut},
        {"radius", &state.outerRadiusRs}, {"thick", &state.diskThick}, {"size", &state.bhSize}, {"rot", &state.diskRotSpeed},
        {"quality", &state.quality}, {"bh2mass", &state.bh2Mass}, {"bh2dist", &state.bh2Dist},
        {"bh2disk", &state.bh2DiskOuter}, {"bh2spin", &state.bh2Spin}, {"gwboost", &state.gwBoost}, {"orbit", &state.orbitSpeed}, {"phase", &state.bh2Phase},
        {"skyexp", &state.skyExposure}, {"ffspeed", &state.ffSpeed}, {"fftime", &state.ffTimeScale}, {"skyyaw", &state.skyYaw},
        {"stardist", &state.starDist}, {"starq", &state.starQ}, {"starfill", &state.starFill},
        {"starbright", &state.starBright}, {"starorbit", &state.starOrbitSpeed}, {"starphase", &state.starPhase}, {"starlife", &state.starLife},
        {"startime", &state.starTime}, {"tdeskip", &state.tdeSkip}, {"tdespeed", &state.tdeSpeed}, {"tdeincl", &state.tdeIncl}, {"tdeomega", &state.tdeOmega}, {"tdebeta", &state.tdeBeta}, {"tdestar", &state.tdeStarR}, {"tdecirc", &state.tdeCirc}, {"spiral", &state.spiralLeft}, {"feed", &state.feed}, {"dcr", &state.diskColor[0]}, {"dcg", &state.diskColor[1]}, {"dcb", &state.diskColor[2]}, {"redden", &state.reddening}, {"sat", &state.saturation}, {"consumespeed", &state.starConsumeSpeed},
        {"filmwarm", &state.film.warm}, {"filmhaze", &state.film.haze}, {"filmthick", &state.film.thick}, {"filmragged", &state.film.ragged},
        {"filminner", &state.film.inner}, {"filmouter", &state.film.outer}, {"filmsky", &state.film.sky}, {"filmbloom", &state.film.bloom},
        {"twist", &state.tessTwist}, {"blend", &state.tessBlend}, {"tesstime", &state.tessTime}, {"time", &opt.startTime},
    };
    for (auto& f : fs) if (k == f.name) { *f.p = v; return true; }
    if (k == "ringview" || k == "beltview") { state.sceneViewRequest = k == "ringview" ? 1 : 2; opt.ringBody = (int)v; return true; }
    if (k == "atm") { state.atmGlow = v; return true; }
    if (k == "plasma") { state.plasmaSpeed = v; return true; }
    if (k == "scene") { SetDiskMode(state, (int)v); return true; }      // вид диска вместе с его сценой, как из панели
    if (k == "diskmode") { state.diskMode = (int)v; return true; }
    if (k == "binary") { state.binary = v > 0.5f; return true; }
    if (k == "bh2jets") { state.bh2Jets = v > 0.5f; return true; }
    if (k == "inspiral") { state.inspiral = v > 0.5f; return true; }
    if (k == "enter") { opt.enterAtFrame = (int)v; return true; }
    if (k == "holdw") { opt.holdKeyFrom = (int)v; return true; }
    if (k == "snapint") { state.snapInterval = v; return true; }
    if (k == "reset") { state.resetRequest = v > 0.5f; return true; }
    if (k == "grid") { state.gridMode = (int)v; return true; }
    if (k == "eht") { state.ehtMode = v > 0.5f; return true; }
    if (k == "tde") { state.tdeOn = v > 0.5f; state.tdeRequest = state.tdeOn; return true; }
    if (k == "tdeview") { state.tdeViewRequest = v > 0.5f; return true; }
    if (k == "tdefollow") { state.tdeFollow = v > 0.5f; return true; }
    if (k == "autoq") { state.autoQuality = v > 0.5f; return true; }
    if (k == "startemp") { state.starTemp = v; state.starRandomColor = false; return true; }
    if (k == "place") { state.placeClick = (int)v; return true; }
    if (k == "tab") { state.openTab = (int)v; return true; }
    if (k == "turbo") { state.turbo = v > 0.5f; return true; }
    if (k == "fps") { state.fpsCap = (int)v; return true; }
    if (k == "fpsidle") { state.fpsIdle = (int)v; return true; }
    if (k == "relief") { state.reliefK = v; return true; }
    if (k == "vol") { state.skyVolumes = v > 0.5f; return true; }
    if (k == "catrim") { state.catRim = v > 0.5f; return true; }
    if (k == "knots") { state.helixKnots = v > 0.5f; return true; }
    if (k == "photos") { state.skyPhotos = v > 0.5f; return true; }
    if (k == "fps") { state.targetFps = v; return true; }
    if (k == "res") {   // высота кадра рендера; 0 - авто
        state.resPreset = v > 0.5f ? 6 : 0; state.resHeight = (int)v;
        if (state.resPreset == 0) { state.autoQuality = true; state.renderScale = 1.0f; }
        return true;
    }
    if (k == "star") { state.starOn = v > 0.5f; return true; }
    if (k == "consume") { state.starConsume = v > 0.5f; return true; }
    if (k == "starview") { state.starViewRequest = v > 0.5f; return true; }
    if (k == "tdemode") { state.tdeMode = (int)v; return true; }
    if (k == "static") { state.staticEatRequest = v > 0.5f; return true; }
    if (k == "starstatic") { state.starStatic = v > 0.5f; return true; }
    if (k == "binview") { state.binViewRequest = v > 0.5f; return true; }
    if (k == "doppler") { state.dopplerColor = v > 0.0f; if (v > 0.0f) state.dopplerStrength = v; return true; }
    if (k == "interior") { state.interiorMode = (int)v; return true; }
    if (k == "m87view") { state.ehtViewRequest = v > 0.5f; return true; }
    if (k == "ehtroll") { state.ehtRoll = v; return true; }
    if (k == "freefall") { state.ffRequest = v > 1.5f ? 2 : (v > 0.5f ? 1 : 0); return true; }
    if (k == "map") { state.showMap = v > 0.5f; return true; }
    if (k == "singmap") { state.showSingMap = v > 0.5f; return true; }
    if (k == "panel") { state.showSettings = v > 0.5f; return true; }
    if (k == "dims") { state.tessDims = (int)v; return true; }
    if (k == "fdims") { state.fracDims = (int)v; return true; }
    if (k == "asyncvar") { opt.asyncVariants = v > 0.5f; return true; }
    if (k == "jetmode") { state.jetMode = (int)v; return true; }
    if (k == "life") { state.life.on = v >= 0.0f; state.life.phase = v; state.life.play = false; state.life.place = true; state.diskSnap = true; return true; }
    if (k == "disk") { state.diskOn = v > 0.5f; state.diskSnap = true; return true; }
    if (k == "jets") { state.jetsOn = v > 0.5f; state.diskSnap = true; return true; }
    if (k == "eat") { state.diskOn = false; state.diskSnap = false; state.meal = state.diskLevel = state.jetLevel = 0.0f; state.feedRequest = v > 0.5f; return true; }   // голодная дыра, и сразу обед
    if (k == "meal") { state.meal = v; return true; }
    if (k == "lifemass") { state.life.mass = v; return true; }
    if (k == "liferot") { state.life.rot = v; return true; }
    if (k == "lifefeed") { state.life.awake = v > 0.5f; state.diskSnap = true; return true; }
    if (k == "lifeplay") { state.life.play = v > 0.5f; return true; }
    if (k == "scope") { state.viewMode = (int)v; return true; }
    if (k == "sho") { state.hubbleSho = v > 0.5f; return true; }
    if (k == "variants") { state.variants = v > 0.5f; return true; }
    if (k == "sky") { state.skyMode = (int)v; return true; }
    if (k == "skyseed") { state.skySeed = (int)v; return true; }
    if (k == "fov") { state.fovDeg = v; return true; }
    if (k == "around") { state.teleportOrbit = v; return true; }
    if (k == "near") { state.teleportNear = v; return true; }
    if (k == "bodylens") { state.bodyLens = v > 0.5f; return true; }
    if (k == "layer") { state.layerShow = (int)v; return true; }
    if (k == "fly") { state.flyRequest = (int)v; state.skyObject = (int)v; return true; }
    if (k == "flyat") { state.flyHold = v; return true; }
    if (k == "goto") { state.teleportRequest = (int)v; state.skyObject = (int)v; return true; }
    // юлианская дата для Солнечной системы (ставить до bodies=4)
    if (k == "name") { state.nameShow = v > 0.5f; return true; }
    if (k == "bakeall") { state.bakeAll = v != 0; return true; }
    if (k == "jd") { state.jd = v; return true; }
    if (k == "bg") { state.showBackground = v > 0.5f; return true; }
    if (k == "bodies") {
        bodies::Preset(state, (int)v);
        // список тел - для тестов из командной строки (номер для bodyview)
        for (int i = 0; i < (int)state.bodies.size(); i++) {
            const Body& b = state.bodies[i];
            std::cerr << i << " " << b.name << " look " << b.look << " teq " << (int)b.teqBake << " R " << b.radius * 1000.0f << " km\n";
        }
        return true;
    }
    if (k == "bodyadd") { state.bodyAddRequest = (int)v; return true; }
    if (k == "bodyview") { state.bodyViewRequest = (int)v; return true; }
    if (k == "bh") { state.bhOn = v > 0.5f; return true; }
    if (k == "bodyspeed") { state.bodiesSpeed = v; return true; }
    if (k == "bodypause") { state.bodiesPause = v > 0.5f; return true; }
    if (k == "sheety") { state.sheetY = v; return true; }
    if (k == "sheetdepth") { state.sheetDepth = v; return true; }
    if (k == "sheetstep") { state.sheetStep = v; return true; }
    if (k == "sheetbright") { state.sheetBright = v; return true; }
    if (k == "mapyaw") { state.mapYaw = v; state.mapFollow = false; return true; }
    if (k == "mappitch") { state.mapPitch = v; return true; }
    if (k == "warp") { state.timeWarp = v; return true; }
    if (k == "slow") { state.pulsarSlow = v; return true; }
    if (k == "orbits") { state.showOrbits = v > 0.5f; return true; }
    if (k == "follow") { state.followBody = (int)v; return true; }
    if (k == "expo") { state.exposureBias = v; return true; }
    if (k == "autoexpo") { state.autoExposure = v > 0.5f; return true; }
    if (k == "seed") { state.addSeed = (int)v; return true; }
    if (k == "addmass") { state.addMass = v; return true; }
    if (k == "addunit") { state.addMassUnit = (int)v; return true; }
    if (k == "adddist") { state.addDist = v; return true; }
    if (k == "addbymass") { state.bodyAddByMass = v > 0.5f; return true; }
    if (k == "viewphase") { opt.viewPhase = v; return true; }
    if (k == "viewdist") { opt.viewDist = v; return true; }
    if (k == "viewup") { opt.viewUp = v; return true; }
    if (k == "viewaim") { opt.viewAim = v; return true; }        // на сколько радиусов поднять прицел: вид на горизонт с низкой орбиты
    if (k == "lookat") { opt.lookAt = (int)v; return true; }
    if (k == "gw") { state.gwShow = v > 0.5f; return true; }
    if (k == "gwsheet") { state.gwSheet = v; return true; }
    if (k == "gwboost") { state.gwVisBoost = v; return true; }
    if (k.compare(0, 4, "body") == 0 && k.size() > 5 && std::isdigit((unsigned char)k[4]) && k.find('.') != std::string::npos) return SetBody(k, v);
    std::cerr << "unknown --set key: " << k << "\n";
    return false;
}

bool CommandLine::SetBody(const std::string& k, float v) {
    // body0.radius=... - поле тела по номеру (для тестов)
    size_t dot = k.find('.');
    int i = std::atoi(k.substr(4, dot - 4).c_str());
    if (i >= (int)state.bodies.size()) return false;
    Body& b = state.bodies[i];
    std::string f = k.substr(dot + 1);
    if (f == "x" || f == "y" || f == "z") { b.pos[f[0] - 'x'] = v; return true; }
    struct BF { const char* name; float* p; } bf[] = {
        {"mass", &b.mass}, {"radius", &b.radius}, {"temp", &b.temp}, {"bright", &b.bright}, {"period", &b.period},
        {"mag", &b.magTilt}, {"tilt", &b.axisTilt}, {"yaw", &b.axisYaw}, {"beam", &b.beamLen}, {"beamw", &b.beamWidth},
        {"bend", &b.bend}, {"magneto", &b.magneto}, {"nebula", &b.nebula}, {"corona", &b.corona}, {"phase", &b.rotPhase},
    };
    for (auto& e : bf) if (f == e.name) { *e.p = v; return true; }
    if (f == "look") { b.look = (int)v; return true; }
    return false;
}

bool CommandLine::LoadViews(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        ShotView v{};
        char out[512];
        int used = 0;
        if (std::sscanf(line, "%511s %f %f %f %f %f %f %f%n", out, &v.p[0], &v.p[1], &v.p[2], &v.l[0], &v.l[1], &v.l[2], &v.fov, &used) < 8) continue;
        v.out = out;
        char kv[256];
        const char* rest = line + used;
        int adv = 0;
        while (std::sscanf(rest, "%255s%n", kv, &adv) == 1) { v.sets.push_back(kv); rest += adv; }
        opt.views.push_back(v);
    }
    std::fclose(f);
    return !opt.views.empty();
}

bool CommandLine::Parse(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        const char* n = (i + 1 < argc) ? argv[i + 1] : nullptr;
        if (!std::strcmp(a, "--shot") && n) { opt.shotPath = n; i++; }
        else if (!std::strcmp(a, "--frames") && n) { opt.shotFrames = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--autoq-test")) opt.autoqTest = true;
        else if (!std::strcmp(a, "--size") && n) { std::sscanf(n, "%dx%d", &state.windowWidth, &state.windowHeight); i++; }
        else if (!std::strcmp(a, "--pos") && n) { opt.shotCam = Parse3(n, opt.shotPos); i++; }
        else if (!std::strcmp(a, "--look") && n) { Parse3(n, opt.shotTarget); opt.shotCam = true; i++; }
        else if (!std::strcmp(a, "--set") && n) { if (!std::strncmp(n, "panel=", 6)) opt.panelArg = true; Set(n); i++; }
        else if (!std::strcmp(a, "--binary")) { state.binary = true; }
        else if (!std::strcmp(a, "--tess")) { state.tessForce = true; }
        else if (!std::strcmp(a, "--seq") && n) { opt.seqDir = n; i++; }
        else if (!std::strcmp(a, "--fps") && n) { opt.seqFps = std::fmax((float)std::atof(n), 1.0f); i++; }
        else if (!std::strcmp(a, "--accum") && n) { opt.seqAccum = (std::max)(std::atoi(n), 1); i++; }
        else if (!std::strcmp(a, "--warm") && n) { opt.seqWarm = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gallery") && n) { opt.galleryDir = n; i++; }
        else if (!std::strcmp(a, "--views") && n) { if (!LoadViews(n)) std::cerr << "bad views " << n << "\n"; i++; }
        else if (!std::strcmp(a, "--quiet") && n) { opt.quietMs = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--hold") && n) { opt.viewHold = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gn") && n) { opt.galleryN = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--gseed") && n) { opt.gallerySeed = std::atoi(n); i++; }
        else if (!std::strcmp(a, "--campath") && n) { if (!cam.LoadPath(n)) std::cerr << "bad campath " << n << "\n"; i++; }
        else { std::cerr << "unknown arg: " << a << "\n"; }
    }
    if (!opt.galleryDir.empty()) { opt.shotPath = opt.galleryDir + "/last.png"; opt.shotFrames = 1 << 30; }
    if (!opt.views.empty()) { opt.shotPath = opt.views.back().out; opt.shotFrames = 1 << 30; }
    if (!opt.seqDir.empty()) {
        // --frames для последовательности - сколько кадров записать (без разгона)
        if (opt.shotPath.empty()) opt.shotPath = opt.seqDir + "/last.jpg";
        opt.shotFrames = opt.shotFrames * opt.seqAccum + opt.seqWarm;
    }
    return true;
}
