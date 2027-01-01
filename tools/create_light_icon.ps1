# Optional asset generation on Windows. The native build embeds the checked-in ICO.
using namespace System.Drawing
using namespace System.Drawing.Drawing2D
using namespace System.IO
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$sizes = 16,20,24,32,40,48,64,96,128,256
$path = Join-Path $PSScriptRoot '../native-desktop/src/platform/windows/lx_light.ico'
$output = [BinaryWriter]::new([File]::Create($path))
try {
  $output.Write([uint16]0)
  $output.Write([uint16]1)
  $output.Write([uint16]$sizes.Length)
  $offset = 6 + 16 * $sizes.Length
  foreach ($size in $sizes) {
    $bitmap = [Bitmap]::new($size,$size)
    $canvas = [Graphics]::FromImage($bitmap)
    $tile = [GraphicsPath]::new()
    $fill = [LinearGradientBrush]::new([Point]::new(14,2),[Point]::new(83,98),
      [Color]::FromArgb(47,203,142),[Color]::FromArgb(0,119,103))
    $stroke = [Pen]::new([Color]::White,10)
    $glint = [SolidBrush]::new([Color]::FromArgb(244,255,159))
    $stream = [MemoryStream]::new()
    try {
      $canvas.SmoothingMode = 'AntiAlias'
      $canvas.PixelOffsetMode = 'Half'
      $canvas.ScaleTransform($size/100,$size/100)
      $tile.AddArc(2,2,44,44,180,90)
      $tile.AddArc(54,2,44,44,270,90)
      $tile.AddArc(54,54,44,44,0,90)
      $tile.AddArc(2,54,44,44,90,90)
      $tile.CloseFigure()
      $canvas.FillPath($fill,$tile)
      if ($size -ge 96) {
        $letters = [GraphicsPath]::new()
        $family = [FontFamily]::new('Segoe UI')
        $letters.AddString('Light',$family,1,25,[Point]::new(17,57),[StringFormat]::GenericTypographic)
        $canvas.FillPath([Brushes]::White,$letters)
        $family.Dispose()
        $letters.Dispose()
        $canvas.TranslateTransform(10,-3)
        $canvas.ScaleTransform(0.8,0.8)
      }
      $stroke.StartCap = $stroke.EndCap = 'Round'
      $stroke.LineJoin = 'Round'
      $canvas.DrawLines($stroke,[Point[]]@([Point]::new(22,32),[Point]::new(22,70),[Point]::new(39,70)))
      $canvas.DrawLine($stroke,49,32,79,70)
      $canvas.DrawLine($stroke,53,70,74,43)
      $canvas.FillPolygon($glint,[Point[]]@(
        [Point]::new(79,12),[Point]::new(83,23),[Point]::new(94,27),[Point]::new(83,31),
        [Point]::new(79,42),[Point]::new(75,31),[Point]::new(64,27),[Point]::new(75,23)))
      $bitmap.Save($stream,[Imaging.ImageFormat]::Png)
      $output.Write([byte]($size % 256))
      $output.Write([byte]($size % 256))
      $output.Write([uint16]0)
      $output.Write([uint16]1)
      $output.Write([uint16]32)
      $output.Write([int]$stream.Length)
      $output.Write([int]$offset)
      $table = $output.BaseStream.Position
      $output.BaseStream.Position = $offset
      $output.Write($stream.ToArray())
      $offset += $stream.Length
      $output.BaseStream.Position = $table
    } finally {
      foreach ($item in $stream,$glint,$stroke,$fill,$tile,$canvas,$bitmap) { $item.Dispose() }
    }
  }
} finally {
  $output.Dispose()
}
