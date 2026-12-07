@echo off
rem Build with MinGW-w64 g++ (C++17). Output: CityBlock.exe in the project root.
cd /d "%~dp0"
g++ -std=c++17 -O2 -Wall -Ithird_party -Ithird_party/glad/include -Ithird_party/glfw-3.4.bin.WIN64/include ^
    src/main.cpp src/scene.cpp src/gl_utils.cpp third_party/glad/src/gl.c ^
    -Lthird_party/glfw-3.4.bin.WIN64/lib-mingw-w64 -lglfw3 -lgdi32 -lopengl32 -static -o CityBlock.exe
if errorlevel 1 (
    echo Build failed
    exit /b 1
)
echo Done: CityBlock.exe
