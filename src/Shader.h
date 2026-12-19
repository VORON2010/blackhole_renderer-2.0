#pragma once

#include <glad/glad.h>
#include <string>

std::string readFile(const std::string& path);
GLuint compileShader(const std::string& source, GLenum type);
GLuint createProgram(const std::string& fragSource);
// программа из готовых исходников, через кэш (0 - не собралась)
GLuint createProgramCached(const std::string& vertSource, const std::string& fragSource);
