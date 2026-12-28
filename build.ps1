param(
    [switch]$Install,
    [switch]$Package,
    [string]$Version = "1.4.1",
    [string]$VodkaDir = ""
)

$ErrorActionPreference = "Stop"

$projDir = $PSScriptRoot
$outDir  = Join-Path $projDir "build"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# Locate vcvars64.bat (VS 18 Insiders or VS 2022)
$vcvarsCandidates = @(
    "C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$vcvars = $vcvarsCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $vcvars) {
    throw "Could not find vcvars64.bat"
}

Write-Host "Using MSVC environment: $vcvars"

$outAsi = Join-Path $outDir "VIStancer.asi"
$sdkInc = Join-Path $projDir "sdk\vise"
$srcDir = Join-Path $projDir "src"

$cmd = @"
call "$vcvars" >nul
rc.exe /nologo /fo "$outDir\version.res" "$srcDir\version.rc"
if errorlevel 1 exit /b 1
cl.exe /nologo /std:c++20 /O2 /Oi /Ot /GL /Gw /Gy /DNDEBUG /MT /W4 /WX- /DNOMINMAX /I"$sdkInc" /I"$srcDir" /Fo"$outDir\\" /Fd"$outDir\vc.pdb" /c /EHa "$srcDir\gta6_seh.cpp"
if errorlevel 1 exit /b 1
cl.exe /nologo /std:c++20 /O2 /Oi /Ot /GL /Gw /Gy /DNDEBUG /MT /W4 /WX- /DNOMINMAX /I"$sdkInc" /I"$srcDir" /Fo"$outDir\\" /Fd"$outDir\vc.pdb" /c /EHsc "$srcDir\stance_engine.cpp" "$srcDir\ui_menu.cpp" "$srcDir\external_overlay.cpp" "$srcDir\plugin_main.cpp"
if errorlevel 1 exit /b 1
link.exe /nologo /DLL /MACHINE:X64 /LTCG /OPT:REF /OPT:ICF /OUT:"$outAsi" "$outDir\gta6_seh.obj" "$outDir\stance_engine.obj" "$outDir\ui_menu.obj" "$outDir\external_overlay.obj" "$outDir\plugin_main.obj" "$outDir\version.res" kernel32.lib user32.lib gdi32.lib
if errorlevel 1 exit /b 1
"@

$batPath = Join-Path $outDir "compile.cmd"
Set-Content -Path $batPath -Value $cmd -Encoding Ascii
& cmd.exe /c $batPath
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

Write-Host "Built successfully: $outAsi"

if ($Install) {
    $runnerDir    = if ($VodkaDir) { $VodkaDir } else { Join-Path $env:LOCALAPPDATA "VODKA" }
    $vodkaPlugins = Join-Path $runnerDir "plugins"
    if (-not (Test-Path $vodkaPlugins)) {
        throw "VODKA plugins directory not found: $vodkaPlugins"
    }
    $legacyAsi = Join-Path $vodkaPlugins "VStancerVI.asi"
    if (Test-Path $legacyAsi) {
        Remove-Item -Force $legacyAsi
        Write-Host "Removed legacy plugin: $legacyAsi"
    }
    $legacyIni = Join-Path $vodkaPlugins "VStancerVI.ini"
    $newIni    = Join-Path $vodkaPlugins "VIStancer.ini"
    if ((Test-Path $legacyIni) -and -not (Test-Path $newIni)) {
        Copy-Item -Force $legacyIni $newIni
        Write-Host "Migrated config to: $newIni"
    }
    $legacyPre = Join-Path $vodkaPlugins "VStancerVI\presets.ini"
    $newPreDir = Join-Path $vodkaPlugins "VIStancer"
    $newPre    = Join-Path $newPreDir "presets.ini"
    if ((Test-Path $legacyPre) -and -not (Test-Path $newPre)) {
        New-Item -ItemType Directory -Force -Path $newPreDir | Out-Null
        Copy-Item -Force $legacyPre $newPre
        Write-Host "Migrated presets to: $newPre"
    }
    Copy-Item -Force $outAsi (Join-Path $vodkaPlugins "VIStancer.asi")
    Write-Host "Installed to: $(Join-Path $vodkaPlugins 'VIStancer.asi')"
}

if ($Package) {
    $pkgName    = "VIStancer-v$Version-windows-x64"
    $relRoot    = Join-Path $projDir "release"
    $stageDir   = Join-Path $relRoot $pkgName
    $zipPath    = Join-Path $relRoot "$pkgName.zip"
    $distDir    = Join-Path $projDir "dist"

    if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
    if (Test-Path $zipPath)  { Remove-Item -Force $zipPath }

    New-Item -ItemType Directory -Force -Path (Join-Path $stageDir "plugins\VIStancer") | Out-Null

    # Stage release binary, VISE 1.0+ package manifest, default configs, installer, and docs
    Copy-Item -Force (Join-Path $distDir "vise.mod.json")       (Join-Path $stageDir "vise.mod.json")
    Copy-Item -Force $outAsi                                    (Join-Path $stageDir "plugins\VIStancer.asi")
    Copy-Item -Force (Join-Path $distDir "VIStancer.ini")       (Join-Path $stageDir "plugins\VIStancer.ini")
    Copy-Item -Force (Join-Path $distDir "presets.ini")         (Join-Path $stageDir "plugins\VIStancer\presets.ini")
    Copy-Item -Force (Join-Path $distDir "Install-VIStancer.ps1") (Join-Path $stageDir "Install-VIStancer.ps1")
    Copy-Item -Force (Join-Path $distDir "Install-VIStancer.cmd") (Join-Path $stageDir "Install-VIStancer.cmd")
    Copy-Item -Force (Join-Path $projDir "README.md")           (Join-Path $stageDir "README.md")
    Copy-Item -Force (Join-Path $projDir "CHANGELOG.md")        (Join-Path $stageDir "CHANGELOG.md")
    Copy-Item -Force (Join-Path $projDir "LICENSE.txt")         (Join-Path $stageDir "LICENSE.txt")

    # Generate SHA256SUMS.txt covering every staged file
    $files = Get-ChildItem -Path $stageDir -Recurse -File | Sort-Object FullName
    $sumLines = New-Object System.Collections.Generic.List[string]
    $sumLines.Add("# VIStancer v$Version (windows-x64) by Bepsi - SHA-256 Checksums")
    foreach ($f in $files) {
        $hash = (Get-FileHash -Algorithm SHA256 -Path $f.FullName).Hash.ToLowerInvariant()
        $rel  = $f.FullName.Substring($stageDir.Length + 1).Replace('\', '/')
        $sumLines.Add("$hash  $rel")
    }
    Set-Content -Path (Join-Path $stageDir "SHA256SUMS.txt") -Value $sumLines -Encoding Ascii

    # Create final distribution ZIP
    Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal
    $zipSize = (Get-Item $zipPath).Length
    Write-Host "Packaged release folder: $stageDir"
    Write-Host "Packaged release ZIP:    $zipPath ($zipSize bytes)"
}
