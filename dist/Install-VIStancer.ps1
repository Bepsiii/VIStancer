param(
    [string]$TargetDir = "",
    [switch]$Uninstall,
    [switch]$RemoveData
)

$ErrorActionPreference = "Stop"

Write-Host ""
Write-Host "============================================================" -ForegroundColor Magenta
Write-Host "  VIStancer v1.0.0 Installer  |  Created by Bepsi" -ForegroundColor Cyan
Write-Host "  GTA VI 1.0.2.1 / VI Script Extender (VISE) / VODKA" -ForegroundColor Gray
Write-Host "  Disclaimer: Independent mod, not affiliated with VStancer" -ForegroundColor DarkGray
Write-Host "============================================================" -ForegroundColor Magenta
Write-Host ""

function Resolve-RunnerDir([string]$ExplicitDir) {
    if ($ExplicitDir) {
        return $ExplicitDir.Trim('"')
    }

    # 1. Check standard VODKA install path
    $candidates = New-Object System.Collections.Generic.List[string]
    if ($env:LOCALAPPDATA) {
        $candidates.Add((Join-Path $env:LOCALAPPDATA "VODKA"))
    }
    # 2. Check VODKA launcher-config.json if present
    if ($env:APPDATA) {
        $cfgPath = Join-Path $env:APPDATA "app.skuza.vodka\launcher-config.json"
        if (Test-Path $cfgPath) {
            try {
                $cfg = Get-Content -Raw $cfgPath | ConvertFrom-Json
                foreach ($prop in @("runnerDir", "vodkaDir", "installDir", "runner_dir")) {
                    $val = $cfg.$prop
                    if ($val -and (Test-Path $val)) {
                        $candidates.Add([string]$val)
                    }
                }
            } catch {}
        }
    }

    foreach ($c in $candidates) {
        if ((Test-Path (Join-Path $c "vise_core.dll")) -or (Test-Path (Join-Path $c "plugins"))) {
            return $c
        }
    }

    # Prompt user if auto-detection did not find VODKA/VISE
    Write-Host "Could not auto-detect your VODKA / VISE runner directory." -ForegroundColor Yellow
    $inputDir = Read-Host "Enter full path to your VODKA or VISE folder (e.g. C:\Users\You\AppData\Local\VODKA)"
    return $inputDir.Trim('"')
}

$runnerDir = Resolve-RunnerDir $TargetDir
if (-not $runnerDir -or -not (Test-Path $runnerDir)) {
    throw "Runner directory not found: $runnerDir"
}

$pluginsDir = Join-Path $runnerDir "plugins"
$pkgPlugins = Join-Path $PSScriptRoot "plugins"

if ($Uninstall) {
    $removed = $false
    foreach ($f in @("VIStancer.asi", "VStancerVI.asi")) {
        $p = Join-Path $pluginsDir $f
        if (Test-Path $p) {
            Remove-Item -Force $p
            Write-Host "[OK] Removed $p" -ForegroundColor Green
            $removed = $true
        }
    }
    if ($RemoveData) {
        foreach ($f in @("VIStancer.ini", "VIStancer")) {
            $p = Join-Path $pluginsDir $f
            if (Test-Path $p) {
                Remove-Item -Recurse -Force $p
                Write-Host "[OK] Removed data $p" -ForegroundColor Green
            }
        }
    } else {
        Write-Host "[INFO] Preserved your VIStancer.ini and saved presets (pass -RemoveData to delete them)." -ForegroundColor Cyan
    }
    if (-not $removed) {
        Write-Host "[INFO] VIStancer.asi was not installed in $pluginsDir." -ForegroundColor Yellow
    }
    exit 0
}

# Verify VISE is installed in target runner directory
$viseCore = Join-Path $runnerDir "vise_core.dll"
if (-not (Test-Path $viseCore)) {
    Write-Host "[WARN] vise_core.dll was not found in: $runnerDir" -ForegroundColor Yellow
    Write-Host "       VIStancer requires VI Script Extender (VISE) 0.9.7+ installed in your runner." -ForegroundColor Yellow
}

$srcAsi = Join-Path $pkgPlugins "VIStancer.asi"
if (-not (Test-Path $srcAsi)) {
    throw "Package is missing plugins\VIStancer.asi next to this installer."
}

New-Item -ItemType Directory -Force -Path $pluginsDir | Out-Null

# Remove legacy VStancerVI.asi if upgrading from an older build
$legacyAsi = Join-Path $pluginsDir "VStancerVI.asi"
if (Test-Path $legacyAsi) {
    Remove-Item -Force $legacyAsi
    Write-Host "[OK] Removed legacy VStancerVI.asi" -ForegroundColor Green
}

# Install plugin binary (friendly error if GTA VI / VODKA is currently running)
$dstAsi = Join-Path $pluginsDir "VIStancer.asi"
try {
    Copy-Item -Force $srcAsi $dstAsi
} catch [System.IO.IOException] {
    Write-Host "[ERROR] Cannot overwrite $dstAsi because it is in use." -ForegroundColor Red
    Write-Host "        Please close GTA VI / VODKA first, then re-run Install-VIStancer.cmd." -ForegroundColor Yellow
    exit 1
}
Write-Host "[OK] Installed $dstAsi" -ForegroundColor Green

# Install default config (preserve existing or migrate legacy VStancerVI.ini)
$dstIni    = Join-Path $pluginsDir "VIStancer.ini"
$legacyIni = Join-Path $pluginsDir "VStancerVI.ini"
$srcIni    = Join-Path $pkgPlugins "VIStancer.ini"
if (Test-Path $dstIni) {
    Write-Host "[OK] Kept existing $dstIni" -ForegroundColor Cyan
} elseif (Test-Path $legacyIni) {
    Copy-Item -Force $legacyIni $dstIni
    Write-Host "[OK] Migrated legacy config to $dstIni" -ForegroundColor Green
} elseif (Test-Path $srcIni) {
    Copy-Item -Force $srcIni $dstIni
    Write-Host "[OK] Installed default config $dstIni" -ForegroundColor Green
}

# Install starter presets.ini (preserve existing or migrate legacy VStancerVI\presets.ini)
$dstDataDir = Join-Path $pluginsDir "VIStancer"
$dstPresets = Join-Path $dstDataDir "presets.ini"
$legPresets = Join-Path $pluginsDir "VStancerVI\presets.ini"
$srcPresets = Join-Path $pkgPlugins "VIStancer\presets.ini"
New-Item -ItemType Directory -Force -Path $dstDataDir | Out-Null
if (Test-Path $dstPresets) {
    Write-Host "[OK] Kept existing saved presets $dstPresets" -ForegroundColor Cyan
} elseif (Test-Path $legPresets) {
    Copy-Item -Force $legPresets $dstPresets
    Write-Host "[OK] Migrated legacy saved presets to $dstPresets" -ForegroundColor Green
} elseif (Test-Path $srcPresets) {
    Copy-Item -Force $srcPresets $dstPresets
    Write-Host "[OK] Installed starter presets file $dstPresets" -ForegroundColor Green
}

# Check vise.ini overlay setting
$viseIni = Join-Path $runnerDir "vise.ini"
if (Test-Path $viseIni) {
    $iniText = Get-Content -Raw $viseIni
    if ($iniText -match "(?im)^\s*enable_overlay\s*=\s*false\b") {
        Write-Host ""
        Write-Host "[WARN] Your vise.ini has 'enable_overlay = false'!" -ForegroundColor Yellow
        Write-Host "       Set 'enable_overlay = true' in $viseIni so VIStancer's menu can draw." -ForegroundColor Yellow
    } else {
        Write-Host "[OK] VISE overlay check passed ($viseIni)" -ForegroundColor Green
    }
}

Write-Host ""
Write-Host "Installation complete!" -ForegroundColor Green
Write-Host "Launch GTA VI through VODKA (Mods -> VISE enabled), enter a vehicle," -ForegroundColor White
Write-Host "and press F6 (or LB/L1 + D-Pad Down) to open VIStancer." -ForegroundColor White
Write-Host ""
