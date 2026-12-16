<#
.SYNOPSIS
    Compila libfluidsynth-3.dll (v2.5.1) com -Denable-readline=OFF no MSYS2 MinGW64
    para remover a dependencia transitiva GPL-3.0 (libreadline8.dll) antes de distribuicao fechada.
#>
param(
    [string]$SourceDir = "$PSScriptRoot\..\third_party\fluidsynth-src",
    [string]$BuildDir = "$PSScriptRoot\..\build\fluidsynth-lgpl",
    [string]$OutDir = "$PSScriptRoot\..\dist\fluidsynth-lgpl",
    [string]$Tag = "v2.5.1"
)

$ErrorActionPreference = "Stop"
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH

if (-not (Test-Path $SourceDir)) {
    Write-Host "Clonando FluidSynth $Tag em $SourceDir..."
    git clone --depth 1 --branch $Tag https://github.com/FluidSynth/fluidsynth.git $SourceDir
}

Write-Host "Configurando FluidSynth sem readline (LGPL-2.1)..."
cmake -S $SourceDir -B $BuildDir -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DBUILD_SHARED_LIBS=ON `
    -Denable-readline=OFF `
    -Denable-sdl3=OFF `
    -Denable-portaudio=OFF `
    -Denable-dbus=OFF `
    -Denable-lash=OFF `
    -Denable-jack=OFF

cmake --build $BuildDir --target libfluidsynth

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$dll = Get-ChildItem -Path "$BuildDir\src" -Filter "libfluidsynth*.dll" | Select-Object -First 1
if (-not $dll) {
    throw "libfluidsynth*.dll nao encontrada em $BuildDir\src"
}
Copy-Item $dll.FullName -Destination $OutDir -Force
Copy-Item "$SourceDir\LICENSE" -Destination "$OutDir\LICENSE.FluidSynth.LGPL-2.1.txt" -Force

Write-Host "`nVerificando dependencias DLL de $($dll.Name):"
$deps = objdump -p "$OutDir\$($dll.Name)" | Select-String "DLL Name:"
$deps | ForEach-Object { Write-Host $_ }

if ($deps -match "readline") {
    throw "ERRO: libreadline ainda aparece nas dependencias!"
}
Write-Host "`nSucesso! DLL LGPL-2.1 sem readline gerada em: $OutDir"
