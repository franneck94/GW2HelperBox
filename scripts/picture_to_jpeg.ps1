# Used by cmake/CardPictures.cmake, as PNG files would make the DLL very large.
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Target
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$image = [System.Drawing.Image]::FromFile($Source)
$encoder = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$parameters = New-Object System.Drawing.Imaging.EncoderParameters 1
$parameters.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]90)
$image.Save($Target, $encoder, $parameters)
$image.Dispose()
