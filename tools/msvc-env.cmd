@echo off
rem SPDX-License-Identifier: MPL-2.0
if /I "%VSCMD_ARG_TGT_ARCH%"=="x64" if defined VCToolsInstallDir exit /b 0

set "_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%_VSWHERE%" (
    echo Visual Studio Installer not found. Use an x64 Developer Command Prompt.
    exit /b 1
)

set "_VCVARS="
for /f "usebackq delims=" %%I in (`"%_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "_VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
if not defined _VCVARS (
    echo MSVC x64 build tools not found.
    exit /b 1
)
call "%_VCVARS%" >nul
exit /b %errorlevel%
