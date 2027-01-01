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
    [switch]$DryRun,
    [switch]$NoPause
)

$ErrorActionPreference = "Stop"

function Wait-IfInteractive {
    param([switch]$SkipPause)
    if ($SkipPause -or $DryRun) { return }
    try {
        if ([Environment]::UserInteractive -and -not [Console]::IsInputRedirected) {
            Write-Host ""
            [void](Read-Host "Press Enter to close")
        }
    } catch {
        # Ignore non-interactive hosts
    }
}

function Normalize-GameDirInput {
    param([string]$RawPath)
    if ([string]::IsNullOrWhiteSpace($RawPath)) { return "" }
    $p = $RawPath.Trim().Trim('"').Trim("'")
    if ([string]::IsNullOrWhiteSpace($p)) { return "" }
    if ($p.EndsWith("Synthetik2.exe", [System.StringComparison]::OrdinalIgnoreCase)) {
        $p = Split-Path -Parent $p
    }
    return $p.TrimEnd("\", "/")
}

function Show-FolderPicker {
    try {
        Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop
        $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
        $dlg.Description = "Select your SYNTHETIK 2 game folder (contains Synthetik2.exe)"
        $dlg.ShowNewFolderButton = $false
        $res = $dlg.ShowDialog()
        if ($res -eq [System.Windows.Forms.DialogResult]::OK -and -not [string]::IsNullOrWhiteSpace($dlg.SelectedPath)) {
            return $dlg.SelectedPath
        }
    } catch {
        try {
            $shell = New-Object -ComObject Shell.Application
            $folder = $shell.BrowseForFolder(0, "Select your SYNTHETIK 2 game folder (contains Synthetik2.exe)", 0x41)
            if ($null -ne $folder -and $null -ne $folder.Self -and -not [string]::IsNullOrWhiteSpace($folder.Self.Path)) {
                return $folder.Self.Path
            }
        } catch {
            # Ignore headless / COM unavailability
        }
    }
    return ""
}

function Prompt-Synthetik2GameDir {
    try {
        if (-not [Environment]::UserInteractive -or [Console]::IsInputRedirected) {
            return ""
        }
    } catch {
        return ""
    }

    Write-Host ""
    Write-Host "[S2CoopPlus] Could not auto-detect the SYNTHETIK 2 folder." -ForegroundColor Yellow
    Write-Host "[S2CoopPlus] Tip: in Steam, right-click SYNTHETIK 2 -> Manage -> Browse local files, then copy the path."

    while ($true) {
        Write-Host ""
        $ans = Read-Host "Paste path to SYNTHETIK 2 (or Synthetik2.exe), press Enter for Folder Picker, or type Q to cancel"
        if ($null -eq $ans) { return "" }
        $trimmed = $ans.Trim()
        if ($trimmed -match '^(?i)q(uit)?$') {
            return ""
        }

        $candidate = ""
        if ([string]::IsNullOrWhiteSpace($trimmed) -or $trimmed -match '^(?i)browse$') {
            Write-Host "[S2CoopPlus] Opening folder picker..."
            $candidate = Normalize-GameDirInput (Show-FolderPicker)
            if ([string]::IsNullOrWhiteSpace($candidate)) {
                Write-Host "[S2CoopPlus] Folder picker cancelled. You can paste the path or type Q to cancel." -ForegroundColor Yellow
                continue
            }
        } else {
            $candidate = Normalize-GameDirInput $trimmed
        }

        if (-not [string]::IsNullOrWhiteSpace($candidate) -and (Test-LiteralExists (Join-Path $candidate "Synthetik2.exe") "Leaf")) {
            return $candidate
        }

        Write-Host ("[S2CoopPlus] Synthetik2.exe was not found in: " + $candidate) -ForegroundColor Red
        Write-Host "[S2CoopPlus] Please select the exact folder containing Synthetik2.exe."
    }
}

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

    try {
        $drives = [System.IO.DriveInfo]::GetDrives()
        foreach ($drv in $drives) {
            if ($drv.DriveType -eq [System.IO.DriveType]::Fixed -and $drv.IsReady) {
                $root = $drv.Name.TrimEnd("\")
                foreach ($sub in @(
                    "Steam\steamapps",
                    "SteamLibrary\steamapps",
                    "Games\Steam\steamapps",
                    "Games\SteamLibrary\steamapps",
                    "Program Files (x86)\Steam\steamapps",
                    "Program Files\Steam\steamapps"
                )) {
                    $candidates.Add((Join-Path $root $sub))
                }
            }
        }
    } catch {
        # Ignore drive enumeration errors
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

    try {
        $drives = [System.IO.DriveInfo]::GetDrives()
        foreach ($drv in $drives) {
            if ($drv.DriveType -eq [System.IO.DriveType]::Fixed -and $drv.IsReady) {
                $root = $drv.Name.TrimEnd("\")
                foreach ($directSub in @("SYNTHETIK 2", "Games\SYNTHETIK 2")) {
                    $dir = Join-Path $root $directSub
                    if (Test-LiteralExists (Join-Path $dir "Synthetik2.exe") "Leaf") {
                        return $dir
                    }
                }
            }
        }
    } catch {
        # Ignore direct folder scan errors
    }
    return ""
}

try {
    $running = Get-Process -Name "Synthetik2" -ErrorAction SilentlyContinue
    if ($running) {
        throw "Synthetik2.exe is currently running. Please close the game before installing S2CoopPlus."
    }

    $scriptDir = if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $PSScriptRoot
    } else {
        Split-Path -Parent $MyInvocation.MyCommand.Path
    }

    $pkgBinCandidate = Join-Path $scriptDir "game\version.dll"
    $repoBinCandidate = Join-Path $scriptDir "..\..\build\win64\version.dll"
    if (Test-LiteralExists $pkgBinCandidate "Leaf") {
        $binDir = Join-Path $scriptDir "game"
        $depotSrc = Join-Path $scriptDir "Depots\777001_1001"
    } elseif (Test-LiteralExists $repoBinCandidate "Leaf") {
        $repoRoot = (Resolve-Path -LiteralPath (Join-Path $scriptDir "..\..")).ProviderPath
        $binDir = Join-Path $repoRoot "build\win64"
        $depotSrc = Join-Path $repoRoot "depot\777001_1001"
    } else {
        throw "Could not locate version.dll / S2CoopPlus.dll in .\game\ or ..\..\build\win64\. Make sure you extracted the entire ZIP archive first."
    }

    $manifestPath = Join-Path $depotSrc "Configurations\777001_1001.json"
    if (-not (Test-LiteralExists $manifestPath "Leaf")) {
        throw "Missing Depot manifest: $manifestPath"
    }
    $eventsPath = Join-Path $depotSrc "S2CoopPlus_events.json"
    if (-not (Test-LiteralExists $eventsPath "Leaf")) {
        throw "Missing event registry: $eventsPath"
    }

    if ([string]::IsNullOrWhiteSpace($GameDir) -and -not [string]::IsNullOrWhiteSpace($env:SYNTHETIK2_GAME_DIR)) {
        $GameDir = $env:SYNTHETIK2_GAME_DIR
    }
    if ([string]::IsNullOrWhiteSpace($GameDir)) {
        $GameDir = Find-Synthetik2GameDir
    }
    $GameDir = Normalize-GameDirInput $GameDir
    if (([string]::IsNullOrWhiteSpace($GameDir) -or -not (Test-LiteralExists (Join-Path $GameDir "Synthetik2.exe") "Leaf")) -and -not $DryRun) {
        $GameDir = Prompt-Synthetik2GameDir
    }
    if ([string]::IsNullOrWhiteSpace($GameDir) -or -not (Test-LiteralExists (Join-Path $GameDir "Synthetik2.exe") "Leaf")) {
        throw "Could not locate Synthetik 2 folder. Re-run with: -GameDir `"C:\Path\To\SYNTHETIK 2`""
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

    if (Test-LiteralExists $depotSel "Leaf") {
        Copy-Item -LiteralPath $depotSel -Destination (Join-Path $snapDir "DepotSelection.json") -Force
        $origBackup = Join-Path $backupRoot "DepotSelection.json.orig"
        if (-not (Test-LiteralExists $origBackup "Leaf")) {
            Copy-Item -LiteralPath $depotSel -Destination $origBackup -Force
        }
    }

    # Copy mod binaries and config (never modifying Synthetik2.exe, GameAssembly.dll, or NetFix*)
    Copy-Item -LiteralPath (Join-Path $binDir "version.dll") -Destination (Join-Path $GameDir "version.dll") -Force
    Copy-Item -LiteralPath (Join-Path $binDir "S2CoopPlus.dll") -Destination (Join-Path $GameDir "S2CoopPlus.dll") -Force

    # Install S2CoopPlus.ini while preserving user-customized values (and adding any new keys)
    $iniSrc = Join-Path $binDir "S2CoopPlus.ini"
    $iniDst = Join-Path $GameDir "S2CoopPlus.ini"
    if (Test-LiteralExists $iniDst "Leaf") {
        Copy-Item -LiteralPath $iniDst -Destination (Join-Path $snapDir "S2CoopPlus.ini") -Force
        try {
            $oldMap = @{}
            $sec = ""
            foreach ($line in (Get-Content -LiteralPath $iniDst -Encoding UTF8)) {
                $t = $line.Trim()
                if ($t -match '^\[([^\]]+)\]$') {
                    $sec = $Matches[1].Trim().ToLowerInvariant()
                } elseif ($t -match '^([^;#=\s]+)\s*=\s*(.*)$') {
                    $k = $Matches[1].Trim().ToLowerInvariant()
                    $oldMap["$sec|$k"] = $Matches[2].Trim()
                }
            }
            $tplRaw = [System.IO.File]::ReadAllText($iniSrc, [System.Text.Encoding]::UTF8)
            $eol = if ($tplRaw.Contains("`r`n")) { "`r`n" } else { "`n" }
            $tplLines = $tplRaw -split "\r?\n"
            $sec = ""
            $merged = New-Object System.Collections.Generic.List[string]
            $preservedCount = 0
            for ($idx = 0; $idx -lt $tplLines.Length; $idx++) {
                $line = $tplLines[$idx]
                $t = $line.Trim()
                if ($t -match '^\[([^\]]+)\]$') {
                    $sec = $Matches[1].Trim().ToLowerInvariant()
                    $merged.Add($line)
                } elseif ($t -match '^([^;#=\s]+)\s*=\s*(.*)$') {
                    $kOrig = $Matches[1].Trim()
                    $kLow = $kOrig.ToLowerInvariant()
                    $defVal = $Matches[2].Trim()
                    $mapKey = "$sec|$kLow"
                    if ($oldMap.ContainsKey($mapKey) -and $oldMap[$mapKey] -ne $defVal) {
                        $merged.Add($kOrig + "=" + $oldMap[$mapKey])
                        $preservedCount++
                    } else {
                        $merged.Add($line)
                    }
                } else {
                    $merged.Add($line)
                }
            }
            if ($preservedCount -gt 0) {
                $utf8NoBomIni = New-Object System.Text.UTF8Encoding($false)
                [System.IO.File]::WriteAllText($iniDst, ($merged -join $eol), $utf8NoBomIni)
                Write-Host "[S2CoopPlus] Preserved $preservedCount custom setting(s) in S2CoopPlus.ini (backup in $snapDir)."
            } else {
                Copy-Item -LiteralPath $iniSrc -Destination $iniDst -Force
            }
        } catch {
            Copy-Item -LiteralPath $iniSrc -Destination $iniDst -Force
        }
    } else {
        Copy-Item -LiteralPath $iniSrc -Destination $iniDst -Force
    }

    # Install Depot 777001_1001
    if (Test-LiteralExists $depotDst "Container") {
        Remove-Item -LiteralPath $depotDst -Recurse -Force
    }
    Copy-Item -LiteralPath $depotSrc -Destination $depotDst -Recurse -Force

    # Update DepotSelection.json idempotently
    $model = $null
    if (Test-LiteralExists $depotSel "Leaf") {
        try {
            $raw = Get-Content -LiteralPath $depotSel -Raw -Encoding UTF8
            if (-not [string]::IsNullOrWhiteSpace($raw)) {
                $model = $raw | ConvertFrom-Json
            }
        } catch {
            Write-Warning "Existing DepotSelection.json could not be parsed; recreating cleanly."
            $model = $null
        }
    }
    if ($null -eq $model) {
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
    $existingDepots = Get-PropValue $model "SelectedDepots"
    if ($null -ne $existingDepots) {
        foreach ($item in @($existingDepots)) {
            if ($null -eq $item) { continue }
            $itemId = Get-PropValue $item "ID"
            $itemName = Get-PropValue $item "DepotName"
            $isSame = $false
            if ($null -ne $itemId -and (Get-PropValue $itemId "CreatorID") -eq 777001 -and (Get-PropValue $itemId "ID") -eq 1001) {
                $isSame = $true
            } elseif ($itemName -eq "S2CoopPlus") {
                $isSame = $true
            }
            if (-not $isSame) {
                [void]$filtered.Add($item)
            }
        }
    }
    [void]$filtered.Add($newEntry)

    $finalModel = [pscustomobject]@{
        '$type' = "FlowFire.Framework.AssetManagement.Depots.DepotSelectorModel, Framework"
        SelectedDepots = @($filtered.ToArray())
    }

    $jsonOut = ($finalModel | ConvertTo-Json -Depth 10) + "`r`n"
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($depotSel, $jsonOut, $utf8NoBom)

    Write-Host "[S2CoopPlus] Installed successfully. Launch Synthetik 2 normally from Steam." -ForegroundColor Green
    Write-Host "[S2CoopPlus] In-game settings menu: press [F8] (or click the corner button in menus) for the bilingual (RU / EN) S2CoopPlus.ini editor." -ForegroundColor Cyan
    Wait-IfInteractive -SkipPause:$NoPause
} catch {
    Write-Host ""
    Write-Host ("[S2CoopPlus] ERROR: " + $_.Exception.Message) -ForegroundColor Red
    if ($_.ScriptStackTrace) {
        Write-Host $_.ScriptStackTrace -ForegroundColor DarkGray
    }
    Wait-IfInteractive -SkipPause:$NoPause
    exit 1
}
