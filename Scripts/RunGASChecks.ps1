# Run from PowerShell after Build.bat has generated the solution.
# -SkipBuild reuses existing Debug libraries and rebuilds only the console runner.
param([switch]$SkipBuild)

$ErrorActionPreference = 'Stop'

function Assert-CompilerIdle {
    $busy = Get-Process -Name cl, link -ErrorAction SilentlyContinue
    if ($busy) {
        throw "cl.exe/link.exe is running (PID $($busy.Id -join ', ')). Retry after it finishes."
    }
    Write-Host '[GAS] cl.exe/link.exe idle'
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -prerelease -products '*' -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual Studio with MSBuild and x64 C++ tools is required.' }

Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    if (!$SkipBuild) {
        $solution = if (Test-Path Macaw.slnx) { 'Macaw.slnx' } else { 'Macaw.sln' }
        if (!(Test-Path $solution)) { throw 'Run Build.bat -NoPause first.' }
        Assert-CompilerIdle
        & "$vs\MSBuild\Current\Bin\amd64\MSBuild.exe" $solution /m:2 /t:Engine /p:Configuration=Debug /p:Platform=x64 /p:VcpkgManifestInstall=false /nologo /v:minimal
        if ($LASTEXITCODE) { throw "Engine build failed ($LASTEXITCODE)." }
    }

    $dir = 'Intermediate\GASChecks'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    # Keep vcvars changes local to the child shell. Match the Debug CRT and
    # runtime dependencies used by MacawGame without starting its window.
    @'
@echo off
setlocal
call "%~1\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "out=Intermediate\GASChecks"
set "deps=vcpkg_installed\x64-windows\debug"
set "INCLUDE=Source\Engine\Private;vcpkg_installed\x64-windows\include;vcpkg_installed\x64-windows\include\luajit;%INCLUDE%"
for %%M in (Core CoreUObject Serialization Asset RenderCore PhysicsRuntime Script Engine) do call set "INCLUDE=Source\%%M\Public;Intermediate\%%M\Generated;%%INCLUDE%%"
cl.exe /nologo /MP4 /bigobj /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DFBXSDK_SHARED /DSOL_ALL_SAFETIES_ON=1 /MDd /EHsc /std:c++20 /utf-8 /Z7 Tests\GAS\*.cpp /Fo%out%\ /Fe"%out%\GASChecks.exe" ^
  /link /DEBUG /INCREMENTAL:NO /LIBPATH:Binaries\Debug /LIBPATH:%deps%\lib /LIBPATH:%deps%\lib\manual-link ^
  Engine.lib Script.lib Asset.lib RenderCore.lib PhysicsRuntime.lib Serialization.lib CoreUObject.lib Core.lib ^
  %deps%\lib\*.lib lua51.lib d3d11.lib dxgi.lib d3dcompiler.lib bcrypt.lib user32.lib gdi32.lib dwmapi.lib ^
  imm32.lib ole32.lib oleaut32.lib uuid.lib windowscodecs.lib comdlg32.lib shell32.lib advapi32.lib winmm.lib
if errorlevel 1 exit /b 1
set "PATH=%CD%\%deps%\bin;%CD%\Binaries\Debug;%PATH%"
"%out%\GASChecks.exe"
exit /b %errorlevel%
'@ | Set-Content "$dir\Run.cmd" -Encoding ascii
    Assert-CompilerIdle
    & ".\$dir\Run.cmd" $vs
    if ($LASTEXITCODE) { throw "GAS runner failed ($LASTEXITCODE)." }
} finally {
    Pop-Location
}
