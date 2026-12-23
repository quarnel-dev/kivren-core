@echo off
rem SPDX-License-Identifier: MPL-2.0
setlocal
set "ZIG=%~1"
set "SRC=%~2"
set "OUT=%~3"
set "ZSTD=%~dp0..\third_party\zstd\lib"

if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%" exit /b 1
pushd "%OUT%" || exit /b 1
if not exist obj mkdir obj

call "%~dp0msvc-env.cmd" || exit /b 1

rem MSVC ABI throughout. Clang must emit a tail jump for the self-unloading runtime.
"%ZIG%" cc -target x86_64-windows-msvc -x c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH -D_MT -D_DLL -I "%SRC%" -c "%SRC%\core\runtime.cpp" -o obj\runtime.obj || exit /b 1
dumpbin /disasm obj\runtime.obj > obj\runtime.asm || exit /b 1
findstr /L /c:"jmp         qword ptr [?stockShutdown" obj\runtime.asm >nul || exit /b 1

rem Build the pinned Zstandard codec, with no external codec DLL.
if not exist obj\zstd mkdir obj\zstd
cl /nologo /MP4 /O2 /MD /DZSTD_DISABLE_ASM /c /Foobj\zstd\ ^
    "%ZSTD%\common\*.c" "%ZSTD%\decompress\*.c" "%ZSTD%\compress\*.c" || exit /b 1
lib /nologo /OUT:obj\zstd.lib obj\zstd\*.obj || exit /b 1

cl /nologo /std:c++17 /EHsc /O2 /MD /DK_VFS_WITH_KMC2 /I "%ZSTD%" /c /Foobj\ ^
    "%SRC%\vfs\sgaArchive.cpp" "%SRC%\vfs\demand.cpp" "%SRC%\vfs\vfs.cpp" "%SRC%\vfs\inventory.cpp" "%SRC%\vfs\kmc2.cpp" ^
    "%SRC%\vfs\kmc2Io.cpp" "%SRC%\vfs\volumeWorker.cpp" || exit /b 1
lib /nologo /OUT:obj\K.VFS.lib obj\sgaArchive.obj obj\demand.obj obj\vfs.obj obj\inventory.obj obj\kmc2.obj obj\kmc2Io.obj obj\volumeWorker.obj || exit /b 1

cl /nologo /std:c++17 /EHsc /O2 /MD /I "%SRC%" /c "%SRC%\modules\appearance\cache.cpp" /Foobj\appearanceCache.obj || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MD /I "%SRC%" /c "%SRC%\modules\appearance\fileWatch.cpp" /Foobj\appearanceWatch.obj || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MD /I "%SRC%" /c /Foobj\ ^
    "%SRC%\core\config.cpp" "%SRC%\core\logFiles.cpp" "%SRC%\main.cpp" ^
    "%SRC%\engine\dowde\buildCheck.cpp" "%SRC%\engine\dowde\catalogueBindings.cpp" ^
    "%SRC%\engine\dowde\selectedModule.cpp" "%SRC%\engine\dowde\slotBindings.cpp" "%SRC%\modules\catalogue\fileWatch.cpp" ^
    "%SRC%\modules\search\filter.cpp" "%SRC%\modules\search\widget.cpp" ^
    "%SRC%\modules\catalogue\cache.cpp" "%SRC%\modules\preview\readAhead.cpp" ^
    "%SRC%\modules\loadingIndicator\spinner.cpp" "%SRC%\modules\preview\reveal.cpp" ^
    "%SRC%\engine\dowde\previewBindings.cpp" "%SRC%\engine\dowde\appearanceState.cpp" ^
    "%SRC%\modules\appearance\lifetime.cpp" "%SRC%\engine\dowde\appearanceBindings.cpp" ^
    "%SRC%\modules\activation\volume.cpp" "%SRC%\modules\activation\loader.cpp" ^
    "%SRC%\modules\activation\stockMount.cpp" || exit /b 1

if not exist obj\match mkdir obj\match
cl /nologo /MP4 /std:c++17 /EHsc /O2 /MD /I "%SRC%" /I "%ZSTD%" /c /Foobj\match\ ^
    "%SRC%\modules\match\source.cpp" ^
    "%SRC%\modules\match\resourceCache.cpp" ^
    "%SRC%\modules\match\modelBlocks.cpp" ^
    "%SRC%\modules\match\iconBlocks.cpp" ^
    "%SRC%\modules\match\eventPreloader.cpp" ^
    "%SRC%\modules\match\profile.cpp" ^
    "%SRC%\modules\match\session.cpp" ^
    "%SRC%\modules\match\demandLoader.cpp" ^
    "%SRC%\modules\match\runtime.cpp" ^
    "%SRC%\modules\match\telemetry.cpp" || exit /b 1
lib /nologo /OUT:obj\match.lib obj\match\source.obj obj\match\resourceCache.obj obj\match\modelBlocks.obj obj\match\iconBlocks.obj obj\match\eventPreloader.obj obj\match\profile.obj obj\match\session.obj obj\match\demandLoader.obj obj\match\runtime.obj obj\match\telemetry.obj || exit /b 1

"%ZIG%" lld-link /nologo /dll /out:Kivren.dll /def:"%SRC%\kivren.def" /implib:obj\Kivren.lib ^
    obj\appearanceBindings.obj obj\appearanceCache.obj obj\appearanceState.obj obj\appearanceWatch.obj ^
    obj\buildCheck.obj obj\cache.obj obj\catalogueBindings.obj obj\config.obj obj\volume.obj ^
    obj\fileWatch.obj obj\filter.obj obj\lifetime.obj obj\logFiles.obj obj\main.obj ^
    obj\previewBindings.obj obj\readAhead.obj obj\reveal.obj obj\runtime.obj obj\selectedModule.obj obj\slotBindings.obj ^
    obj\spinner.obj obj\loader.obj obj\widget.obj obj\stockMount.obj ^
    obj\match.lib ^
    obj\K.VFS.lib obj\zstd.lib bcrypt.lib shell32.lib user32.lib || exit /b 1

popd
exit /b 0
