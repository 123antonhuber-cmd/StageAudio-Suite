param(
    [switch]$DisableUsbSuspend
)

$ErrorActionPreference = 'Continue'
$stageLightRoot = Split-Path -Parent $PSScriptRoot
$scratchRoot = Split-Path -Parent $stageLightRoot
$stageLightExe = Join-Path $stageLightRoot 'build\StageLight.exe'
if (-not (Test-Path $stageLightExe)) {
    $stageLightExe = Join-Path $stageLightRoot 'StageLight.exe'
}
$stagePlayerProExe = @(
    (Join-Path $scratchRoot 'StagePlayerPro\build\StagePlayerPro_artefacts\Release\StagePlayerPro.exe'),
    (Join-Path $env:LOCALAPPDATA 'Programs\StageAudio\StagePlayerPro\StagePlayerPro.exe'),
    'C:\Program Files\StageAudio\StagePlayerPro\StagePlayerPro.exe'
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $stagePlayerProExe) {
    $stagePlayerProExe = Join-Path $scratchRoot 'StagePlayerPro\build\StagePlayerPro_artefacts\Release\StagePlayerPro.exe'
}
$stagePlayerProCfg = Join-Path $env:APPDATA 'StagePlayerPro\config.json'

Write-Host '=== StageLight & StagePlayer Pro: Buehnen-Readiness-Check ==='

if ($DisableUsbSuspend) {
    $isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    if (-not $isAdmin) {
        Write-Warning 'Fuer -DisableUsbSuspend bitte PowerShell als Administrator ausfuehren.'
    } else {
        powercfg /SETACVALUEINDEX SCHEME_CURRENT 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 | Out-Null
        powercfg /SETDCVALUEINDEX SCHEME_CURRENT 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 | Out-Null
        powercfg /S SCHEME_CURRENT | Out-Null
        Write-Host '[OK] Selektives USB-Energiesparen fuer AC/DC deaktiviert.'
    }
}

$activeScheme = (powercfg /GETACTIVESCHEME 2>$null) -join ' '
Write-Host ("Energieschema : {0}" -f $activeScheme.Trim())

$usbQuery = powercfg /Q SCHEME_CURRENT 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 2>$null
$indexMatches = @($usbQuery | Where-Object { $_ -match '0x[0-9a-fA-F]{8}\s*$' } | Select-Object -Last 2)
if ($indexMatches.Count -ge 2) {
    $acVal = ([string]$indexMatches[0] -replace '.*:\s*','').Trim()
    $dcVal = ([string]$indexMatches[1] -replace '.*:\s*','').Trim()
    $usbWarn = ($acVal -match '0x0+1$') -or ($dcVal -match '0x0+1$')
    Write-Host ("USB-Suspend   : AC=[{0}] | DC=[{1}] (0x00000000=Aus, 0x00000001=Ein)" -f $acVal, $dcVal)
    if ($usbWarn) {
        Write-Warning 'Selektives USB-Energiesparen ist aktiv! Empfehlung: Als Admin mit "-DisableUsbSuspend" oder im Geraete-Manager deaktivieren.'
    } else {
        Write-Host '[OK] Selektives USB-Energiesparen ist deaktiviert.'
    }
} else {
    Write-Host 'USB-Suspend   : Abfrage ueber powercfg nicht eindeutig.'
}

$fx5Pnp = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_16C0&PID_088B' }
if ($fx5Pnp) {
    foreach ($d in $fx5Pnp) {
        Write-Host ("[OK] FX5 PnP  : {0} ({1}) [{2}]" -f $d.FriendlyName, $d.Status, $d.InstanceId)
    }
} else {
    Write-Host '[INFO] FX5 PnP: Aktuell nicht eingesteckt (VID_16C0&PID_088B) -> Sim-Modus / Auto-Reconnect bereit.'
}

if (Test-Path $stageLightExe) {
    Push-Location $stageLightRoot
    $chk = & $stageLightExe --check | Out-String
    $rc = $LASTEXITCODE
    Pop-Location
    if ($rc -eq 0) {
        $sceneLine = ($chk -split "`r?`n" | Where-Object { $_ -match 'Szenen:' } | Select-Object -First 1)
        Write-Host ("[OK] StageLight --check (Exit 0): {0}" -f $sceneLine.Trim())
    } else {
        Write-Warning ("StageLight --check meldete Exit-Code {0}" -f $rc)
    }
} else {
    Write-Warning ("StageLight.exe nicht gefunden: {0}" -f $stageLightExe)
}

if (Test-Path $stagePlayerProExe) {
    Write-Host ("[OK] StagePlayer Pro: {0}" -f $stagePlayerProExe)
} else {
    Write-Warning ("StagePlayerPro.exe nicht gefunden: {0}" -f $stagePlayerProExe)
}

if (Test-Path $stagePlayerProCfg) {
    Write-Host ("[OK] StagePlayerPro Konfig: {0}" -f $stagePlayerProCfg)
} else {
    Write-Host ("[INFO] StagePlayerPro Konfig wird beim ersten Start angelegt: {0}" -f $stagePlayerProCfg)
}

$portListen = Get-NetTCPConnection -LocalPort 8090 -State Listen -ErrorAction SilentlyContinue
if ($portListen) {
    Write-Host ("[OK] Port 8090: Belegt/Aktiv durch PID {0}" -f (($portListen | Select-Object -ExpandProperty OwningProcess) -join ','))
} else {
    Write-Host '[OK] Port 8090: Frei und bereit fuer StageLight.'
}
