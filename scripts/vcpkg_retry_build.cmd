@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64
set "PATH=C:\Program Files\CMake\bin;%PATH%"
cd /d C:\vcpkg
echo ==== git pull ==== & git pull
echo ==== vcpkg update ==== & C:\vcpkg\vcpkg.exe update
echo ==== install expat ==== & C:\vcpkg\vcpkg.exe install expat:x64-windows --triplet x64-windows --recurse
echo ==== install cairo ==== & C:\vcpkg\vcpkg.exe install cairo:x64-windows --triplet x64-windows --recurse
echo DONE
