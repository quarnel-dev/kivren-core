param([string]$Zig = 'zig')

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$src = Join-Path $root 'src'
$out = Join-Path $root 'build'
$sources = @(
    'core\config.cpp'
    'core\logFiles.cpp'
    'core\runtime.cpp'
    'main.cpp'
    'engine\dowde\buildCheck.cpp'
    'engine\dowde\catalogueBindings.cpp'
    'engine\dowde\selectedModule.cpp'
    'modules\catalogue\fileWatch.cpp'
    'modules\search\filter.cpp'
    'modules\search\widget.cpp'
    'modules\catalogue\cache.cpp'
    'modules\preview\readAhead.cpp'
    'modules\activation\readAhead.cpp'
    'modules\activation\options.cpp'
    'modules\activation\readQueue.cpp'
    'modules\loadingIndicator\spinner.cpp'
    'modules\preview\reveal.cpp'
    'engine\dowde\previewBindings.cpp'
    'engine\dowde\appearanceState.cpp'
    'modules\appearance\lifetime.cpp'
    'modules\appearance\cache.cpp'
    'modules\appearance\fileWatch.cpp'
    'engine\dowde\appearanceBindings.cpp'
) | ForEach-Object { Join-Path $src $_ }

New-Item -ItemType Directory -Path $out -Force | Out-Null
& $Zig c++ -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -Wno-cast-function-type-mismatch `
    -fno-exceptions -fno-rtti -shared -s -I $src @sources "$src\kivren.def" -lkernel32 -lshell32 -o "$out\Kivren.dll"
if ($LASTEXITCODE -ne 0) { throw "Zig exited with $LASTEXITCODE" }
Get-FileHash -LiteralPath "$out\Kivren.dll"
