@echo off
set LOG=C:\vcpkg\logs\LaserApp\cairo-install-vsdev3-%RANDOM%.log
if not exist "C:\vcpkg\logs\LaserApp" mkdir "C:\vcpkg\logs\LaserApp"
echo --- vsdevcmd output --- > "%LOG%"
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64 >> "%LOG%" 2>&1
echo --- where rc.exe --- >> "%LOG%" 2>&1
where rc.exe >> "%LOG%" 2>&1 || echo rc-not-found >> "%LOG%" 2>&1
echo --- where cmake (before) --- >> "%LOG%" 2>&1
where cmake >> "%LOG%" 2>&1 || echo cmake-not-found >> "%LOG%" 2>&1
set "PATH=C:\Program Files\CMake\bin;%%PATH%%"
echo --- where cmake (after preferring system) --- >> "%LOG%" 2>&1
where cmake >> "%LOG%" 2>&1 || echo cmake-not-found >> "%LOG%" 2>&1
echo --- starting vcpkg install --- >> "%LOG%" 2>&1
C:\vcpkg\vcpkg.exe install cairo:x64-windows --triplet x64-windows --recurse --debug --clean-after-build >> "%LOG%" 2>&1
echo --- vcpkg exit %ERRORLEVEL% --- >> "%LOG%" 2>&1
