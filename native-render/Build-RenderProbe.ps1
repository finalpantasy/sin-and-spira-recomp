#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$SdlSdk,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'bin')
)

$ErrorActionPreference = 'Stop'
$sdk = (Resolve-Path -LiteralPath $SdlSdk).Path
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$source = Join-Path $PSScriptRoot 'render_probe.cpp'
$executable = Join-Path $output 'render_probe.exe'
$runtime = Join-Path $sdk 'bin\SDL3.dll'
$outputRuntime = Join-Path $output 'SDL3.dll'
if (Test-Path -LiteralPath $executable) {
    throw "Choose a new output directory to preserve the existing build: $output"
}
if (!(Test-Path -LiteralPath $runtime -PathType Leaf)) {
    throw 'Specify the x86_64-w64-mingw32 directory from the SDL3 SDK.'
}
if ((Test-Path -LiteralPath $outputRuntime) -and
    (Get-FileHash -LiteralPath $runtime).Hash -ne (Get-FileHash -LiteralPath $outputRuntime).Hash) {
    throw 'The output directory contains a different SDL3 runtime.'
}

New-Item -ItemType Directory -Path $output -Force | Out-Null
$include = Join-Path $sdk 'include'
$libraries = Join-Path $sdk 'lib'
$stagedExecutable = Join-Path $output ('.render_probe.' + [guid]::NewGuid() + '.exe')
$compilerArguments = @(
    '--target=x86_64-w64-windows-gnu', '-std=c++20', '-O2', '-Wall', '-Wextra', '-Wconversion',
    '-static-libstdc++', '-static-libgcc', "-I$include", $source, "-L$libraries", '-lSDL3', '-o', $stagedExecutable
)
try {
    & clang++ @compilerArguments
    if ($LASTEXITCODE) { throw 'The x64 renderer probe build failed.' }
    if (!(Test-Path -LiteralPath $outputRuntime)) {
        [IO.File]::Copy($runtime, $outputRuntime, $false)
    }
    [IO.File]::Move($stagedExecutable, $executable)
} finally {
    if (Test-Path -LiteralPath $stagedExecutable -PathType Leaf) {
        Remove-Item -LiteralPath $stagedExecutable
    }
}
Get-Item -LiteralPath $executable
