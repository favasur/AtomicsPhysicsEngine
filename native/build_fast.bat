@echo off
rem Builds the same game as build.bat, but only what has changed and side by side, with MSVC (Visual Studio 2022 or its Build Tools), the Vulkan SDK and Python 3. What to build: see tools\build.py
rem   build_fast.bat         bin\AtomicsEngine.exe, the full game
rem   build_fast.bat next    the same as bin\AtomicsNext.exe, to test it first
rem   build_fast.bat dev     bin\AtomicsDev.exe, quick, Vulkan only
rem   build_fast.bat check   looks for mistakes only
setlocal
if defined VCToolsRedistDir goto READY
set VCVARS=
for %%E in (BuildTools Community Professional Enterprise) do (
  if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" set VCVARS="%ProgramFiles(x86)%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" set VCVARS="%ProgramFiles%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS ( echo Visual Studio 2022 C++ build tools not found. & exit /b 1 )
call %VCVARS% >nul
:READY
where python >nul 2>nul || ( echo Python 3 is needed to build the shaders. & exit /b 1 )
python "%~dp0..\tools\build.py" %*
