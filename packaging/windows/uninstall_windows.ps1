<#
.SYNOPSIS
    Cleanly uninstalls S2CoopPlus from Synthetik 2 (Windows Steam) and restores DepotSelection.json.
#>
[CmdletBinding()]
param(
    [string]$GameDir = "",
    [string]$AppDataDir = "",
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"

function Find-Synthetik2GameDir {
    $candidates = New-Object System.Collections.Generic.List[string]
    $regPath = "HKCU:\Software\Valve\Steam"
    if (Test-Path $regPath) {
        $steamPath = (Get-ItemProperty -Path $regPath -Name "SteamPath" -ErrorAction SilentlyContinue).SteamPath
        if ($steamPath) {
            $steamNorm = $steamPath -replace "/", "\"
            $candidates.Add((Join-Path $steamNorm "steamapps"))
            $vdf = Join-Path $steamNorm "steamapps\libraryfolders.vdf"
            if (Test-Path $vdf) {
                $content = Get-Content -Path $vdf -Raw -Encoding UTF8
                $rxMatches = [regex]::Matches($content, '"path"\s+"([^"]+)"')
                foreach ($m in $rxMatches) {
                    $lib = ($m.Groups[1].Value -replace "\\\\", "\")
                    $candidates.Add((Join-Path $lib "steamapps"))
                }
            }
        }
    }
    foreach ($fallbackSteam in @(
        "C:\Program Files (x86)\Steam\steamapps",
        "C:\Program Files\Steam\steamapps",
        "D:\SteamLibrary\steamapps",
        "E:\SteamLibrary\steamapps"
    )) {
        $candidates.Add($fallbackSteam)
    }
    foreach ($sa in ($candidates | Select-Object -Unique)) {
        $acf = Join-Path $sa "appmanifest_1471410.acf"
        if (Test-Path $acf) {
            $acfText = Get-Content -Path $acf -Raw -Encoding UTF8
            $m = [regex]::Match($acfText, '"installdir"\s+"([^"]+)"')
            if ($m.Success) {
                $dir = Join-Path $sa ("common\" + $m.Groups[1].Value)
                if (Test-Path (Join-Path $dir "Synthetik2.exe")) {
                    return $dir
                }
            }
        }
        $direct = Join-Path $sa "common\SYNTHETIK 2"
        if (Test-Path (Join-Path $direct "Synthetik2.exe")) {
            return $direct
        }
    }
    return ""
}

$running = Get-Process -Name "Synthetik2" -ErrorAction SilentlyContinue
if ($running) {
    throw "Synthetik2.exe is currently running. Please close the game before uninstalling S2CoopPlus."
}

if ([string]::IsNullOrWhiteSpace($GameDir)) {
    $GameDir = Find-Synthetik2GameDir
}
if ([string]::IsNullOrWhiteSpace($GameDir) -or -not (Test-Path (Join-Path $GameDir "Synthetik2.exe"))) {
    throw "Could not auto-detect Synthetik 2 folder. Re-run with: -GameDir `"C:\Path\To\SYNTHETIK 2`""
}

if ([string]::IsNullOrWhiteSpace($AppDataDir)) {
    $userProfile = [Environment]::GetFolderPath("UserProfile")
    $AppDataDir = Join-Path $userProfile "AppData\LocalLow\FlowFire\Synthetik2"
}

$depotDst = Join-Path $AppDataDir "Depots\777001_1001"
$depotSel = Join-Path $AppDataDir "DepotSelection.json"
$origBackup = Join-Path $AppDataDir ".s2coopplus_backup\DepotSelection.json.orig"

Write-Host "[S2CoopPlus] Removing mod from: $GameDir"

if ($DryRun) {
    Write-Host "[S2CoopPlus] DRY-RUN: Would remove version.dll, S2CoopPlus.dll, S2CoopPlus.ini, S2CoopPlus.log, $depotDst, and restore $depotSel."
    exit 0
}

foreach ($f in @("version.dll", "S2CoopPlus.dll", "S2CoopPlus.ini", "S2CoopPlus.log")) {
    $p = Join-Path $GameDir $f
    if (Test-Path $p) {
        Remove-Item -Force $p
    }
}

if (Test-Path $depotDst) {
    Remove-Item -Recurse -Force $depotDst
}

if (Test-Path $origBackup) {
    Copy-Item -Force $origBackup $depotSel
} elseif (Test-Path $depotSel) {
    $raw = Get-Content -Path $depotSel -Raw -Encoding UTF8
    $model = $raw | ConvertFrom-Json
    $kept = New-Object System.Collections.ArrayList
    if ($null -ne $model.SelectedDepots) {
        foreach ($item in $model.SelectedDepots) {
            $isMod = ($null -ne $item.ID -and $item.ID.CreatorID -eq 777001 -and $item.ID.ID -eq 1001) -or ($item.DepotName -eq "S2CoopPlus")
            if (-not $isMod) {
                [void]$kept.Add($item)
            }
        }
    }
    $model.SelectedDepots = $kept.ToArray()
    $jsonOut = ($model | ConvertTo-Json -Depth 10) + "`r`n"
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($depotSel, $jsonOut, $utf8NoBom)
}

Write-Host "[S2CoopPlus] Uninstalled cleanly. Stock Synthetik 2 files untouched."
