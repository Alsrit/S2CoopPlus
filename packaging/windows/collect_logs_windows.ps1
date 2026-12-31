<#
.SYNOPSIS
    Collects S2CoopPlus and Synthetik 2 diagnostic logs into a ZIP archive (Windows Steam).
.PARAMETER GameDir
    Optional explicit path to the "SYNTHETIK 2" Steam folder.
.PARAMETER AppDataDir
    Optional explicit path to FlowFire\Synthetik2 AppData\LocalLow folder.
.PARAMETER OutPath
    Optional output ZIP path. Defaults to Desktop\S2CoopPlus-Logs-YYYYMMDD-HHMMSS.zip.
.PARAMETER DryRun
    If set, prints detected paths and diagnostics summary without creating a ZIP archive.
#>
[CmdletBinding()]
param(
    [string]$GameDir = "",
    [string]$AppDataDir = "",
    [string]$OutPath = "",
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"
$AppId = "1471410"
$MaxCrashBytes = 25MB
$MaxCrashDirs = 3

function Redact-UserPath {
    param([string]$PathValue)
    if ([string]::IsNullOrWhiteSpace($PathValue)) {
        return "NOT FOUND"
    }
    $userProf = [Environment]::GetFolderPath("UserProfile")
    if (-not [string]::IsNullOrWhiteSpace($userProf) -and $PathValue.StartsWith($userProf, [System.StringComparison]::OrdinalIgnoreCase)) {
        return "%USERPROFILE%" + $PathValue.Substring($userProf.Length)
    }
    return $PathValue
}

function Find-Synthetik2Install {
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
        $acf = Join-Path $sa ("appmanifest_" + $AppId + ".acf")
        if (Test-Path $acf) {
            $acfText = Get-Content -Path $acf -Raw -Encoding UTF8
            $m = [regex]::Match($acfText, '"installdir"\s+"([^"]+)"')
            if ($m.Success) {
                $dir = Join-Path $sa ("common\" + $m.Groups[1].Value)
                if (Test-Path (Join-Path $dir "Synthetik2.exe")) {
                    return [pscustomobject]@{ GameDir = $dir; SteamApps = $sa }
                }
            }
        }
        $direct = Join-Path $sa "common\SYNTHETIK 2"
        if (Test-Path (Join-Path $direct "Synthetik2.exe")) {
            return [pscustomobject]@{ GameDir = $direct; SteamApps = $sa }
        }
    }
    return [pscustomobject]@{ GameDir = ""; SteamApps = "" }
}

function Get-SteamBuildId {
    param([string]$SteamAppsDir)
    if ([string]::IsNullOrWhiteSpace($SteamAppsDir)) {
        return "unknown"
    }
    $acf = Join-Path $SteamAppsDir ("appmanifest_" + $AppId + ".acf")
    if (-not (Test-Path $acf)) {
        return "unknown"
    }
    $acfText = Get-Content -Path $acf -Raw -Encoding UTF8
    $m = [regex]::Match($acfText, '"buildid"\s+"([^"]+)"')
    if ($m.Success) {
        return $m.Groups[1].Value
    }
    return "unknown"
}

function Get-FileIntegrityLine {
    param([string]$FilePath)
    if ([string]::IsNullOrWhiteSpace($FilePath) -or -not (Test-Path -LiteralPath $FilePath -PathType Leaf)) {
        return "MISSING"
    }
    $info = Get-Item -LiteralPath $FilePath
    $hash = (Get-FileHash -LiteralPath $FilePath -Algorithm SHA256).Hash.ToLowerInvariant()
    return "$hash  ($($info.Length) bytes)"
}

function Get-WindowsBuildInfo {
    $verStr = [System.Environment]::OSVersion.VersionString
    $cvPath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion"
    if (Test-Path $cvPath) {
        $cv = Get-ItemProperty -Path $cvPath -ErrorAction SilentlyContinue
        if ($cv) {
            $prod = $cv.ProductName
            $disp = $cv.DisplayVersion
            $bld = $cv.CurrentBuild
            $ubr = $cv.UBR
            $parts = @()
            if ($prod) { $parts += $prod }
            if ($disp) { $parts += $disp }
            if ($bld) {
                if ($null -ne $ubr) { $parts += "Build $bld.$ubr" } else { $parts += "Build $bld" }
            }
            if ($parts.Count -gt 0) {
                return ($parts -join " ")
            }
        }
    }
    return $verStr
}

if ([string]::IsNullOrWhiteSpace($GameDir) -and -not [string]::IsNullOrWhiteSpace($env:SYNTHETIK2_GAME_DIR)) {
    $GameDir = $env:SYNTHETIK2_GAME_DIR
}
if ([string]::IsNullOrWhiteSpace($AppDataDir) -and -not [string]::IsNullOrWhiteSpace($env:SYNTHETIK2_APPDATA_DIR)) {
    $AppDataDir = $env:SYNTHETIK2_APPDATA_DIR
}

$steamAppsDir = ""
if ([string]::IsNullOrWhiteSpace($GameDir)) {
    $detected = Find-Synthetik2Install
    $GameDir = $detected.GameDir
    $steamAppsDir = $detected.SteamApps
} else {
    $commonDir = Split-Path -Parent $GameDir
    if (-not [string]::IsNullOrWhiteSpace($commonDir)) {
        $parentSa = Split-Path -Parent $commonDir
        if (-not [string]::IsNullOrWhiteSpace($parentSa) -and (Test-Path (Join-Path $parentSa ("appmanifest_" + $AppId + ".acf")))) {
            $steamAppsDir = $parentSa
        }
    }
}

if ([string]::IsNullOrWhiteSpace($AppDataDir)) {
    $userProfile = [Environment]::GetFolderPath("UserProfile")
    $AppDataDir = Join-Path $userProfile "AppData\LocalLow\FlowFire\Synthetik2"
}

if ([string]::IsNullOrWhiteSpace($GameDir) -and -not (Test-Path $AppDataDir)) {
    throw "Could not auto-detect Synthetik 2 folder or AppData. Re-run with -GameDir `"C:\Path\To\SYNTHETIK 2`""
}

$tsUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
$tsFile = (Get-Date).ToString("yyyyMMdd-HHmmss")
$bundleName = "S2CoopPlus-Logs-$tsFile"

if ([string]::IsNullOrWhiteSpace($OutPath)) {
    $desktopDir = [Environment]::GetFolderPath("Desktop")
    $baseOutDir = if (-not [string]::IsNullOrWhiteSpace($desktopDir) -and (Test-Path $desktopDir)) {
        $desktopDir
    } else {
        Split-Path -Parent $MyInvocation.MyCommand.Path
    }
    $OutPath = Join-Path $baseOutDir ($bundleName + ".zip")
}

$collectItems = New-Object System.Collections.Generic.List[object]
$missingItems = New-Object System.Collections.Generic.List[string]
$crashMetaLines = New-Object System.Collections.Generic.List[string]

function Add-CollectCandidate {
    param([string]$SrcPath, [string]$RelPath)
    if (-not [string]::IsNullOrWhiteSpace($SrcPath) -and (Test-Path -LiteralPath $SrcPath -PathType Leaf)) {
        $collectItems.Add([pscustomobject]@{ Src = $SrcPath; Rel = $RelPath })
    } else {
        $missingItems.Add($RelPath)
    }
}

$gameLogPath     = if ($GameDir) { Join-Path $GameDir "S2CoopPlus.log" } else { "" }
$gamePrevLogPath = if ($GameDir) { Join-Path $GameDir "S2CoopPlus-prev.log" } else { "" }
$gameIniPath     = if ($GameDir) { Join-Path $GameDir "S2CoopPlus.ini" } else { "" }
$gameVerDllPath  = if ($GameDir) { Join-Path $GameDir "version.dll" } else { "" }
$gameModDllPath  = if ($GameDir) { Join-Path $GameDir "S2CoopPlus.dll" } else { "" }

Add-CollectCandidate -SrcPath $gameLogPath -RelPath "S2CoopPlus.log"
Add-CollectCandidate -SrcPath $gamePrevLogPath -RelPath "S2CoopPlus-prev.log"
Add-CollectCandidate -SrcPath $gameIniPath -RelPath "S2CoopPlus.ini"
Add-CollectCandidate -SrcPath (Join-Path $AppDataDir "Player.log") -RelPath "Player.log"
Add-CollectCandidate -SrcPath (Join-Path $AppDataDir "Player-prev.log") -RelPath "Player-prev.log"
Add-CollectCandidate -SrcPath (Join-Path $AppDataDir "DepotSelection.json") -RelPath "DepotSelection.json"

function Scan-CrashRoot {
    param([string]$CrashRoot, [string]$Tag)
    if ([string]::IsNullOrWhiteSpace($CrashRoot) -or -not (Test-Path -LiteralPath $CrashRoot -PathType Container)) {
        return
    }
    $dirs = Get-ChildItem -LiteralPath $CrashRoot -Directory -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTimeUtc -Descending |
        Select-Object -First $MaxCrashDirs
    foreach ($d in $dirs) {
        $files = Get-ChildItem -LiteralPath $d.FullName -File -ErrorAction SilentlyContinue | Sort-Object Name
        foreach ($f in $files) {
            $ext = $f.Extension.ToLowerInvariant()
            $nameLower = $f.Name.ToLowerInvariant()
            $rel = "crashes\$($Tag)_$($d.Name)\$($f.Name)"
            $mtime = $f.LastWriteTimeUtc.ToString("yyyy-MM-ddTHH:mm:ssZ")
            $isTextReport = ($nameLower -in @("error.log", "report.ini", "crash.txt")) -or ($ext -in @(".log", ".txt"))
            if ($isTextReport -and $f.Length -le $MaxCrashBytes) {
                $collectItems.Add([pscustomobject]@{ Src = $f.FullName; Rel = $rel })
            } elseif ($isTextReport) {
                $crashMetaLines.Add("  skipped_large: $rel ($($f.Length) bytes, mtime=$mtime)")
            } else {
                $crashMetaLines.Add("  metadata_only: $rel ($($f.Length) bytes, mtime=$mtime)")
            }
        }
    }
}

Scan-CrashRoot -CrashRoot (Join-Path $AppDataDir "Crashes") -Tag "appdata"
$localTemp = [Environment]::GetFolderPath("LocalApplicationData")
if (-not [string]::IsNullOrWhiteSpace($localTemp)) {
    Scan-CrashRoot -CrashRoot (Join-Path $localTemp "Temp\FlowFire\Synthetik2\Crashes") -Tag "temp"
}

$depotDir = Join-Path $AppDataDir "Depots\777001_1001"
$depotCount = 0
if (Test-Path -LiteralPath $depotDir -PathType Container) {
    $depotCount = (Get-ChildItem -LiteralPath $depotDir -Recurse -File -ErrorAction SilentlyContinue | Measure-Object).Count
}

$eventsJsonPath = Join-Path $depotDir "S2CoopPlus_events.json"

$diagLines = New-Object System.Collections.Generic.List[string]
$diagLines.Add("S2CoopPlus Diagnostic Summary (Windows Steam)")
$diagLines.Add("=============================================")
$diagLines.Add("Collected UTC           : $tsUtc")
$diagLines.Add("OS                      : $(Get-WindowsBuildInfo)")
$diagLines.Add("Steam AppID             : $AppId")
$diagLines.Add("Steam BuildID           : $(Get-SteamBuildId -SteamAppsDir $steamAppsDir)")
$diagLines.Add("Game Dir                : $(Redact-UserPath $GameDir)")
$diagLines.Add("AppData Dir             : $(Redact-UserPath $AppDataDir)")
$diagLines.Add("Depot 777001_1001 Files : $depotCount")
$diagLines.Add("")
$diagLines.Add("File Integrity (SHA-256)")
$diagLines.Add("------------------------")
$diagLines.Add("version.dll            : $(Get-FileIntegrityLine $gameVerDllPath)")
$diagLines.Add("S2CoopPlus.dll         : $(Get-FileIntegrityLine $gameModDllPath)")
$diagLines.Add("S2CoopPlus.ini         : $(Get-FileIntegrityLine $gameIniPath)")
$diagLines.Add("S2CoopPlus_events.json : $(Get-FileIntegrityLine $eventsJsonPath)")
$diagLines.Add("")
$diagLines.Add("Collected Files")
$diagLines.Add("---------------")
foreach ($it in $collectItems) {
    $diagLines.Add("  + $($it.Rel)")
}
if ($missingItems.Count -gt 0) {
    $diagLines.Add("")
    $diagLines.Add("Not Present (Skipped)")
    $diagLines.Add("---------------------")
    foreach ($m in $missingItems) {
        $diagLines.Add("  - $m")
    }
}
if ($crashMetaLines.Count -gt 0) {
    $diagLines.Add("")
    $diagLines.Add("Crash Dump Metadata (Binaries Not Bundled)")
    $diagLines.Add("------------------------------------------")
    foreach ($cm in $crashMetaLines) {
        $diagLines.Add($cm)
    }
}
$diagText = ($diagLines -join "`r`n") + "`r`n"

Write-Host "[S2CoopPlus] GameDir    : $(Redact-UserPath $GameDir)"
Write-Host "[S2CoopPlus] AppDataDir : $(Redact-UserPath $AppDataDir)"
Write-Host "[S2CoopPlus] Output     : $OutPath"

if ($DryRun) {
    Write-Host "[S2CoopPlus] DRY-RUN: No archive will be created."
    Write-Host ""
    Write-Host $diagText
    exit 0
}

$stageRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("s2cp_logs_" + [System.Guid]::NewGuid().ToString("N"))
$stageBundle = Join-Path $stageRoot $bundleName
try {
    New-Item -ItemType Directory -Force -Path $stageBundle | Out-Null
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText((Join-Path $stageBundle "diagnostics.txt"), $diagText, $utf8NoBom)

    foreach ($it in $collectItems) {
        $dst = Join-Path $stageBundle $it.Rel
        $dstParent = Split-Path -Parent $dst
        if (-not (Test-Path -LiteralPath $dstParent)) {
            New-Item -ItemType Directory -Force -Path $dstParent | Out-Null
        }
        try {
            Copy-Item -LiteralPath $it.Src -Destination $dst -Force
        } catch {
            Write-Warning "Could not copy $($it.Rel): $($_.Exception.Message)"
        }
    }

    $outParent = Split-Path -Parent $OutPath
    if (-not [string]::IsNullOrWhiteSpace($outParent) -and -not (Test-Path -LiteralPath $outParent)) {
        New-Item -ItemType Directory -Force -Path $outParent | Out-Null
    }
    if (Test-Path -LiteralPath $OutPath) {
        Remove-Item -LiteralPath $OutPath -Force
    }
    Compress-Archive -Path $stageBundle -DestinationPath $OutPath -Force
} finally {
    if (Test-Path -LiteralPath $stageRoot) {
        Remove-Item -LiteralPath $stageRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

$outInfo = Get-Item -LiteralPath $OutPath
Write-Host "[S2CoopPlus] Log archive created: $OutPath ($($outInfo.Length) bytes)"
Write-Host "[S2CoopPlus] Included $($collectItems.Count) log/config file(s) + diagnostics.txt."
