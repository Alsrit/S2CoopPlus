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
            $acf = Join-Path $sa ("appmanifest_" + $AppId + ".acf")
            if (Test-LiteralExists $acf "Leaf") {
                $acfText = Get-Content -LiteralPath $acf -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
                if (-not [string]::IsNullOrEmpty($acfText)) {
                    $m = [regex]::Match($acfText, '"installdir"\s+"([^"]+)"')
                    if ($m.Success) {
                        $dir = Join-Path $sa ("common\" + $m.Groups[1].Value)
                        if (Test-LiteralExists (Join-Path $dir "Synthetik2.exe") "Leaf") {
                            return [pscustomobject]@{ GameDir = $dir; SteamApps = $sa }
                        }
                    }
                }
            }
            $direct = Join-Path $sa "common\SYNTHETIK 2"
            if (Test-LiteralExists (Join-Path $direct "Synthetik2.exe") "Leaf") {
                return [pscustomobject]@{ GameDir = $direct; SteamApps = $sa }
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
                        return [pscustomobject]@{ GameDir = $dir; SteamApps = "" }
                    }
                }
            }
        }
    } catch {
        # Ignore direct folder scan errors
    }
    return [pscustomobject]@{ GameDir = ""; SteamApps = "" }
}

function Get-SteamBuildId {
    param([string]$SteamAppsDir)
    if ([string]::IsNullOrWhiteSpace($SteamAppsDir)) {
        return "unknown"
    }
    try {
        $acf = Join-Path $SteamAppsDir ("appmanifest_" + $AppId + ".acf")
        if (-not (Test-LiteralExists $acf "Leaf")) {
            return "unknown"
        }
        $acfText = Get-Content -LiteralPath $acf -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
        if (-not [string]::IsNullOrEmpty($acfText)) {
            $m = [regex]::Match($acfText, '"buildid"\s+"([^"]+)"')
            if ($m.Success) {
                return $m.Groups[1].Value
            }
        }
    } catch {
        # Ignore manifest read errors
    }
    return "unknown"
}

function Get-FileIntegrityLine {
    param([string]$FilePath)
    if (-not (Test-LiteralExists $FilePath "Leaf")) {
        return "MISSING"
    }
    try {
        $info = Get-Item -LiteralPath $FilePath
        $hash = (Get-FileHash -LiteralPath $FilePath -Algorithm SHA256).Hash.ToLowerInvariant()
        return "$hash  ($($info.Length) bytes)"
    } catch {
        return ("UNREADABLE (" + $_.Exception.Message + ")")
    }
}

function Get-WindowsBuildInfo {
    $verStr = [System.Environment]::OSVersion.VersionString
    $cvPath = "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion"
    try {
        if (Test-Path -LiteralPath $cvPath) {
            $cv = Get-ItemProperty -LiteralPath $cvPath -ErrorAction SilentlyContinue
            if ($null -ne $cv) {
                $prod = Get-PropValue $cv "ProductName"
                $disp = Get-PropValue $cv "DisplayVersion"
                if ([string]::IsNullOrWhiteSpace($disp)) {
                    $disp = Get-PropValue $cv "ReleaseId"
                }
                $bld = Get-PropValue $cv "CurrentBuild"
                $ubr = Get-PropValue $cv "UBR"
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
    } catch {
        # Fall back to OSVersion string
    }
    return $verStr
}

function New-ZipFromStaging {
    param([string]$StageRootDir, [string]$StageBundleDir, [string]$DestZipPath)
    $outParent = Split-Path -Parent $DestZipPath
    if (-not [string]::IsNullOrWhiteSpace($outParent) -and -not (Test-LiteralExists $outParent "Container")) {
        New-Item -ItemType Directory -Force -Path $outParent | Out-Null
    }
    if (Test-LiteralExists $DestZipPath "Leaf") {
        Remove-Item -LiteralPath $DestZipPath -Force
    }
    try {
        Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
        [System.IO.Compression.ZipFile]::CreateFromDirectory($StageRootDir, $DestZipPath)
    } catch {
        Compress-Archive -LiteralPath $StageBundleDir -DestinationPath $DestZipPath -Force
    }
}

try {
    $scriptDir = if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $PSScriptRoot
    } else {
        Split-Path -Parent $MyInvocation.MyCommand.Path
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
        $GameDir = $GameDir.TrimEnd("\", "/")
        $commonDir = Split-Path -Parent $GameDir
        if (-not [string]::IsNullOrWhiteSpace($commonDir)) {
            $parentSa = Split-Path -Parent $commonDir
            if (-not [string]::IsNullOrWhiteSpace($parentSa) -and (Test-LiteralExists (Join-Path $parentSa ("appmanifest_" + $AppId + ".acf")) "Leaf")) {
                $steamAppsDir = $parentSa
            }
        }
    }

    if ([string]::IsNullOrWhiteSpace($AppDataDir)) {
        $userProfile = [Environment]::GetFolderPath("UserProfile")
        $AppDataDir = Join-Path $userProfile "AppData\LocalLow\FlowFire\Synthetik2"
    }
    $AppDataDir = $AppDataDir.TrimEnd("\", "/")

    if ([string]::IsNullOrWhiteSpace($GameDir) -and -not (Test-LiteralExists $AppDataDir "Container")) {
        throw "Could not auto-detect Synthetik 2 folder or AppData. Re-run with -GameDir `"C:\Path\To\SYNTHETIK 2`""
    }

    $tsUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    $tsFile = (Get-Date).ToString("yyyyMMdd-HHmmss")
    $bundleName = "S2CoopPlus-Logs-$tsFile"

    $outPathExplicit = -not [string]::IsNullOrWhiteSpace($OutPath)
    if (-not $outPathExplicit) {
        $desktopDir = [Environment]::GetFolderPath("Desktop")
        $baseOutDir = if (-not [string]::IsNullOrWhiteSpace($desktopDir) -and (Test-LiteralExists $desktopDir "Container")) {
            $desktopDir
        } else {
            $scriptDir
        }
        $OutPath = Join-Path $baseOutDir ($bundleName + ".zip")
    }

    $collectItems = New-Object System.Collections.Generic.List[object]
    $missingItems = New-Object System.Collections.Generic.List[string]
    $crashMetaLines = New-Object System.Collections.Generic.List[string]

    $addCandidate = {
        param([string]$SrcPath, [string]$RelPath)
        if (Test-LiteralExists $SrcPath "Leaf") {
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

    & $addCandidate $gameLogPath "S2CoopPlus.log"
    & $addCandidate $gamePrevLogPath "S2CoopPlus-prev.log"
    & $addCandidate $gameIniPath "S2CoopPlus.ini"
    & $addCandidate (Join-Path $AppDataDir "Player.log") "Player.log"
    & $addCandidate (Join-Path $AppDataDir "Player-prev.log") "Player-prev.log"
    & $addCandidate (Join-Path $AppDataDir "DepotSelection.json") "DepotSelection.json"

    $scanCrashRoot = {
        param([string]$CrashRoot, [string]$Tag)
        if (-not (Test-LiteralExists $CrashRoot "Container")) {
            return
        }
        $dirs = @(Get-ChildItem -LiteralPath $CrashRoot -Directory -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTimeUtc -Descending |
            Select-Object -First $MaxCrashDirs)
        foreach ($d in $dirs) {
            if ($null -eq $d) { continue }
            $files = @(Get-ChildItem -LiteralPath $d.FullName -File -ErrorAction SilentlyContinue | Sort-Object Name)
            foreach ($f in $files) {
                if ($null -eq $f) { continue }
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

    & $scanCrashRoot (Join-Path $AppDataDir "Crashes") "appdata"
    $localTemp = [Environment]::GetFolderPath("LocalApplicationData")
    if (-not [string]::IsNullOrWhiteSpace($localTemp)) {
        & $scanCrashRoot (Join-Path $localTemp "Temp\FlowFire\Synthetik2\Crashes") "temp"
    }

    $depotDir = Join-Path $AppDataDir "Depots\777001_1001"
    $depotCount = 0
    if (Test-LiteralExists $depotDir "Container") {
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
            if (-not (Test-LiteralExists $dstParent "Container")) {
                New-Item -ItemType Directory -Force -Path $dstParent | Out-Null
            }
            try {
                Copy-Item -LiteralPath $it.Src -Destination $dst -Force
            } catch {
                Write-Warning "Could not copy $($it.Rel): $($_.Exception.Message)"
            }
        }

        try {
            New-ZipFromStaging -StageRootDir $stageRoot -StageBundleDir $stageBundle -DestZipPath $OutPath
        } catch {
            if ($outPathExplicit) {
                throw
            }
            $fallbackOut = Join-Path $scriptDir ($bundleName + ".zip")
            try {
                New-ZipFromStaging -StageRootDir $stageRoot -StageBundleDir $stageBundle -DestZipPath $fallbackOut
                $OutPath = $fallbackOut
            } catch {
                $tempOut = Join-Path ([System.IO.Path]::GetTempPath()) ($bundleName + ".zip")
                New-ZipFromStaging -StageRootDir $stageRoot -StageBundleDir $stageBundle -DestZipPath $tempOut
                $OutPath = $tempOut
            }
        }
    } finally {
        if (Test-LiteralExists $stageRoot "Container") {
            Remove-Item -LiteralPath $stageRoot -Recurse -Force -ErrorAction SilentlyContinue
        }
    }

    $outInfo = Get-Item -LiteralPath $OutPath
    Write-Host "[S2CoopPlus] Log archive created: $OutPath ($($outInfo.Length) bytes)"
    Write-Host "[S2CoopPlus] Included $($collectItems.Count) log/config file(s) + diagnostics.txt."
} catch {
    Write-Host ""
    Write-Host ("[S2CoopPlus] ERROR: " + $_.Exception.Message) -ForegroundColor Red
    if ($_.ScriptStackTrace) {
        Write-Host $_.ScriptStackTrace -ForegroundColor DarkGray
    }
    exit 1
}
