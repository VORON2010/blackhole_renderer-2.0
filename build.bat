@echo off
set CMAKE="C:\Program Files\JetBrains\CLion 2025.3.2\bin\cmake\win\x64\bin\cmake.exe"
if not exist build\blackhole2_0.sln %CMAKE% -S . -B build -G "Visual Studio 17 2022" -A x64
start /b /belownormal /wait "" %CMAKE% --build build --config Release --parallel 3
