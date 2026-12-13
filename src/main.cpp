#include "Application.h"
#include <iostream>
#include <cstdio>
#include <ctime>
#include <csignal>
#include <windows.h>

// При падении пишем crash.log рядом с exe: что случилось и в каком состоянии была сцена.
static Application* g_app = nullptr;

static void WriteCrashLog(const char* what, unsigned long code, void* addr) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n > 0 && path[n - 1] != '\\') n--;
    std::snprintf(path + n, MAX_PATH - n, "crash.log");
    FILE* f = std::fopen(path, "a");
    if (!f) return;
    std::time_t t = std::time(nullptr);
    char ts[32]; std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    HMODULE mod = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &mod);
    char modName[MAX_PATH] = "?";
    if (mod) GetModuleFileNameA(mod, modName, MAX_PATH);
    std::fprintf(f, "%s  %s code=0x%08lX addr=%p module=%s+0x%llX\n", ts, what, code, addr, modName,
                 mod ? (unsigned long long)((char*)addr - (char*)mod) : 0ULL);
    if (g_app) {
        const SimulationState& s = g_app->State();
        std::fprintf(f, "  spin=%.4f q=%.4f bhSize=%.3f binary=%d cam=%.3f,%.3f,%.3f tess=%.2f interior=%d ff=%d eht=%d\n",
                     s.spin, s.q, s.bhSize, (int)s.binary, s.camPos[0], s.camPos[1], s.camPos[2],
                     s.tessBlend, s.interiorMode, (int)s.ff.active, (int)s.ehtMode);
    }
    std::fclose(f);
}

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    WriteCrashLog("exception", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void OnAbort(int) { WriteCrashLog("abort", 0, nullptr); }

int main(int argc, char** argv) {
    SetUnhandledExceptionFilter(OnCrash);
    std::signal(SIGABRT, OnAbort);
    Application app;
    g_app = &app;
    if (!app.Init(argc, argv)) {
        std::cerr << "Failed to initialize application.\n";
        return -1;
    }
    app.Run();
    return app.ExitCode();
}
