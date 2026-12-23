#pragma once
#include <glad/glad.h>

struct FBO {
    GLuint fbo = 0;
    GLuint tex = 0;
    GLuint layer = 0;      // второй выход: свет компактных источников, в альфе - поверхности
    int w = 0, h = 0;
    void destroy();
    void init(int width, int height, bool twoLayers = false);
};
