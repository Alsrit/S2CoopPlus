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

function Get-PropValue {
    param($Obj, [string]$Name)
    if ($null -eq $Obj) { return $null }
    $prop = $Obj.PSObject.Properties[$Name]
    if ($null -ne $prop) { return $prop.Value }
    return $null
}

function Test-LiteralExists {
    param([string]$PathValue, [string]$Type = "Any")
    if ([string]::IsNullOrWhiteSpace($PathValue)) { return $false }
    try {
        if ($Type -eq "Leaf") {
            return (Test-Path -LiteralPath $PathValue -PathType Leaf)
        } elseif ($Type -eq "Container") {
            return (Test-Path -LiteralPath $PathValue -PathType Container)
        }
        return (Test-Path -LiteralPath $PathValue)
    } catch {
        return $false
    }
}

function Find-Synthetik2GameDir {
    $candidates = New-Object System.Collections.Generic.List[string]

    $regChecks = @(
        @{ Path = "HKCU:\Software\Valve\Steam"; Name = "SteamPath" },
        @{ Path = "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam"; Name = "InstallPath" },
        @{ Path = "HKLM:\SOFTWARE\Valve\Steam"; Name = "InstallPath" }
    )
    foreach ($rc in $regChecks) {
        try {
            if (Test-Path -LiteralPath $rc.Path) {
                $props = Get-ItemProperty -LiteralPath $rc.Path -ErrorAction SilentlyContinue
                $steamPath = Get-PropValue $props $rc.Name
                if (-not [string]::IsNullOrWhiteSpace($steamPath)) {
                    $steamNorm = ($steamPath -replace "/", "\").TrimEnd("\")
                    $candidates.Add((Join-Path $steamNorm "steamapps"))
                    $vdf = Join-Path $steamNorm "steamapps\libraryfolders.vdf"
                    if (Test-LiteralExists $vdf "Leaf") {
                        $content = Get-Content -LiteralPath $vdf -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
                        if (-not [string]::IsNullOrEmpty($content)) {
                            $rxMatches = [regex]::Matches($content, '"path"\s+"([^"]+)"')
                            foreach ($m in $rxMatches) {
                                $lib = ($m.Groups[1].Value -replace "\\\\", "\").TrimEnd("\")
                                if (-not [string]::IsNullOrWhiteSpace($lib)) {
                                    $candidates.Add((Join-Path $lib "steamapps"))
                                }
                            }
                        }
                    }
                }
            }
        } catch {
            # Ignore unreadable registry keys or inaccessible Steam library entries
        }
    }

    foreach ($fallbackSteam in @(
        "C:\Program Files (x86)\Steam\steamapps",
        "C:\Program Files\Steam\steamapps",
        "C:\Games\Steam\steamapps",
        "D:\Steam\steamapps",
        "D:\SteamLibrary\steamapps",
        "E:\SteamLibrary\steamapps",
        "F:\SteamLibrary\steamapps"
    )) {
        $candidates.Add($fallbackSteam)
    }

    foreach ($sa in ($candidates | Select-Object -Unique)) {
        try {
            if (-not (Test-LiteralExists $sa "Container")) { continue }
            $acf = Join-Path $sa "appmanifest_1471410.acf"
            if (Test-LiteralExists $acf "Leaf") {
                $acfText = Get-Content -LiteralPath $acf -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
                if (-not [string]::IsNullOrEmpty($acfText)) {
                    $m = [regex]::Match($acfText, '"installdir"\s+"([^"]+)"')
                    if ($m.Success) {
                        $dir = Join-Path $sa ("common\" + $m.Groups[1].Value)
                        if (Test-LiteralExists (Join-Path $dir "Synthetik2.exe") "Leaf") {
                            return $dir
                        }
                    }
                }
            }
            $direct = Join-Path $sa "common\SYNTHETIK 2"
            if (Test-LiteralExists (Join-Path $direct "Synthetik2.exe") "Leaf") {
                return $direct
            }
        } catch {
            # Ignore inaccessible or unmounted drives
        }
    }
    return ""
}

try {
    $running = Get-Process -Name "Synthetik2" -ErrorAction SilentlyContinue
    if ($running) {
        throw "Synthetik2.exe is currently running. Please close the game before uninstalling S2CoopPlus."
    }

    if ([string]::IsNullOrWhiteSpace($GameDir) -and -not [string]::IsNullOrWhiteSpace($env:SYNTHETIK2_GAME_DIR)) {
        $GameDir = $env:SYNTHETIK2_GAME_DIR
    }
    if ([string]::IsNullOrWhiteSpace($GameDir)) {
        $GameDir = Find-Synthetik2GameDir
    }
    if (-not [string]::IsNullOrWhiteSpace($GameDir)) {
        $GameDir = $GameDir.TrimEnd("\", "/")
    }
    if ([string]::IsNullOrWhiteSpace($GameDir) -or -not (Test-LiteralExists (Join-Path $GameDir "Synthetik2.exe") "Leaf")) {
        throw "Could not auto-detect Synthetik 2 folder. Re-run with: -GameDir `"C:\Path\To\SYNTHETIK 2`""
    }

    if ([string]::IsNullOrWhiteSpace($AppDataDir) -and -not [string]::IsNullOrWhiteSpace($env:SYNTHETIK2_APPDATA_DIR)) {
        $AppDataDir = $env:SYNTHETIK2_APPDATA_DIR
    }
    if ([string]::IsNullOrWhiteSpace($AppDataDir)) {
        $userProfile = [Environment]::GetFolderPath("UserProfile")
        $AppDataDir = Join-Path $userProfile "AppData\LocalLow\FlowFire\Synthetik2"
    }
    $AppDataDir = $AppDataDir.TrimEnd("\", "/")

    $depotDst = Join-Path $AppDataDir "Depots\777001_1001"
    $depotSel = Join-Path $AppDataDir "DepotSelection.json"
    $origBackup = Join-Path $AppDataDir ".s2coopplus_backup\DepotSelection.json.orig"

    Write-Host "[S2CoopPlus] Removing mod from: $GameDir"

    if ($DryRun) {
        Write-Host "[S2CoopPlus] DRY-RUN: Would remove version.dll, S2CoopPlus.dll, S2CoopPlus.ini, S2CoopPlus.log, S2CoopPlus-prev.log, $depotDst, and restore $depotSel."
        exit 0
    }

    foreach ($f in @("version.dll", "S2CoopPlus.dll", "S2CoopPlus.ini", "S2CoopPlus.log", "S2CoopPlus-prev.log")) {
        $p = Join-Path $GameDir $f
        if (Test-LiteralExists $p "Leaf") {
            Remove-Item -LiteralPath $p -Force
        }
    }

    if (Test-LiteralExists $depotDst "Container") {
        Remove-Item -LiteralPath $depotDst -Recurse -Force
    }

    if (Test-LiteralExists $origBackup "Leaf") {
        Copy-Item -LiteralPath $origBackup -Destination $depotSel -Force
    } elseif (Test-LiteralExists $depotSel "Leaf") {
        try {
            $raw = Get-Content -LiteralPath $depotSel -Raw -Encoding UTF8
            if (-not [string]::IsNullOrWhiteSpace($raw)) {
                $model = $raw | ConvertFrom-Json
                $kept = New-Object System.Collections.ArrayList
                $existingDepots = Get-PropValue $model "SelectedDepots"
                if ($null -ne $existingDepots) {
                    foreach ($item in @($existingDepots)) {
                        if ($null -eq $item) { continue }
                        $itemId = Get-PropValue $item "ID"
                        $itemName = Get-PropValue $item "DepotName"
                        $isMod = ($null -ne $itemId -and (Get-PropValue $itemId "CreatorID") -eq 777001 -and (Get-PropValue $itemId "ID") -eq 1001) -or ($itemName -eq "S2CoopPlus")
                        if (-not $isMod) {
                            [void]$kept.Add($item)
                        }
                    }
                }
                $finalModel = [pscustomobject]@{
                    '$type' = "FlowFire.Framework.AssetManagement.Depots.DepotSelectorModel, Framework"
                    SelectedDepots = @($kept.ToArray())
                }
                $jsonOut = ($finalModel | ConvertTo-Json -Depth 10) + "`r`n"
                $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                [System.IO.File]::WriteAllText($depotSel, $jsonOut, $utf8NoBom)
            }
        } catch {
            Write-Warning "Could not update DepotSelection.json: $($_.Exception.Message)"
        }
    }

    Write-Host "[S2CoopPlus] Uninstalled cleanly. Stock Synthetik 2 files untouched."
} catch {
    Write-Host ""
    Write-Host ("[S2CoopPlus] ERROR: " + $_.Exception.Message) -ForegroundColor Red
    if ($_.ScriptStackTrace) {
        Write-Host $_.ScriptStackTrace -ForegroundColor DarkGray
    }
    exit 1
}
