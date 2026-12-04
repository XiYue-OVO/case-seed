@echo off
setlocal enabledelayedexpansion

rem ============================================================
rem  CaseSeed Build Script  (MSVC x64 / Release)
rem  Output: <project>\out\build\CaseSeed.exe
rem
rem  Locates MSVC + Windows SDK directly (no vcvarsall / reg.exe),
rem  so it works even when registry tools are unavailable.
rem ============================================================
echo ============================================================
echo  CaseSeed Build Script  ^(MSVC x64 / Release^)
echo ============================================================

rem ---- 1. Locate Visual Studio install dir --------------------
set "VSDIR="
if exist "D:\msvc\VC\Tools\MSVC" set "VSDIR=D:\msvc"
if not defined VSDIR if defined VSINSTALLDIR (
    if exist "%VSINSTALLDIR%\VC\Tools\MSVC" set "VSDIR=%VSINSTALLDIR%"
)
if not defined VSDIR (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
    )
)
if not defined VSDIR (
    echo [ERROR] Cannot find Visual Studio with the C++ toolset.
    echo         Install VS2022, or create a D:\msvc link to the VS install dir.
    exit /b 1
)

rem ---- 2. Locate newest MSVC toolset --------------------------
set "MSVCDIR="
rem dir /b /ad lists ascending by name; keep the last one = newest version
for /f "delims=" %%v in ('dir /b /ad "!VSDIR!\VC\Tools\MSVC" 2^>nul') do (
    set "MSVCDIR=!VSDIR!\VC\Tools\MSVC\%%v"
)
if not defined MSVCDIR (
    echo [ERROR] No MSVC toolset found under: !VSDIR!\VC\Tools\MSVC
    exit /b 1
)

rem ---- 3. Locate Windows SDK ----------------------------------
set "SDKROOT="
for %%k in ("D:\Windows Kits\10" "C:\Program Files (x86)\Windows Kits\10" "C:\Program Files\Windows Kits\10") do (
    if not defined SDKROOT if exist "%%~k\Include" set "SDKROOT=%%~k"
)
if not defined SDKROOT (
    echo [ERROR] Cannot find Windows 10 SDK.
    exit /b 1
)
set "SDKVER="
rem keep the last (newest) SDK version directory
for /f "delims=" %%v in ('dir /b /ad "!SDKROOT!\Include" 2^>nul') do (
    set "SDKVER=%%v"
)
if not defined SDKVER (
    echo [ERROR] No SDK version found under: !SDKROOT!\Include
    exit /b 1
)

rem ---- 4. Set build environment -------------------------------
set "INCLUDE=!MSVCDIR!\include;!SDKROOT!\Include\!SDKVER!\ucrt;!SDKROOT!\Include\!SDKVER!\um;!SDKROOT!\Include\!SDKVER!\shared;!SDKROOT!\Include\!SDKVER!\winrt"
set "LIB=!MSVCDIR!\lib\x64;!SDKROOT!\Lib\!SDKVER!\um\x64;!SDKROOT!\Lib\!SDKVER!\ucrt\x64"
set "PATH=!MSVCDIR!\bin\Hostx64\x64;!SDKROOT!\bin\!SDKVER!\x64;!PATH!"

echo [INFO] MSVC  : !MSVCDIR!
echo [INFO] SDK   : !SDKROOT!  ^(!SDKVER!^)

rem ---- 5. Paths -----------------------------------------------
set "PROJ=%~dp0"
if "!PROJ:~-1!"=="\" set "PROJ=!PROJ:~0,-1!"
set "SRC=!PROJ!\src"
set "OUT=!PROJ!\out\build"

if not exist "!OUT!" mkdir "!OUT!"
if errorlevel 1 (
    echo [ERROR] Cannot create output directory: !OUT!
    exit /b 1
)
echo [INFO] Output: !OUT!

rem ---- 6. Resource script -------------------------------------
echo [INFO] Compiling resource script ...
rem /I src makes rc find resource.h (so IDI_APP_ICON expands to 1); /I project root finds icon.ico
rc /nologo /fo "!OUT!\resource.res" /I "!SRC!" /I "!PROJ!" "!SRC!\resource.rc"
if errorlevel 1 (
    echo [ERROR] Resource compilation failed.
    exit /b 1
)

rem ---- 7. C++ sources -----------------------------------------
echo [INFO] Compiling C++ sources ...
pushd "!OUT!"
del /q *.obj 2>nul

cl /nologo /W4 /std:c++17 /utf-8 /EHsc /O2 /MD ^
   /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /c ^
   "!SRC!\Common.cpp" ^
   "!SRC!\Config.cpp" ^
   "!SRC!\Expression.cpp" ^
   "!SRC!\Template.cpp" ^
   "!SRC!\RandomGen.cpp" ^
   "!SRC!\ProcessUtil.cpp" ^
   "!SRC!\FileDialogs.cpp" ^
   "!SRC!\Dialogs.cpp" ^
   "!SRC!\Worker.cpp" ^
   "!SRC!\D2DRender.cpp" ^
   "!SRC!\UIControls.cpp" ^
   "!SRC!\ModalDialog.cpp" ^
   "!SRC!\ZipWriter.cpp" ^
   "!SRC!\UpdateChecker.cpp" ^
   "!SRC!\AutoUpdate.cpp" ^
   "!SRC!\MainWindow.cpp" ^
   "!SRC!\main.cpp"
if errorlevel 1 (
    popd
    echo [ERROR] C++ compilation failed.
    exit /b 1
)

rem ---- 8. Link ------------------------------------------------
echo [INFO] Linking ...
link /nologo /SUBSYSTEM:WINDOWS /OUT:"!OUT!\CaseSeed.exe" ^
     *.obj resource.res ^
     shell32.lib ole32.lib oleaut32.lib comctl32.lib user32.lib gdi32.lib advapi32.lib ^
     d2d1.lib dwrite.lib imm32.lib winhttp.lib
if errorlevel 1 (
    popd
    echo [ERROR] Link failed.
    exit /b 1
)
popd

echo ============================================================
echo  BUILD OK  :  !OUT!\CaseSeed.exe
echo ============================================================
exit /b 0
