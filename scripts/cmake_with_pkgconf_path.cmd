@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64
set "PATH=C:\Program Files\CMake\bin;%PATH%"
set PKGCONF=C:\vcpkg\installed\x64-windows\tools\pkgconf\pkgconf.exe
set PKG_CONFIG_PATH=C:\vcpkg\installed\x64-windows\lib\pkgconfig;C:\vcpkg\installed\x64-windows\debug\lib\pkgconfig;C:\vcpkg\installed\x64-windows\share\pkgconfig
echo Using PKG_CONFIG_EXECUTABLE=%PKGCONF%
echo Using PKG_CONFIG_PATH=%PKG_CONFIG_PATH%
cd /d C:\justin\LaserApp
cmake -S . -B build-msvc-qt6 -G "Visual Studio 17 2022" -A x64 -DLASERAPP_USE_LIBRSVG=ON -DPKG_CONFIG_EXECUTABLE=%PKGCONF% -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build build-msvc-qt6 --config Release
echo DONE
