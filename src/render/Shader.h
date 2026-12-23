#pragma once

#include <glad/glad.h>
#include <string>

std::string readFile(const std::string& path);
// файл из assets (рядом с программой или на уровень выше); строки //@include имя.glsl внутри
// заменяются содержимым файлов
std::string readAsset(const std::string& name);
GLuint compileShader(const std::string& source, GLenum type);
GLuint createProgram(const std::string& fragSource);
// то же в фоне: начать сборку, спросить о готовности, забрать (0 - не собралась)
struct PendingProgram { GLuint prog = 0, vs = 0, fs = 0; std::string cache; bool cached = false; };
PendingProgram beginProgram(const std::string& fragSource);
bool programReady(const PendingProgram& p);
GLuint finishProgram(PendingProgram& p);
// программа из готовых исходников, через кэш (0 - не собралась)
GLuint createProgramCached(const std::string& vertSource, const std::string& fragSource);
