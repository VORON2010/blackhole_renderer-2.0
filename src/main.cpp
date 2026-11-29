#include "Application.h"
#include <iostream>

int main(int argc, char** argv) {
    Application app;
    if (!app.Init(argc, argv)) {
        std::cerr << "Failed to initialize application.\n";
        return -1;
    }
    app.Run();
    return app.ExitCode();
}
