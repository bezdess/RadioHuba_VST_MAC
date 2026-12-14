@echo off
REM One-click Windows x64 build with Visual Studio 2022 and CMake.
REM Usage: scripts\build-windows.bat C:\path\to\JUCE
setlocal
set ROOT=%~dp0..
set JUCE_DIR=%~1
if "%JUCE_DIR%"=="" set JUCE_DIR=%JUCE_DIR%
if "%JUCE_DIR%"=="" (
  echo Set JUCE_DIR or pass the JUCE root as the first argument.
  exit /b 1
)
set BUILD=%ROOT%\cmake-win-vs
cmake -S "%ROOT%" -B "%BUILD%" -G "Visual Studio 17 2022" -A x64 -DJUCE_DIR="%JUCE_DIR%" -DFMRADIO_USE_FFMPEG=OFF
if errorlevel 1 exit /b 1
cmake --build "%BUILD%" --config Release --parallel
echo Windows VST3: %BUILD%\FMRadio_artefacts\Release\VST3\Radio Huba (Glinki Audio).vst3
endlocal
