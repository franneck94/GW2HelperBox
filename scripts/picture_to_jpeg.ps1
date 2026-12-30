# Used by cmake/CardPictures.cmake, as the original files would make the DLL very large.
# The result always has the size of an exported player card, see WIDTH and HEIGHT in src/RaiderCard.h.
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Target,
    [int]$Width = 1200,
    [int]$Height = 1800
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$image = [System.Drawing.Image]::FromFile($Source)
$result = New-Object System.Drawing.Bitmap $Width, $Height, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
$graphics = [System.Drawing.Graphics]::FromImage($result)
$graphics.Clear([System.Drawing.Color]::Black)
$graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$attributes = New-Object System.Drawing.Imaging.ImageAttributes
$attributes.SetWrapMode([System.Drawing.Drawing2D.WrapMode]::TileFlipXY) # otherwise the borders are half transparent

function Copy-Part([int]$Top, [int]$Bottom, [int]$SourceTop, [int]$SourceBottom) {
    $area = New-Object System.Drawing.Rectangle 0, $Top, $Width, ($Bottom - $Top)
    $graphics.DrawImage($image, $area, 0, $SourceTop, $image.Width, ($SourceBottom - $SourceTop), [System.Drawing.GraphicsUnit]::Pixel, $attributes)
}

$scale = $Width / $image.Width
$missing = $Height - $image.Height * $scale
if ($missing -gt $Height * 0.02) {
    # Too short: only the dark part below the boss becomes higher, so that the boss and the corners of the frame keep their shape.
    $darkStart = [int]($image.Height * 0.75)
    $darkEnd = [int]($image.Height * 0.93)
    $top = [int]($darkStart * $scale)
    $bottom = $Height - [int](($image.Height - $darkEnd) * $scale)
    Copy-Part 0 $top 0 $darkStart
    Copy-Part $top $bottom $darkStart $darkEnd
    Copy-Part $bottom $Height $darkEnd $image.Height
}
else {
    Copy-Part 0 $Height 0 $image.Height
}

$encoder = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$parameters = New-Object System.Drawing.Imaging.EncoderParameters 1
$parameters.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]88)
$result.Save($Target, $encoder, $parameters)
$graphics.Dispose()
$result.Dispose()
$image.Dispose()
