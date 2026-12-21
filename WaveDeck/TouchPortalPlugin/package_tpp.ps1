$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$pluginRoot = 'C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin'
$binDir = Join-Path $pluginRoot 'bin\Release\net8.0-windows'
$stageBase = Join-Path $pluginRoot 'stage'
$stagePluginDir = Join-Path $stageBase 'WaveDeckPlugin'
$tppPath = Join-Path $pluginRoot 'WaveDeckPlugin.tpp'

if (Test-Path $stageBase) { Remove-Item -Recurse -Force $stageBase }
New-Item -ItemType Directory -Force -Path $stagePluginDir | Out-Null

# 1. Generate clean 64x64 PNG icon for Touch Portal category
$iconPath = Join-Path $stagePluginDir 'icon.png'
$bmp = New-Object System.Drawing.Bitmap(64, 64)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.Clear([System.Drawing.Color]::FromArgb(255, 14, 24, 38))

$borderPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 56, 189, 248), 3)
$g.DrawRectangle($borderPen, 3, 3, 58, 58)

$barBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 56, 189, 248))
$amberBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 245, 158, 11))
$heights = @(14, 28, 42, 22, 46, 32, 18)
for ($i = 0; $i -lt $heights.Length; $i++) {
    $h = $heights[$i]
    $x = 10 + $i * 7
    $y = [int]((64 - $h) / 2)
    $b = if ($i -eq 4) { $amberBrush } else { $barBrush }
    $g.FillRectangle($b, $x, $y, 4, $h)
}
$g.Dispose()
$bmp.Save($iconPath, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Copy-Item $iconPath (Join-Path $pluginRoot 'icon.png') -Force

# 2. Copy entry.tp and compiled plugin binaries
Copy-Item (Join-Path $pluginRoot 'entry.tp') (Join-Path $stagePluginDir 'entry.tp') -Force
$filesToCopy = @(
    'WaveDeckTouchPortalPlugin.exe',
    'WaveDeckTouchPortalPlugin.dll',
    'WaveDeckTouchPortalPlugin.deps.json',
    'WaveDeckTouchPortalPlugin.runtimeconfig.json'
)
foreach ($f in $filesToCopy) {
    $src = Join-Path $binDir $f
    if (-not (Test-Path $src)) { throw "Missing build output: $src" }
    Copy-Item $src (Join-Path $stagePluginDir $f) -Force
}

# 3. Validate entry.tp JSON strictly
$null = Get-Content (Join-Path $stagePluginDir 'entry.tp') -Raw -Encoding UTF8 | ConvertFrom-Json

# 4. Pack into WaveDeckPlugin.tpp using explicit forward slashes (Java/Touch Portal safe!)
if (Test-Path $tppPath) { Remove-Item -Force $tppPath }
$zip = [System.IO.Compression.ZipFile]::Open($tppPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in Get-ChildItem $stagePluginDir -File) {
        $entryName = "WaveDeckPlugin/$($file.Name)"
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zip, $file.FullName, $entryName, [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
} finally {
    $zip.Dispose()
}

# Cleanup staging folder
Remove-Item -Recurse -Force $stageBase

Write-Host "Successfully packaged: $tppPath ($((Get-Item $tppPath).Length) bytes)"
$zip = [System.IO.Compression.ZipFile]::OpenRead($tppPath)
$zip.Entries | ForEach-Object { Write-Host "  - $($_.FullName) ($($_.Length) bytes)" }
$zip.Dispose()
