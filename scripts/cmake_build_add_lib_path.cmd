@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64
set "PATH=C:\Program Files\CMake\bin;%PATH%"
set "LIB=C:\vcpkg\installed\x64-windows\lib;%LIB%"
set "LIBPATH=C:\vcpkg\installed\x64-windows\lib;%LIBPATH%"
cd /d C:\justin\LaserApp
echo LIB=%LIB%
cmake --build build-msvc-qt6 --config Release
