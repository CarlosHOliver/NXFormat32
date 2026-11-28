@echo off
setlocal
if /i "%~1"=="x64" goto configure
if /i "%~1"=="arm64" goto configure
echo Usage: windows\build.cmd x64^|arm64
exit /b 1

:configure
set "NXFORMAT_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%I in (`"%NXFORMAT_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "NXFORMAT_VS=%%I"
if not defined NXFORMAT_VS exit /b 1
call "%NXFORMAT_VS%\Common7\Tools\VsDevCmd.bat" -no_logo -host_arch=x64 -arch=%~1
if errorlevel 1 exit /b 1

set "NXFORMAT_OUTPUT=%~dp0..\dist\native-%~1"
set "NXFORMAT_LEVEL=requireAdministrator"
if /i "%~2"=="test" set "NXFORMAT_LEVEL=asInvoker"
if /i "%~2"=="test" set "NXFORMAT_OUTPUT=%NXFORMAT_OUTPUT%-test"
if not exist "%NXFORMAT_OUTPUT%" mkdir "%NXFORMAT_OUTPUT%"
cl /nologo /std:c++20 /utf-8 /O1 /GL /MT /EHsc /W4 /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 ^
  /Fo"%NXFORMAT_OUTPUT%\main.obj" /Fe"%NXFORMAT_OUTPUT%\NXFormat32.exe" "%~dp0main.cpp" ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /LTCG /OPT:REF /OPT:ICF ^
  /MANIFESTUAC:"level='%NXFORMAT_LEVEL%' uiAccess='false'" ^
  /MANIFESTDEPENDENCY:"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'" ^
  user32.lib gdi32.lib comctl32.lib shell32.lib
exit /b %errorlevel%
