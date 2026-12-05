<#
.SYNOPSIS
    Builds Scripts/MedievalImport.cpp as Binaries/<Config>/GameRuntime/MedievalImport.exe using MacawGame's build settings.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts/BuildMedievalImport.ps1 -Configuration Debug
#>
param([string]$Configuration = 'Debug')
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
Push-Location $Root
try {
    $Settings = Get-Content MacawGame.vcxproj -Raw -Encoding UTF8
    $Entry = 'Source\Game\Main.cpp'
    if (-not $Settings.Contains($Entry)) { throw 'Regenerate the game project first.' }
    $Settings = $Settings.Replace($Entry, 'Scripts\MedievalImport.cpp').Replace('<TargetName>MacawGame', '<TargetName>MedievalImport').Replace('Intermediate\MacawGame', 'Intermediate\MedievalImport')
    $Project = Join-Path $Root 'MedievalImport.vcxproj'
    [IO.File]::WriteAllText($Project, $Settings, (New-Object Text.UTF8Encoding $false))
    $MSBuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    & $MSBuild $Project /p:Configuration=$Configuration /p:Platform=x64 /p:BuildProjectReferences=false /p:PostBuildEventUseInBuild=false /v:m
    if ($LASTEXITCODE -ne 0) { throw "MSBuild failed ($LASTEXITCODE)" }
} finally {
    Remove-Item -ErrorAction SilentlyContinue (Join-Path $Root 'MedievalImport.vcxproj')
    Pop-Location
}
