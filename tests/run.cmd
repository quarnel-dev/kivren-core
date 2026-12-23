@echo off
rem SPDX-License-Identifier: MPL-2.0
setlocal
cd /d "%~dp0.."
call tools\msvc-env.cmd || exit /b 1
set "OBJ=%CD%\build\obj"
if not "%~1"=="" set "OBJ=%~f1\obj"
set "ROOT=%CD%"
if not exist "%OBJ%\match.lib" exit /b 1
if not exist "%OBJ%\..\tests" mkdir "%OBJ%\..\tests"
pushd "%OBJ%\..\tests" || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MD /I"%ROOT%\src" "%ROOT%\tests\match.cpp" "%OBJ%\match.lib" "%OBJ%\K.VFS.lib" "%OBJ%\logFiles.obj" "%OBJ%\zstd.lib" bcrypt.lib user32.lib shell32.lib || exit /b 1
match.exe || exit /b 1
popd
