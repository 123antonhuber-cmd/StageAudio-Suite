# Build, test, and package the entire StageAudio Suite (Windows x64 Release)
param(
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [switch]$CleanObjs
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$ScriptParent = Split-Path -Parent $PSScriptRoot
if ((Test-Path (Join-Path $ScriptParent 'StagePlayerPro\CMakeLists.txt')) -and (Test-Path (Join-Path $ScriptParent 'StageLight\CMakeLists.txt'))) {
    $ScratchRoot = $ScriptParent
} else {
    $ScratchRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
}
$ReleaseDir  = Join-Path $ScratchRoot 'StageAudio_Releases'
$StagingRoot = Join-Path $ReleaseDir '_staging'

$VcvarsCandidates = @(
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat'
)
$Vcvars64 = $VcvarsCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $Vcvars64) {
    $Vcvars64 = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
}

$IsccCandidates = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
    'C:\Program Files\Inno Setup 6\ISCC.exe'
)
$IsccExe = $IsccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $IsccExe) {
    $cmd = Get-Command iscc -ErrorAction SilentlyContinue
    if ($cmd) { $IsccExe = $cmd.Source }
}
if (-not $IsccExe) {
    throw "ISCC.exe (Inno Setup 6) not found!"
}

$DotnetCandidates = @(
    "$env:USERPROFILE\.dotnet\dotnet.exe",
    'C:\Program Files\dotnet\dotnet.exe'
)
$DotnetExe = $DotnetCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $DotnetExe) {
    $dnCmd = Get-Command dotnet -ErrorAction SilentlyContinue
    if ($dnCmd) { $DotnetExe = $dnCmd.Source }
}

Write-Host "Using ISCC: $IsccExe" -ForegroundColor Cyan
if ($DotnetExe) { Write-Host "Using dotnet: $DotnetExe" -ForegroundColor Cyan }

if (Test-Path $ReleaseDir) {
    Remove-Item -Recurse -Force $ReleaseDir
}
New-Item -ItemType Directory -Force -Path $ReleaseDir, $StagingRoot | Out-Null

# Helper to build a JUCE/VS2022 project
function Build-VsProject([string]$ProjectDir, [string]$AppTarget, [string]$TestTarget, [switch]$CleanProObjs) {
    Write-Host "`n=== Configuring & Building $AppTarget ===" -ForegroundColor Yellow
    Push-Location $ProjectDir
    try {
        if ($CleanProObjs) {
            foreach ($dirName in @("$AppTarget.dir\Release", "$TestTarget.dir\Release")) {
                $objDir = Join-Path $ProjectDir "build\$dirName"
                if (Test-Path $objDir) {
                    Get-ChildItem $objDir -Filter '*.obj' | Where-Object { $_.Name -notlike 'juce_*.obj' } | Remove-Item -Force
                }
            }
        }

        $cmakeArgs = @('-S', '.', '-B', 'build')
        if (Test-Path (Join-Path $ScratchRoot 'StagePlayer\build\_deps\juce-src\CMakeLists.txt')) {
            $cmakeArgs += '-DFETCHCONTENT_FULLY_DISCONNECTED=ON'
        }
        & cmake @cmakeArgs
        if ($LASTEXITCODE -ne 0) { throw "CMake configure failed for $AppTarget" }

        & cmake --build build --config Release --target $AppTarget $TestTarget --parallel
        if ($LASTEXITCODE -ne 0) { throw "CMake build failed for $AppTarget" }
    }
    finally {
        Pop-Location
    }
}

$HasStagePlayerStd = Test-Path (Join-Path $ScratchRoot 'StagePlayer\CMakeLists.txt')

if (-not $SkipBuild) {
    # 1. Build StagePlayer (Standard, falls im Verzeichnis vorhanden)
    if ($HasStagePlayerStd) {
        Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StagePlayer') -AppTarget 'StagePlayer' -TestTarget 'StagePlayerTests'
    }

    # 2. Build StagePlayerPro
    if ($CleanObjs) {
        Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StagePlayerPro') -AppTarget 'StagePlayerPro' -TestTarget 'StagePlayerProTests' -CleanProObjs
    } else {
        Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StagePlayerPro') -AppTarget 'StagePlayerPro' -TestTarget 'StagePlayerProTests'
    }

    # 3. Build StageSync
    if ($CleanObjs) {
        Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StageSync') -AppTarget 'StageSync' -TestTarget 'StageSyncTests' -CleanProObjs
    } else {
        Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StageSync') -AppTarget 'StageSync' -TestTarget 'StageSyncTests'
    }

    # 3b. Build StageRec
    if (Test-Path (Join-Path $ScratchRoot 'StageRec\CMakeLists.txt')) {
        if ($CleanObjs) {
            Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StageRec') -AppTarget 'StageRec' -TestTarget 'StageRecTests' -CleanProObjs
        } else {
            Build-VsProject -ProjectDir (Join-Path $ScratchRoot 'StageRec') -AppTarget 'StageRec' -TestTarget 'StageRecTests'
        }
    }

    # 4. Build StageLight (NMake Makefiles via vcvars64)
    Write-Host "`n=== Configuring & Building StageLight ===" -ForegroundColor Yellow
    $StageLightDir = Join-Path $ScratchRoot 'StageLight'
    if (-not (Test-Path $Vcvars64)) {
        throw "vcvars64.bat not found at $Vcvars64"
    }
    $stageLightCmd = "call `"$Vcvars64`" && cd /d `"$StageLightDir`" && cmake -S . -B build && cmake --build build --config Release --parallel"
    cmd /c $stageLightCmd
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed for StageLight" }

    # 5. Build & Publish WaveDeck (.NET 8 WPF single-file)
    if (Test-Path (Join-Path $ScratchRoot 'WaveDeck\WaveDeck.csproj')) {
        if (-not $DotnetExe) {
            throw ".NET 8 SDK (dotnet.exe) not found! Install .NET 8 SDK or place it under $env:USERPROFILE\.dotnet\dotnet.exe."
        }
        Write-Host "`n=== Building & Publishing WaveDeck ===" -ForegroundColor Yellow
        $WaveDeckDir = Join-Path $ScratchRoot 'WaveDeck'
        & $DotnetExe publish (Join-Path $WaveDeckDir 'WaveDeck.csproj') -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true -o (Join-Path $WaveDeckDir 'publish')
        if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed for WaveDeck" }

        & $DotnetExe build (Join-Path $WaveDeckDir 'WaveDeckTests\WaveDeckTests.csproj') -c Release -o (Join-Path $WaveDeckDir 'WaveDeckTests\out')
        if ($LASTEXITCODE -ne 0) { throw "dotnet build failed for WaveDeckTests" }
    }
} else {
    $StageLightDir = Join-Path $ScratchRoot 'StageLight'
}

$StageLightExe = Join-Path $StageLightDir 'build\StageLight.exe'
$StageLightTestsExe = Join-Path $StageLightDir 'build\StageLightTests.exe'
if (-not (Test-Path $StageLightExe)) {
    $StageLightExe = Join-Path $StageLightDir 'build\Release\StageLight.exe'
    $StageLightTestsExe = Join-Path $StageLightDir 'build\Release\StageLightTests.exe'
}

$Apps = @()
if ($HasStagePlayerStd) {
    $Apps += @{
        Name       = 'StagePlayer'
        Version    = '1.0.0'
        Dir        = Join-Path $ScratchRoot 'StagePlayer'
        Exe        = Join-Path $ScratchRoot 'StagePlayer\build\StagePlayer_artefacts\Release\StagePlayer.exe'
        TestExe    = Join-Path $ScratchRoot 'StagePlayer\build\StagePlayerTests_artefacts\Release\StagePlayerTests.exe'
        Iss        = Join-Path $ScratchRoot 'StagePlayer\installer\StagePlayer.iss'
        RetryFlake = $true
    }
}
$Apps += @(
    @{
        Name       = 'StagePlayerPro'
        Version    = '2.5.0'
        Dir        = Join-Path $ScratchRoot 'StagePlayerPro'
        Exe        = Join-Path $ScratchRoot 'StagePlayerPro\build\StagePlayerPro_artefacts\Release\StagePlayerPro.exe'
        TestExe    = Join-Path $ScratchRoot 'StagePlayerPro\build\StagePlayerProTests_artefacts\Release\StagePlayerProTests.exe'
        Iss        = Join-Path $ScratchRoot 'StagePlayerPro\installer\StagePlayerPro.iss'
        ManualHtml = 'StagePlayerPro_Handbuch.html'
        RetryFlake = $true
    },
    @{
        Name       = 'StageLight'
        Version    = '1.0.0'
        Dir        = $StageLightDir
        Exe        = $StageLightExe
        TestExe    = $StageLightTestsExe
        Iss        = Join-Path $StageLightDir 'installer\StageLight.iss'
        ManualHtml = 'StageLight_Handbuch.html'
        RetryFlake = $false
    },
    @{
        Name       = 'StageSync'
        Version    = '1.1.0'
        Dir        = Join-Path $ScratchRoot 'StageSync'
        Exe        = Join-Path $ScratchRoot 'StageSync\build\StageSync_artefacts\Release\StageSync.exe'
        TestExe    = Join-Path $ScratchRoot 'StageSync\build\StageSyncTests_artefacts\Release\StageSyncTests.exe'
        Iss        = Join-Path $ScratchRoot 'StageSync\installer\StageSync.iss'
        ManualHtml = 'StageSync_Handbuch.html'
        RetryFlake = $false
    }
)
if (Test-Path (Join-Path $ScratchRoot 'StageRec\CMakeLists.txt')) {
    $Apps += @{
        Name       = 'StageRec'
        Version    = '1.0.0'
        Dir        = Join-Path $ScratchRoot 'StageRec'
        Exe        = Join-Path $ScratchRoot 'StageRec\build\StageRec_artefacts\Release\StageRec.exe'
        TestExe    = Join-Path $ScratchRoot 'StageRec\build\StageRecTests_artefacts\Release\StageRecTests.exe'
        Iss        = Join-Path $ScratchRoot 'StageRec\installer\StageRec.iss'
        ManualHtml = 'StageRec_Handbuch.html'
        RetryFlake = $false
    }
}
if (Test-Path (Join-Path $ScratchRoot 'WaveDeck\WaveDeck.csproj')) {
    $Apps += @{
        Name       = 'WaveDeck'
        Version    = '1.5.0'
        Dir        = Join-Path $ScratchRoot 'WaveDeck'
        Exe        = Join-Path $ScratchRoot 'WaveDeck\publish\WaveDeck.exe'
        TestExe    = Join-Path $ScratchRoot 'WaveDeck\WaveDeckTests\out\WaveDeckTests.exe'
        Iss        = Join-Path $ScratchRoot 'WaveDeck\installer\WaveDeck.iss'
        ManualHtml = 'WaveDeck_Handbuch.html'
        RetryFlake = $false
    }
}

# 5. Run Tests
if (-not $SkipTests) {
    Write-Host "`n=== Running Unit Tests ===" -ForegroundColor Yellow
    foreach ($app in $Apps) {
        $maxAttempts = if ($app.RetryFlake) { 3 } else { 1 }
        $rc = 1
        for ($attempt = 1; $attempt -le $maxAttempts; $attempt++) {
            if ($attempt -eq 1) {
                Write-Host "--- Running $($app.Name) tests ---" -ForegroundColor Cyan
            } else {
                Write-Host "Retrying $($app.Name) tests (attempt $attempt/$maxAttempts, RedundancySyncManager timing flake guard)..." -ForegroundColor DarkYellow
                Start-Sleep -Milliseconds 500
            }
            if ($app.Name -eq 'StageLight') {
                Push-Location $app.Dir
                try {
                    & $app.TestExe
                    $rc = $LASTEXITCODE
                }
                finally { Pop-Location }
            }
            else {
                & $app.TestExe
                $rc = $LASTEXITCODE
            }
            if ($rc -eq 0) { break }
        }
        if ($rc -ne 0) {
            throw "$($app.Name) tests failed with exit code $rc"
        }
    }
}

# 6. Verify EXE Metadata & Package Portable + Installer
Write-Host "`n=== Verifying Metadata & Packaging ===" -ForegroundColor Yellow
$metaLines = New-Object System.Collections.Generic.List[string]

foreach ($app in $Apps) {
    if (-not (Test-Path $app.Exe)) { throw "Missing executable: $($app.Exe)" }
    $vi = (Get-Item $app.Exe).VersionInfo
    Write-Host ("[{0}] Product={1} | Company={2} | FileVersion={3} | ProductVersion={4}" -f $app.Name, $vi.ProductName, $vi.CompanyName, $vi.FileVersion, $vi.ProductVersion) -ForegroundColor Green
    $metaLines.Add(("{0} v{1}: Company={2}, ProductVersion={3}, FileVersion={4}" -f $app.Name, $app.Version, $vi.CompanyName, $vi.ProductVersion, $vi.FileVersion))

    # Portable Staging
    $stageDir = Join-Path $StagingRoot "$($app.Name)_v$($app.Version)"
    $docsOut  = Join-Path $stageDir 'docs'
    New-Item -ItemType Directory -Force -Path $stageDir, $docsOut | Out-Null

    Copy-Item $app.Exe -Destination $stageDir
    Copy-Item (Join-Path $app.Dir 'README.md') -Destination $stageDir
    Copy-Item (Join-Path $app.Dir 'CHANGELOG.md') -Destination $stageDir
    Copy-Item (Join-Path $app.Dir 'docs\SCHNELLSTART.md') -Destination $docsOut
    if ($app.ManualHtml) {
        Copy-Item (Join-Path $app.Dir "docs\$($app.ManualHtml)") -Destination $docsOut
    }

    if ($app.Name -eq 'StagePlayerPro') {
        Copy-Item (Join-Path $app.Dir 'docs\WING_Rack_Einrichtung_Anleitung.pdf') -Destination $docsOut
    }
    elseif ($app.Name -eq 'StageLight') {
        Copy-Item (Join-Path $app.Dir 'web') -Destination $stageDir -Recurse
        $cfgOut = Join-Path $stageDir 'config'
        New-Item -ItemType Directory -Force -Path $cfgOut | Out-Null
        Copy-Item (Join-Path $app.Dir 'config\app_config.json') -Destination $cfgOut
        Copy-Item (Join-Path $app.Dir 'config\patch.json') -Destination $cfgOut
        Copy-Item (Join-Path $app.Dir 'config\scenes.json') -Destination $cfgOut
    }

    $zipPath = Join-Path $ReleaseDir "$($app.Name)_v$($app.Version)_Windows_Portable.zip"
    Compress-Archive -Path (Join-Path $stageDir '*') -DestinationPath $zipPath -CompressionLevel Optimal

    # Compile Inno Setup Installer
    Write-Host "Compiling installer for $($app.Name)..." -ForegroundColor Cyan
    & $IsccExe "/DExePath=$($app.Exe)" "/DOutDir=$ReleaseDir" $app.Iss
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed for $($app.Name)" }
}

# Cleanup staging
Remove-Item -Recurse -Force $StagingRoot

# 7. Generate SHA256SUMS.txt & README_RELEASE.txt
$artifacts = Get-ChildItem $ReleaseDir -File | Where-Object { $_.Extension -in '.exe', '.zip' } | Sort-Object Name
$hashLines = foreach ($f in $artifacts) {
    $h = (Get-FileHash $f.FullName -Algorithm SHA256).Hash.ToLower()
    "$h  $($f.Name)"
}
$hashLines | Set-Content -Path (Join-Path $ReleaseDir 'SHA256SUMS.txt') -Encoding UTF8

$readmeRelease = @"
StageAudio Suite — Produktiv-Release (2026-12-29)
=================================================

Enthaltene Pakete:
- StagePlayer v1.0.0     (Standard Audio-/MIDI-Player)
- StagePlayer Pro v2.5.0 (Audio/MIDI + BandHelper Setlisten-Import & OSC :9000 + StageLight-Bridge + StageRec ASIO-Bridge + WING OSC & Ansage-Boost)
- StageLight v1.0.0      (FX5 USB-DMX Controller & WebSocket-Bridge Port 8090)
- StageSync v1.1.0       (3-2-1 Live-System Sync, NTFS-Snapshots, Offline USB -> Backup-PC Sync & Wiederherstellung)
- StageRec v1.0.0        (Multitrack-Recorder & Virtual Soundcheck + WING OSC ALT-Schutz)
- WaveDeck v1.5.0        (Pausen-/Zuspiel-Mediaplayer mit StageLight HTTP-Bridge: Pause Ende / Set Ende & Web-Remote)

Dokumentation:
Die vollstaendigen interaktiven HTML-Handbuecher liegen in den jeweiligen Paketen unter docs\*_Handbuch.html
(und nach Installation direkt im Startmenue unter "Handbuch (HTML)").

Windows SmartScreen-Hinweis:
Die Pakete sind fuer den eigenen Buehnenbetrieb / Band-Einsatz erstellt und nicht kostenpflichtig code-signiert.
Falls Windows beim Start "Unbekannter Herausgeber" meldet: "Weitere Informationen -> Trotzdem ausfuehren".

Verifizierte Binary-Metadaten:
$($metaLines -join "`r`n")
"@
$readmeRelease | Set-Content -Path (Join-Path $ReleaseDir 'README_RELEASE.txt') -Encoding UTF8

Write-Host "`n=== Release Suite complete! Output: $ReleaseDir ===" -ForegroundColor Green
Get-ChildItem $ReleaseDir | Select-Object Name, Length | Format-Table -AutoSize
