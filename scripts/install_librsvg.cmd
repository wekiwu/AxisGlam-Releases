@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64
set "PATH=C:\Program Files\CMake\bin;%PATH%"
cd /d C:\vcpkg
echo ==== install librsvg ==== 
C:\vcpkg\vcpkg.exe install librsvg:x64-windows --triplet x64-windows --recurse
echo DONE
