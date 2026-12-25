#include "Shader.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <filesystem>

// Кэш собранных программ: главный шейдер компилируется драйвером минуты, а готовый
// двоичный вид грузится за доли секунды. Ключ - хеш исходника и версии драйвера: при
// любой правке шейдера или новом драйвере программа собирается заново.
namespace {
uint64_t Fnv1a(const std::string& s, uint64_t h = 1469598103934665603ull) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return h;
}
std::string CachePath(const std::string& vs, const std::string& fs) {
    std::string drv;
    if (const GLubyte* v = glGetString(GL_VENDOR)) drv += (const char*)v;
    if (const GLubyte* r = glGetString(GL_RENDERER)) drv += (const char*)r;
    if (const GLubyte* v = glGetString(GL_VERSION)) drv += (const char*)v;
    uint64_t h = Fnv1a(fs, Fnv1a(vs, Fnv1a(drv)));
    char name[64];
    std::snprintf(name, sizeof(name), "%016llx.bin", (unsigned long long)h);
    return std::string("shadercache/") + name;
}
GLuint LoadCached(const std::string& path) {
    if (!GLAD_GL_ARB_get_program_binary) return 0;
    std::ifstream f(path, std::ios::binary);
    if (!f) return 0;
    GLenum fmt = 0;
    f.read((char*)&fmt, sizeof(fmt));
    std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (!f.eof() && f.fail()) return 0;
    if (data.empty()) return 0;
    GLuint prog = glCreateProgram();
    glProgramBinary(prog, fmt, data.data(), (GLsizei)data.size());
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(prog); return 0; }
    return prog;
}
void SaveCached(GLuint prog, const std::string& path) {
    if (!GLAD_GL_ARB_get_program_binary) return;
    GLint ok = 0, len = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    glGetProgramiv(prog, GL_PROGRAM_BINARY_LENGTH, &len);
    if (!ok || len <= 0) return;
    std::vector<char> data(len);
    GLenum fmt = 0;
    glGetProgramBinary(prog, len, nullptr, &fmt, data.data());
    std::error_code ec;
    std::filesystem::create_directories("shadercache", ec);
    std::ofstream f(path, std::ios::binary);
    if (!f) return;
    f.write((const char*)&fmt, sizeof(fmt));
    f.write(data.data(), len);
}
}

std::string readFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return "";
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

std::string readAsset(const std::string& name) {
    std::string code = readFile("assets/" + name);
    if (code.empty()) code = readFile("../assets/" + name);
    if (code.empty()) std::cerr << "asset not found: " << name << "\n";
    static const std::string tag = "//@include ";
    for (size_t at = 0; (at = code.find(tag, at)) != std::string::npos;) {
        size_t a = at + tag.size(), e = a;
        while (e < code.size() && code[e] != '\r' && code[e] != '\n') e++;
        code.replace(at, e - at, readAsset(code.substr(a, e - a)));
    }
    return code;
}

GLuint compileShader(const std::string& source, GLenum type) {
    GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[8192];
        glGetShaderInfoLog(shader, 8192, nullptr, infoLog);
        std::cerr << "Shader compilation failed! " << (type == GL_VERTEX_SHADER ? "VERT" : "FRAG") << "\n" << infoLog << "\n";
    }
    return shader;
}

GLuint createProgram(const std::string& fragSource) {
    PendingProgram p = beginProgram(fragSource);
    return finishProgram(p);
}

PendingProgram beginProgram(const std::string& fragSource) {
    PendingProgram p;
    std::string vertexSource = "#version 330 core\n"
        "layout (location = 0) in vec2 aPos;\n"
        "void main() { gl_Position = vec4(aPos.x, aPos.y, 0.0, 1.0); }\n";
    
    std::string shadertoyPrefix = "#version 330 core\n"
        "layout(location = 0) out vec4 FragColor;\n"
        "layout(location = 1) out vec4 FragLayer;\n"
        "vec4 gLayer = vec4(0.0);\n"
        "uniform vec3 iResolution;\n"
        "uniform float iTime;\n"
        "uniform float iTimeDelta;\n"
        "uniform int iFrame;\n"
        "uniform int g_bSampleGrid;\n"
        "uniform vec4 iMouse;\n"
        "uniform sampler2D iChannel0;\n"
        "uniform sampler2D iChannel1;\n"
        "uniform sampler2D iChannel2;\n"
        "uniform sampler2D iChannel3;\n"
        "uniform vec3 iChannelResolution[4];\n"
        "uniform float g_iBlackHoleMassSol;\n"
        "uniform float g_iSpin;\n"
        "uniform float g_iQ;\n"
        "uniform float g_iAccretionRate;\n"
        "uniform float g_iBrightmut;\n"
        "uniform float g_iDarkmut;\n"
        "uniform float g_iReddening;\n"
        "uniform float g_iSaturation;\n"
        "uniform float g_iJetBrightmut;\n"
        "uniform float g_jetLength;\n"
        "uniform float g_jetWidth;\n" "uniform float g_diskThick;\n"
        "uniform float g_iQuality;\n"
        "uniform float g_iOuterRadiusRs;\n"
        "uniform float g_iBhSize;\n"
        "uniform float g_diskRotSpeed;\n"
        "uniform int g_diskMode;\n"
        "uniform float g_diskPhase;\n"
        "uniform int g_jetMode;\n"
        "uniform vec4 g_filmA;\n"
        "uniform vec4 g_filmB;\n"
        "uniform int g_showBackground;\n"
        "uniform float g_stopBackground;\n"
        "uniform vec3 g_iDiskColor;\n"
        "uniform float g_moveSpeed;\n"
        "uniform float g_chromAb;\n"
        "uniform int g_thermalMode;\n"
        "uniform int g_telescopeMode;\n"
        "uniform int g_viewMode;\n"
        "uniform vec4 g_shellA;\n"
        "uniform vec4 g_shellB;\n"
        "uniform vec4 g_shellC;\n"
        "uniform int g_hubbleSho;\n"
        "uniform int g_pixelateMode;\n"
        "uniform int g_binary;\n"
        "uniform float g_bh2Mass;\n"
        "uniform vec3 g_bh2Pos;\n"
        "uniform vec3 g_bh2Vel;\n"
        "uniform vec3 g_bh1Pos;\n"
        "uniform float g_bh2Spin;\n"
        "uniform float g_bh2Isco;\n"
        "uniform float g_bh2Horizon;\n"
        "uniform int g_bh2Disk;\n"
        "uniform float g_bh2DiskOuter;\n"
        "uniform int g_bh2Jets;\n"
        "uniform int g_interior;\n"
        "uniform int g_fracDims;\n"
        "uniform float g_camMoving;\n"
        "uniform vec3 g_accum;\n"
        "uniform int g_helixKnots;\n"
        "uniform float g_dopplerColor;\n"
        "uniform vec3 g_bh2Tint;\n"
        "uniform int g_starOn;\n"
        "uniform vec4 g_starA;\n"
        "uniform vec4 g_starB;\n"
        "uniform vec4 g_starC;\n"
        "uniform vec4 g_starD;\n"
        "uniform vec4 g_streamP[32];\n"
        "uniform vec4 g_streamV[32];\n"
        "uniform vec4 g_streamC;\n"
        "uniform vec4 g_starHot;\n"
        "uniform vec4 g_spiral;\n"
        "uniform vec4 g_spiral2;\n"
        "uniform int g_spiralOn;\n"
        "uniform int g_tdeOn;\n"
        "uniform vec4 g_tdeStar;\n"
        "uniform vec4 g_tdeAxis;\n"
        "uniform vec4 g_tdeStarVel;\n"
        "uniform vec4 g_tdeMisc;\n"
        "uniform sampler2D g_tdeTex;\n"
        "uniform vec4 g_tdeSup[8];\n"
        "uniform float g_tdeRing[32];\n"
        "uniform float g_tdeRingT[32];\n"
        "uniform vec4 g_tdeRingP;\n"
        "uniform float g_tessBlend;\n"
        "uniform float g_tessTime;\n"
        "uniform float g_tessTwist;\n"
        "uniform int g_tessDims;\n"
        "uniform vec3 g_tessU[10];\n"
        "uniform float g_tessO[10];\n"
        "uniform sampler3D g_noise3D;\n"
        "uniform sampler3D g_gnoise;\n"
        "uniform int g_obsMode;\n"
        "uniform int g_grid;\n"
        "uniform int g_bodyN;\n"
        "uniform vec4 g_bodyP[24];\n"
        "uniform vec4 g_bodyM[24];\n"
        "uniform vec4 g_bodyS[24];\n"
        "uniform vec4 g_bodyG[24];\n"
        "uniform vec4 g_bodyV[24];\n"
        "uniform vec4 g_bodyF[24];\n"
        "uniform vec4 g_bodyX[24];\n"
        "uniform vec4 g_bodyY[24];\n"
        "uniform vec4 g_bodyO[24];\n"
        "uniform vec4 g_bodyE[24];\n"
        "uniform vec4 g_bodyC[24];\n"
        "uniform vec4 g_bodyK[24];\n"
        "uniform vec4 g_bodyA[24];\n"
        "uniform vec4 g_bodyH[24];\n"
        "uniform vec4 g_bodyR[24];\n"
        "uniform sampler2DArray g_bakeAlb;\n"
        "uniform sampler2DArray g_bakeRel;\n"
        "uniform int g_orbits;\n"
        "uniform vec3 g_originShift;\n"
        "uniform float g_exposure;\n"
        "uniform sampler2DArray g_earth;\n"
        "uniform sampler2DArray g_planets;\n"
        "uniform sampler2DArray g_relief;\n"
        "uniform sampler2DArray g_moons;\n"
        "uniform float g_atmGlow;\n"
        "uniform float g_plasma;\n"
        "uniform vec4 g_belt;\n"
        "uniform sampler2D g_sunMap;\n"
        "uniform float g_bhOn;\n"
        "uniform float g_bloomK;\n"
        "uniform vec4 g_sheet;\n"
        "uniform vec4 g_sheetC;\n"
        "uniform vec4 g_sheetS[2];\n"
        "uniform float g_gwAmpR;\n"
        "uniform vec2 g_viewOffset;\n"
        "uniform int g_ehtMode;\n"
        "uniform float g_ehtSigmaPx;\n"
        "uniform float g_gwPhase;\n"
        "uniform float g_gwOmega;\n"
        "uniform vec4 g_gw2A;\n"
        "uniform vec4 g_gw2B;\n"
        "uniform vec4 g_gw2C;\n"
        "uniform vec4 g_gwHA[64];\n"
        "uniform vec4 g_gwHP[64];\n"
        "uniform vec3 g_camVel;\n"
        "uniform int g_forcePosOnly;\n"
        "uniform float g_fovDeg;\n"
        "uniform float g_setUniSign;\n"
        "uniform sampler2D g_sky;\n"
        "uniform sampler2DArray g_snaps;\n"
        "uniform int g_snapCount;\n"
        "uniform int g_skyMode;\n"
        "uniform int g_cmb;\n"
        "uniform float g_skyExposure;\n"
        "uniform int g_turbo;\n"
        "uniform float g_reliefK;\n"
        "uniform float g_skySeed;\n"
        "uniform float g_skyPlace;\n"
        "uniform float g_skyOut;\n"
        "uniform sampler2D g_layerTex;\n"
        "uniform int g_bodyLens;\n"
        "uniform int g_layerShow;\n"
        "uniform sampler2DArray g_galTex;\n"
        "uniform sampler2DArray g_diskTex;\n"
        "uniform samplerCube g_deepSky;\n"
        "uniform int g_skyDeep;\n"
        "uniform sampler2DArray g_giants;\n"
        "uniform sampler3D g_dsVol;\n"
        "uniform sampler3D g_hiVol;\n"
        "uniform vec4 g_hiC;\n"
        "uniform int g_dsVolN;\n"
        "uniform float g_dsVolD;\n"
        "uniform int g_galN;\n"
        "uniform int g_volN;\n"
        "vec3 g_volRight = vec3(1.0, 0.0, 0.0);\n"
        "vec3 g_volUp = vec3(0.0, 1.0, 0.0);\n"
        "uniform vec4 g_vol[48];\n"
        "uniform vec4 g_volA[48];\n"
        "uniform vec4 g_volB[48];\n"
        "uniform mat3 g_skyRot;\n"
        "#define iBlackHoleMassSol g_iBlackHoleMassSol\n"
        "#define iSpin g_iSpin\n"
        "#define iQ g_iQ\n"
        "#define iAccretionRate g_iAccretionRate\n"
        "#define iBrightmut g_iBrightmut\n"
        "#define iDarkmut g_iDarkmut\n"
        "#define iReddening g_iReddening\n"
        "#define iSaturation g_iSaturation\n"
        "#define iJetBrightmut g_iJetBrightmut\n"
        "#define iJetLength g_jetLength\n"
        "#define iJetWidth g_jetWidth\n"
        "#define iQuality g_iQuality\n"
        "#define iOuterRadiusRs g_iOuterRadiusRs\n"
        "#define iBhSize g_iBhSize\n"
        "#define iObserverMode g_obsMode\n"
        "#define iGrid (g_grid == 3 ? 1 : 0)\n"
        "#define iCameraVelocity g_camVel\n";
    
    std::string fullFrag = shadertoyPrefix + fragSource + "\nvoid main() { mainImage(FragColor, gl_FragCoord.xy - g_viewOffset); FragLayer = gLayer; }\n";

    p.cache = CachePath(vertexSource, fullFrag);
    if ((p.prog = LoadCached(p.cache))) { p.cached = true; return p; }

    // состояние сборки здесь не спрашиваем: любой вопрос заставил бы ждать её конца
    auto start = [](const std::string& src, GLenum type) {
        GLuint s = glCreateShader(type);
        const char* c = src.c_str();
        glShaderSource(s, 1, &c, nullptr);
        glCompileShader(s);
        return s;
    };
    p.vs = start(vertexSource, GL_VERTEX_SHADER);
    p.fs = start(fullFrag, GL_FRAGMENT_SHADER);
    p.prog = glCreateProgram();
    glAttachShader(p.prog, p.vs);
    glAttachShader(p.prog, p.fs);
    if (GLAD_GL_ARB_get_program_binary) glProgramParameteri(p.prog, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    glLinkProgram(p.prog);
    return p;
}

bool programReady(const PendingProgram& p) {
    if (p.cached || !(GLAD_GL_KHR_parallel_shader_compile || GLAD_GL_ARB_parallel_shader_compile)) return true;
    GLint done = 0;
    glGetProgramiv(p.prog, GL_COMPLETION_STATUS_KHR, &done);
    return done != 0;
}

GLuint finishProgram(PendingProgram& p) {
    if (p.cached) return p.prog;
    char infoLog[8192] = "";
    for (GLuint s : {p.vs, p.fs}) {
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (ok) continue;
        glGetShaderInfoLog(s, 8192, nullptr, infoLog);
        std::cerr << "Shader compilation failed! " << (s == p.vs ? "VERT" : "FRAG") << "\n" << infoLog << "\n";
    }
    GLint linked = 0;
    glGetProgramiv(p.prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        glGetProgramInfoLog(p.prog, 8192, nullptr, infoLog);
        std::cerr << "Shader link failed!\n" << infoLog << "\n";
    }
    SaveCached(p.prog, p.cache);
    glDeleteShader(p.vs);
    glDeleteShader(p.fs);
    if (!linked) { glDeleteProgram(p.prog); p.prog = 0; }
    return p.prog;
}

GLuint createProgramCached(const std::string& vertSource, const std::string& fragSource) {
    std::string cache = CachePath(vertSource, fragSource);
    if (GLuint cached = LoadCached(cache)) return cached;
    GLuint vs = compileShader(vertSource, GL_VERTEX_SHADER);
    GLuint fs = compileShader(fragSource, GL_FRAGMENT_SHADER);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs); glAttachShader(prog, fs);
    if (GLAD_GL_ARB_get_program_binary) glProgramParameteri(prog, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    glLinkProgram(prog);
    glDeleteShader(vs); glDeleteShader(fs);
    GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(prog); return 0; }
    SaveCached(prog, cache);
    return prog;
}
