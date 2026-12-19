param(
    [string]$Engine = "$env:APPDATA/com.plasmatech.launcher/engines/0.13.1",
    [string]$Groom,
    [string]$Output = 'plasma-hair-build'
)
$ErrorActionPreference = 'Stop'
if ($Groom) { $Groom = (Resolve-Path -LiteralPath $Groom).Path }
$bin = Join-Path $Engine 'Binaries/Windows_Development'
if (!(Test-Path -LiteralPath "$bin/plFoundation.lib")) { throw 'Plasma 0.13.1 Development SDK is required.' }
$vswhere = "$([Environment]::GetFolderPath('ProgramFilesX86'))/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual Studio Build Tools with x64 C++ are required.' }

& "$vs/Common7/Tools/Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
$directory = (New-Item -ItemType Directory -Force -Path $Output).FullName
$flags = @('/nologo', '/MD', '/std:c++20', '/EHsc', '/O2', '/utf-8', '/Zc:__cplusplus',
    '/DNOMINMAX', '/DUNICODE', '/D_UNICODE', '/DBUILDSYSTEM_COMPILE_ENGINE_AS_DLL',
    '/DBUILDSYSTEM_BUILDTYPE_Development', '/DBUILDSYSTEM_MIN_REQUIRED_SSE_LEVEL=41',
    "/I$Engine/Code/Engine", "/I$Engine/Code/ThirdParty", "/I$PSScriptRoot/../src/Native")
& cl.exe @flags "/Fo$directory/Replay.obj" "$PSScriptRoot/Replay.cpp" /link "/OUT:$directory/Replay.exe" "/LIBPATH:$bin" plFoundation.lib
if ($LASTEXITCODE) { throw "Compilation failed ($LASTEXITCODE)." }
$previous = $env:PATH
try {
    $env:PATH = "$bin;$previous"
    $arguments = @("$directory/trace.js")
    if ($Groom) { $arguments += $Groom }
    & "$directory/Replay.exe" @arguments
    if ($LASTEXITCODE) { throw "Replay failed ($LASTEXITCODE)." }
} finally { $env:PATH = $previous }
