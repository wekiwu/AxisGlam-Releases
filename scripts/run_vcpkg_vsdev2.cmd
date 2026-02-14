@echo off
set LOG=C:\vcpkg\logs\LaserApp\cairo-install-vsdev2.log
if not exist "C:\vcpkg\logs\LaserApp" mkdir "C:\vcpkg\logs\LaserApp"
echo --- vsdevcmd output --- > "%LOG%"
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64 >> "%LOG%" 2>&1










echo --- vcpkg exit %ERRORLEVEL% --- >> "%LOG%" 2>&1C:\vcpkg\vcpkg.exe install cairo:x64-windows --triplet x64-windows --recurse --debug --clean-after-build >> "%LOG%" 2>&1echo --- starting vcpkg install --- >> "%LOG%" 2>&1where cmake >> "%LOG%" 2>&1 || echo cmake-not-found >> "%LOG%" 2>&1echo --- where cmake (after preferring system) --- >> "%LOG%" 2>&1set "PATH=C:\Program Files\CMake\bin;%%PATH%%"where cmake >> "%LOG%" 2>&1 || echo cmake-not-found >> "%LOG%" 2>&1echo --- where cmake (before) --- >> "%LOG%" 2>&1where rc.exe >> "%LOG%" 2>&1 || echo rc-not-found >> "%LOG%" 2>&1necho --- where rc.exe --- >> "%LOG%" 2>&1