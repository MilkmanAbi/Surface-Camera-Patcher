@echo off
rem build.bat [arm64 ^| amd64]   arm64 goes to build\, amd64 to build\amd64\
setlocal
cd /d "%~dp0"
set ARCH=%1
if "%ARCH%"=="" set ARCH=arm64
set OUT=build
if "%ARCH%"=="amd64" set OUT=build\amd64
set VC=%ARCH%
if "%ARCH%"=="arm64" if /i not "%PROCESSOR_ARCHITECTURE%"=="ARM64" set VC=amd64_arm64
if "%ARCH%"=="amd64" if /i "%PROCESSOR_ARCHITECTURE%"=="ARM64" set VC=arm64_amd64
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" %VC% >nul 2>&1 || (echo Visual Studio C++ tools for %VC% not found & exit /b 1)
if not exist %OUT% mkdir %OUT%
set F=/nologo /std:c++20 /O2 /MT /EHsc /W3 /DNOMINMAX /DUNICODE /D_UNICODE
cl %F% /LD src\vcam.cpp /Fo:%OUT%\ /Fe:%OUT%\vcam.dll /link /DEF:src\vcam.def mfplat.lib mf.lib mfuuid.lib mfsensorgroup.lib ole32.lib advapi32.lib ksuser.lib runtimeobject.lib || exit /b 1
cl %F% tools\vcamtest.cpp /Fo:%OUT%\ /Fe:%OUT%\vcamtest.exe /link mfplat.lib mfuuid.lib mfsensorgroup.lib ole32.lib advapi32.lib || exit /b 1
rc /nologo /I src /fo %OUT%\app.res src\app.rc || exit /b 1
cl %F% /MP src\main.cpp src\core.cpp src\service.cpp src\engine.cpp src\app.cpp src\ui.cpp src\update.cpp src\theme.cpp src\log.cpp /Fo:%OUT%\ /Fe:%OUT%\SurfaceCameraPatcher.exe /link %OUT%\app.res /SUBSYSTEM:WINDOWS /MANIFEST:NO cfgmgr32.lib setupapi.lib advapi32.lib user32.lib d3d11.lib dxgi.lib d3dcompiler.lib mf.lib mfplat.lib mfreadwrite.lib mfuuid.lib mfsensorgroup.lib ole32.lib strmiids.lib ksuser.lib wtsapi32.lib userenv.lib || exit /b 1
cl %F% tools\svctest.cpp /Fo:%OUT%\ /Fe:%OUT%\svctest.exe || exit /b 1
