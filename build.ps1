# SPDX-License-Identifier: MPL-2.0

param([string]$Zig = 'zig', [string]$OutputDirectory = '')

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$src = Join-Path $root 'src'
$out = if ($OutputDirectory) {
    $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
} else {
    Join-Path $root 'build'
}

$zigPath = (Get-Command -Name $Zig -CommandType Application | Select-Object -First 1).Source
$helper = Join-Path $root 'tools\build-msvc.cmd'
& $helper $zigPath $src $out
if ($LASTEXITCODE -ne 0) {
    throw "Kivren build exited with $LASTEXITCODE"
}

Get-FileHash -LiteralPath (Join-Path $out 'Kivren.dll')
