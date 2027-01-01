param([Parameter(Mandatory)][string]$Destination)

# Center the transparent keyboard at its original proportions in every ICO frame.
Add-Type -AssemblyName System.Drawing
$sizes=@(16,20,24,32,40,48,64,96,128,256)
$images=@()
$keyboard=[Drawing.Bitmap]::FromFile((Join-Path $PSScriptRoot 'keyboard-icon.png'))
try {
    foreach ($px in $sizes) {
        $image=[Drawing.Bitmap]::new($px,$px,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $graphics=[Drawing.Graphics]::FromImage($image)
        $stream=[IO.MemoryStream]::new()
        try {
            $graphics.InterpolationMode='HighQualityBicubic'
            $graphics.PixelOffsetMode='HighQuality'
            $keyboardWidth=[single]($px-2*[Math]::Max(1,[Math]::Round($px*.023)))
            $keyboardHeight=[single]($keyboardWidth*$keyboard.Height/$keyboard.Width)
            $frame=[Drawing.RectangleF]::new(($px-$keyboardWidth)/2,($px-$keyboardHeight)/2,
                                            $keyboardWidth,$keyboardHeight)
            $graphics.DrawImage($keyboard,$frame)
            $image.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
            $images+=,($stream.ToArray())
        } finally {
            $stream.Dispose()
            $graphics.Dispose()
            $image.Dispose()
        }
    }
} finally { $keyboard.Dispose() }
$writer=[System.IO.BinaryWriter]::new([System.IO.File]::Create($Destination))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $position=6+16*$sizes.Count
    for ($i=0;$i -lt $sizes.Count;$i++) {
        $dim=[byte]($sizes[$i]%256)
        $writer.Write($dim)
        $writer.Write($dim)
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([int]$images[$i].Length)
        $writer.Write([int]$position)
        $position+=$images[$i].Length
    }
    foreach ($imageData in $images) { $writer.Write([byte[]]$imageData) }
} finally { $writer.Dispose() }
