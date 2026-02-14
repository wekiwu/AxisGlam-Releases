@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64
set "PATH=C:\Program Files\CMake\bin;%PATH%"
cd /d C:\justin\LaserApp
echo ==== CMake configure (with librsvg) ====
cmake -S . -B build-msvc-qt6 -G "Visual Studio 17 2022" -A x64 -DLASERAPP_USE_LIBRSVG=ON -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
echo ==== Build ====
cmake --build build-msvc-qt6 --config Release
echo DONE
