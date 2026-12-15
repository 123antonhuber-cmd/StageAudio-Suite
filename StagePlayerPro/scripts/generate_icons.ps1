# Generates unified dark-studio icons (.png and multi-size .ico) for StageAudio Suite
param([string]$OnlyKind = '')
Add-Type -AssemblyName System.Drawing

$ErrorActionPreference = 'Stop'

function New-RoundedRectPath([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

function Draw-StageAudioIcon([string]$kind, [int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.Clear([System.Drawing.Color]::Transparent)

    $s = [float]$size / 512.0

    switch ($kind) {
        'StagePlayer' {
            $accent1 = [System.Drawing.Color]::FromArgb(255, 43, 140, 255)   # #2B8CFF
            $accent2 = [System.Drawing.Color]::FromArgb(255, 56, 189, 248)   # #38BDF8
        }
        'StagePlayerPro' {
            $accent1 = [System.Drawing.Color]::FromArgb(255, 245, 158, 11)   # #F59E0B
            $accent2 = [System.Drawing.Color]::FromArgb(255, 251, 191, 36)   # #FBBF24
        }
        'StageLight' {
            $accent1 = [System.Drawing.Color]::FromArgb(255, 168, 85, 247)   # #A855F7
            $accent2 = [System.Drawing.Color]::FromArgb(255, 34, 211, 238)   # #22D3EE
        }
        'StageSync' {
            $accent1 = [System.Drawing.Color]::FromArgb(255, 16, 185, 129)   # #10B981
            $accent2 = [System.Drawing.Color]::FromArgb(255, 52, 211, 153)   # #34D399
        }
        'StageRec' {
            $accent1 = [System.Drawing.Color]::FromArgb(255, 239, 68, 68)    # #EF4444
            $accent2 = [System.Drawing.Color]::FromArgb(255, 248, 113, 113)  # #F87171
        }
        default { throw "Unknown kind: $kind" }
    }

    # Background dark studio rounded square
    $pad = 24.0 * $s
    $rectW = 512.0 * $s - 2 * $pad
    $radius = 96.0 * $s
    $bgPath = New-RoundedRectPath $pad $pad $rectW $rectW $radius

    $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        (New-Object System.Drawing.PointF(0, $pad)),
        (New-Object System.Drawing.PointF(0, ($pad + $rectW))),
        [System.Drawing.Color]::FromArgb(255, 26, 32, 44),
        [System.Drawing.Color]::FromArgb(255, 14, 18, 26)
    )
    $g.FillPath($bgBrush, $bgPath)

    # Subtle inner radial glow
    $glowPath = New-Object System.Drawing.Drawing2D.GraphicsPath
    $glowPath.AddEllipse(70 * $s, 60 * $s, 372 * $s, 372 * $s)
    $glowBrush = New-Object System.Drawing.Drawing2D.PathGradientBrush($glowPath)
    $glowBrush.CenterColor = [System.Drawing.Color]::FromArgb(52, $accent1.R, $accent1.G, $accent1.B)
    $glowBrush.SurroundColors = @([System.Drawing.Color]::FromArgb(0, $accent1.R, $accent1.G, $accent1.B))
    $g.FillPath($glowBrush, $glowPath)

    # Accent border
    $borderPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(230, $accent1.R, $accent1.G, $accent1.B), [Math]::Max(1.5, 14.0 * $s))
    $g.DrawPath($borderPen, $bgPath)

    $fgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        (New-Object System.Drawing.PointF((100 * $s), (100 * $s))),
        (New-Object System.Drawing.PointF((420 * $s), (420 * $s))),
        $accent2,
        $accent1
    )
    $whiteBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(245, 244, 247, 252))

    if ($kind -eq 'StagePlayer' -or $kind -eq 'StagePlayerPro') {
        # Waveform bars on the left/bottom
        $barHeights = @(72, 136, 98, 168, 114)
        $barW = 20.0 * $s
        $gap = 14.0 * $s
        $startX = 86.0 * $s
        $centerY = 256.0 * $s
        for ($i = 0; $i -lt $barHeights.Length; $i++) {
            $bh = $barHeights[$i] * $s
            $bx = $startX + $i * ($barW + $gap)
            $by = $centerY - $bh / 2.0
            $bp = New-RoundedRectPath $bx $by $barW $bh ([Math]::Max(1.0, 8.0 * $s))
            $g.FillPath($fgBrush, $bp)
            $bp.Dispose()
        }

        # Play triangle on the right
        $playPts = [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF((268 * $s), (152 * $s))),
            (New-Object System.Drawing.PointF((424 * $s), (256 * $s))),
            (New-Object System.Drawing.PointF((268 * $s), (360 * $s)))
        )
        $g.FillPolygon($whiteBrush, $playPts)

        if ($kind -eq 'StagePlayerPro' -and $size -ge 32) {
            # Amber PRO badge in top-right
            $badgeRectX = 290.0 * $s
            $badgeRectY = 58.0 * $s
            $badgeW = 152.0 * $s
            $badgeH = 66.0 * $s
            $badgePath = New-RoundedRectPath $badgeRectX $badgeRectY $badgeW $badgeH (16.0 * $s)
            $g.FillPath($fgBrush, $badgePath)

            $font = New-Object System.Drawing.Font("Segoe UI", [Math]::Max(6.0, 38.0 * $s), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
            $sf = New-Object System.Drawing.StringFormat
            $sf.Alignment = [System.Drawing.StringAlignment]::Center
            $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
            $darkBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 18, 22, 30))
            $g.DrawString("PRO", $font, $darkBrush, (New-Object System.Drawing.RectangleF($badgeRectX, ($badgeRectY + 2 * $s), $badgeW, $badgeH)), $sf)
            $font.Dispose(); $sf.Dispose(); $darkBrush.Dispose(); $badgePath.Dispose()
        }
    }
    elseif ($kind -eq 'StageLight') {
        # Light beam cone
        $beamPts = [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF((214 * $s), (176 * $s))),
            (New-Object System.Drawing.PointF((298 * $s), (176 * $s))),
            (New-Object System.Drawing.PointF((418 * $s), (424 * $s))),
            (New-Object System.Drawing.PointF((94 * $s), (424 * $s)))
        )
        $beamBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
            (New-Object System.Drawing.PointF((256 * $s), (170 * $s))),
            (New-Object System.Drawing.PointF((256 * $s), (430 * $s))),
            [System.Drawing.Color]::FromArgb(230, 34, 211, 238),
            [System.Drawing.Color]::FromArgb(30, 168, 85, 247)
        )
        $g.FillPolygon($beamBrush, $beamPts)
        $beamBrush.Dispose()

        # Spotlight fixture body at top
        $yokePen = New-Object System.Drawing.Pen($whiteBrush, [Math]::Max(1.5, 16.0 * $s))
        $yokePen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
        $yokePen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
        $g.DrawArc($yokePen, 166 * $s, 78 * $s, 180 * $s, 130 * $s, 180, 180)
        $yokePen.Dispose()

        $headPath = New-RoundedRectPath (196 * $s) (94 * $s) (120 * $s) (86 * $s) (20 * $s)
        $g.FillPath($whiteBrush, $headPath)
        $headPath.Dispose()

        $lensPath = New-RoundedRectPath (210 * $s) (164 * $s) (92 * $s) (22 * $s) (8 * $s)
        $g.FillPath($fgBrush, $lensPath)
        $lensPath.Dispose()
    }
    elseif ($kind -eq 'StageSync') {
        # Two curved opposing sync arrows
        $arcPen = New-Object System.Drawing.Pen($fgBrush, [Math]::Max(2.0, 34.0 * $s))
        $arcPen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
        $arcPen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
        $g.DrawArc($arcPen, 126 * $s, 126 * $s, 260 * $s, 260 * $s, 200, 135)

        $arcPen2 = New-Object System.Drawing.Pen($whiteBrush, [Math]::Max(2.0, 34.0 * $s))
        $arcPen2.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
        $arcPen2.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
        $g.DrawArc($arcPen2, 126 * $s, 126 * $s, 260 * $s, 260 * $s, 20, 135)

        # Top-right arrowhead
        $arrowTop = [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF((388 * $s), (204 * $s))),
            (New-Object System.Drawing.PointF((396 * $s), (118 * $s))),
            (New-Object System.Drawing.PointF((314 * $s), (162 * $s)))
        )
        $g.FillPolygon($fgBrush, $arrowTop)

        # Bottom-left arrowhead
        $arrowBot = [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF((124 * $s), (308 * $s))),
            (New-Object System.Drawing.PointF((116 * $s), (394 * $s))),
            (New-Object System.Drawing.PointF((198 * $s), (350 * $s)))
        )
        $g.FillPolygon($whiteBrush, $arrowBot)

        $arcPen.Dispose(); $arcPen2.Dispose()
    }
    elseif ($kind -eq 'StageRec') {
        # REC outer ring + red dot + 4 vertical multitrack bars below
        $ringPen = New-Object System.Drawing.Pen($whiteBrush, [Math]::Max(2.0, 22.0 * $s))
        $g.DrawEllipse($ringPen, 166 * $s, 96 * $s, 180 * $s, 180 * $s)
        $ringPen.Dispose()
        $g.FillEllipse($fgBrush, 206 * $s, 136 * $s, 100 * $s, 100 * $s)

        $barHeights = @(58, 92, 74, 46)
        for ($i = 0; $i -lt 4; $i++) {
            $bx = (156 + $i * 56) * $s
            $bh = $barHeights[$i] * $s
            $by = (394 * $s) - $bh
            $bp = New-RoundedRectPath $bx $by (34 * $s) $bh (9 * $s)
            $g.FillPath($(if ($i -eq 1) { $fgBrush } else { $whiteBrush }), $bp)
            $bp.Dispose()
        }
    }

    $fgBrush.Dispose(); $whiteBrush.Dispose(); $borderPen.Dispose()
    $glowBrush.Dispose(); $glowPath.Dispose(); $bgBrush.Dispose(); $bgPath.Dispose()
    $g.Dispose()
    return $bmp
}

function Save-MultiSizeIco([string]$kind, [string]$icoPath) {
    $sizes = @(16, 32, 48, 64, 256)
    $pngChunks = New-Object System.Collections.Generic.List[byte[]]

    foreach ($sz in $sizes) {
        $bmp = Draw-StageAudioIcon $kind $sz
        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $pngChunks.Add($ms.ToArray())
        $ms.Dispose()
        $bmp.Dispose()
    }

    $fs = [System.IO.File]::Open($icoPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
    $bw = New-Object System.IO.BinaryWriter($fs)

    # ICONDIR: reserved(2)=0, type(2)=1, count(2)
    $bw.Write([uint16]0)
    $bw.Write([uint16]1)
    $bw.Write([uint16]$sizes.Count)

    $offset = 6 + (16 * $sizes.Count)
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $sz = $sizes[$i]
        $data = $pngChunks[$i]
        $dimByte = if ($sz -ge 256) { [byte]0 } else { [byte]$sz }
        $bw.Write($dimByte)                 # bWidth
        $bw.Write($dimByte)                 # bHeight
        $bw.Write([byte]0)                  # bColorCount
        $bw.Write([byte]0)                  # bReserved
        $bw.Write([uint16]1)                # wPlanes
        $bw.Write([uint16]32)               # wBitCount
        $bw.Write([uint32]$data.Length)     # dwBytesInRes
        $bw.Write([uint32]$offset)          # dwImageOffset
        $offset += $data.Length
    }

    foreach ($data in $pngChunks) {
        $bw.Write($data)
    }

    $bw.Flush()
    $bw.Close()
    $fs.Close()
}

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$targets = @(
    @{ Kind = 'StagePlayer';    Dir = "$root\StagePlayer\resources";    Ico = 'StagePlayer.ico';    NeedSmall = $true },
    @{ Kind = 'StagePlayerPro'; Dir = "$root\StagePlayerPro\resources"; Ico = 'StagePlayerPro.ico'; NeedSmall = $true },
    @{ Kind = 'StageLight';     Dir = "$root\StageLight\resources";     Ico = 'StageLight.ico';     NeedSmall = $false },
    @{ Kind = 'StageSync';      Dir = "$root\StageSync\resources";      Ico = 'StageSync.ico';      NeedSmall = $true },
    @{ Kind = 'StageRec';       Dir = "$root\StageRec\resources";       Ico = 'StageRec.ico';       NeedSmall = $true }
)

foreach ($t in $targets) {
    if ($OnlyKind -and $t.Kind -ne $OnlyKind) { continue }
    New-Item -ItemType Directory -Force -Path $t.Dir | Out-Null
    $bmp512 = Draw-StageAudioIcon $t.Kind 512
    $bmp512.Save((Join-Path $t.Dir 'icon.png'), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp512.Dispose()

    if ($t.NeedSmall) {
        $bmp64 = Draw-StageAudioIcon $t.Kind 64
        $bmp64.Save((Join-Path $t.Dir 'icon_small.png'), [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp64.Dispose()
    }

    Save-MultiSizeIco $t.Kind (Join-Path $t.Dir $t.Ico)
    Write-Host "Generated icons for $($t.Kind) in $($t.Dir)"
}
