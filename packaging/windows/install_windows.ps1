<#
.SYNOPSIS
    Installs S2CoopPlus for Synthetik 2 (Windows Steam) with full Linux Proton co-op parity.
.PARAMETER GameDir
    Optional explicit path to the "SYNTHETIK 2" Steam folder.
.PARAMETER AppDataDir
    Optional explicit path to FlowFire\Synthetik2 AppData\LocalLow folder.
.PARAMETER DryRun
    If set, prints planned changes without modifying any files.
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
    throw "Synthetik2.exe is currently running. Please close the game before installing S2CoopPlus."
}

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (Test-Path (Join-Path $scriptDir "game\version.dll")) {
    $binDir = Join-Path $scriptDir "game"
    $depotSrc = Join-Path $scriptDir "Depots\777001_1001"
} elseif (Test-Path (Join-Path $scriptDir "..\..\build\win64\version.dll")) {
    $repoRoot = Resolve-Path (Join-Path $scriptDir "..\..")
    $binDir = Join-Path $repoRoot "build\win64"
    $depotSrc = Join-Path $repoRoot "depot\777001_1001"
} else {
    throw "Could not locate version.dll / S2CoopPlus.dll in .\game\ or ..\..\build\win64\."
}

if (-not (Test-Path (Join-Path $depotSrc "Configurations\777001_1001.json"))) {
    throw "Missing Depot manifest: $(Join-Path $depotSrc 'Configurations\777001_1001.json')"
}
if (-not (Test-Path (Join-Path $depotSrc "S2CoopPlus_events.json"))) {
    throw "Missing event registry: $(Join-Path $depotSrc 'S2CoopPlus_events.json')"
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
$backupRoot = Join-Path $AppDataDir ".s2coopplus_backup"

Write-Host "[S2CoopPlus] GameDir    : $GameDir"
Write-Host "[S2CoopPlus] AppDataDir : $AppDataDir"

if ($DryRun) {
    Write-Host "[S2CoopPlus] DRY-RUN: No files modified."
    Write-Host "  - Would back up DepotSelection.json -> $backupRoot"
    Write-Host "  - Would copy version.dll, S2CoopPlus.dll, S2CoopPlus.ini -> $GameDir"
    Write-Host "  - Would install Depot 777001_1001 -> $depotDst"
    Write-Host "  - Would update $depotSel with 777001_1001 (LoadedLocationType=20)"
    exit 0
}

New-Item -ItemType Directory -Force -Path $AppDataDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $AppDataDir "Depots") | Out-Null

$ts = Get-Date -Format "yyyyMMdd_HHmmss"
$snapDir = Join-Path $backupRoot $ts
New-Item -ItemType Directory -Force -Path $snapDir | Out-Null

if (Test-Path $depotSel) {
    Copy-Item -Force $depotSel (Join-Path $snapDir "DepotSelection.json")
    $origBackup = Join-Path $backupRoot "DepotSelection.json.orig"
    if (-not (Test-Path $origBackup)) {
        Copy-Item -Force $depotSel $origBackup
    }
}

# Copy mod binaries and config (never modifying Synthetik2.exe, GameAssembly.dll, or NetFix*)
Copy-Item -Force (Join-Path $binDir "version.dll") (Join-Path $GameDir "version.dll")
Copy-Item -Force (Join-Path $binDir "S2CoopPlus.dll") (Join-Path $GameDir "S2CoopPlus.dll")
Copy-Item -Force (Join-Path $binDir "S2CoopPlus.ini") (Join-Path $GameDir "S2CoopPlus.ini")

# Install Depot 777001_1001
if (Test-Path $depotDst) {
    Remove-Item -Recurse -Force $depotDst
}
Copy-Item -Recurse -Force $depotSrc $depotDst

# Update DepotSelection.json idempotently
if (Test-Path $depotSel) {
    $raw = Get-Content -Path $depotSel -Raw -Encoding UTF8
    $model = $raw | ConvertFrom-Json
} else {
    $model = [pscustomobject]@{
        '$type' = "FlowFire.Framework.AssetManagement.Depots.DepotSelectorModel, Framework"
        SelectedDepots = @()
    }
}

$newEntry = [pscustomobject]@{
    '$type' = "FlowFire.Framework.AssetManagement.Depots.DepotSelection, Framework"
    ID = [pscustomobject]@{
        '$type' = "FlowFire.Framework.AssetManagement.DepotID, Framework"
        CreatorID = 777001
        ID = 1001
    }
    DepotName = "S2CoopPlus"
    Selected = $true
    Valid = $true
    LoadedLocationType = 20
}

$filtered = New-Object System.Collections.ArrayList
if ($null -ne $model.SelectedDepots) {
    foreach ($item in $model.SelectedDepots) {
        $isSame = $false
        if ($null -ne $item.ID -and $item.ID.CreatorID -eq 777001 -and $item.ID.ID -eq 1001) {
            $isSame = $true
        } elseif ($item.DepotName -eq "S2CoopPlus") {
            $isSame = $true
        }
        if (-not $isSame) {
            [void]$filtered.Add($item)
        }
    }
}
[void]$filtered.Add($newEntry)
$model.SelectedDepots = $filtered.ToArray()

$jsonOut = ($model | ConvertTo-Json -Depth 10) + "`r`n"
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($depotSel, $jsonOut, $utf8NoBom)

Write-Host "[S2CoopPlus] Installed successfully! Launch Synthetik 2 normally from Steam."
