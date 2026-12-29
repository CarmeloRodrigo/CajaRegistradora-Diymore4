param([string[]]$Only = @(), [ValidateSet("es","en")][string]$Language = "es", [switch]$OnlyCheckout, [string]$Name = "", [string]$PythonPath = "")
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$python = if ($PythonPath) { $PythonPath } else { Join-Path $root '.venv\Scripts\python.exe' }
$ffmpeg = & $python -c 'import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())'
$folder = Join-Path $PSScriptRoot 'MP3'
New-Item -ItemType Directory -Force $folder | Out-Null
Add-Type -AssemblyName System.Speech
$voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
$culture = if ($Language -eq "en") { "en-US" } else { "es-ES" }
$selectedVoice = $voice.GetInstalledVoices() | Where-Object { $_.VoiceInfo.Culture.Name -eq $culture } | Sort-Object { if ($_.VoiceInfo.Name -match "Zira|Helena") { 0 } else { 1 } } | Select-Object -First 1
if (-not $selectedVoice) { throw "No hay una voz de $culture en Windows." }
$voice.SelectVoice($selectedVoice.VoiceInfo.Name)
$voice.Rate = -1
$tracks = [ordered]@{
  '0001' = '¡Hola! Bienvenida al supermercado. ¿Qué vamos a comprar hoy?'
  '0002' = '¡Compra terminada! Muchas gracias. ¡Hasta pronto!'
  '0010' = 'Cero'; '0011' = 'Uno'; '0012' = 'Dos'; '0013' = 'Tres'; '0014' = 'Cuatro'
  '0015' = 'Cinco'; '0016' = 'Seis'; '0017' = 'Siete'; '0018' = 'Ocho'; '0019' = 'Nueve'
  '0021' = 'Manzana'; '0022' = 'Plátano'; '0023' = 'Fresa'; '0024' = 'Pan'
  '0025' = 'Cruasán'; '0026' = 'Galletas'; '0027' = 'Leche'; '0028' = 'Queso'
  '0029' = 'Yogur'; '0030' = 'Cereales'; '0031' = 'Arroz'; '0032' = 'Pasta'; '0033' = 'Zumo de naranja'; '0034' = 'Café'
  '0040' = 'Busca el producto. ¿Qué tecla debemos pulsar?'; '0041' = 'Toca el número que ves.'; '0042' = 'Paga con monedas. ¿Cuánto cuesta?'
  '0043' = '¡Muy bien!'; '0044' = 'Inténtalo otra vez.'; '0045' = '¡Lo has conseguido!'
}
if ($Language -eq "en") {
    $tracks = [ordered]@{
      '0001' = "Hello! Welcome to the supermarket. What shall we buy today?"
      '0002' = "Shopping complete! Thank you. See you soon!"
      '0010' = 'Zero'; '0011' = 'One'; '0012' = 'Two'; '0013' = 'Three'; '0014' = 'Four'
      '0015' = 'Five'; '0016' = 'Six'; '0017' = 'Seven'; '0018' = 'Eight'; '0019' = 'Nine'
      '0021' = 'Apple'; '0022' = 'Banana'; '0023' = 'Strawberry'; '0024' = 'Bread'
      '0025' = 'Croissant'; '0026' = 'Cookies'; '0027' = 'Milk'; '0028' = 'Cheese'
      '0029' = 'Yogurt'; '0030' = 'Cereal'; '0031' = 'Rice'; '0032' = 'Pasta'
      '0033' = 'Orange juice'; '0034' = 'Coffee'
      '0040' = "Find the food. Which button shall we press?"; '0041' = 'Tap the number you see.'
      '0042' = 'Pay with coins. How much does it cost?'
      '0043' = 'Well done!'; '0044' = 'Try again.'; '0045' = 'You did it!'
    }
}
if ($Name) {
    if ($Language -eq "en") {
        $tracks['0001'] = "Hello, $Name! Welcome to the supermarket. What shall we buy today?"
    } else {
        $tracks['0001'] = "¡Hola, $Name! Bienvenida al supermercado. ¿Qué vamos a comprar hoy?"
    }
}
$checkout = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'cobro.json') -Raw -Encoding UTF8 | ConvertFrom-Json).$Language
if ($OnlyCheckout) { $tracks = [ordered]@{} }
foreach ($clip in $checkout.PSObject.Properties) {
    $tracks[("{0:D4}" -f [int]$clip.Name)] = [string]$clip.Value
}
foreach ($track in $tracks.GetEnumerator()) {
    if ($Only.Count -gt 0 -and $track.Key -notin $Only) { continue }
    $wav = Join-Path $env:TEMP ('caja-' + [Guid]::NewGuid().ToString() + '.wav')
    $trackNumber = [int]$track.Key + $(if ($Language -eq "en") { 2000 } else { 0 })
    $mp3 = Join-Path $folder (("{0:D4}" -f $trackNumber) + ".mp3")
    $voice.SetOutputToWaveFile($wav)
    $voice.Speak($track.Value)
    $voice.SetOutputToNull()
    if ([int]$track.Key -ge 21 -and [int]$track.Key -le 34) {
        & $ffmpeg -hide_banner -loglevel error -y -f lavfi -i 'sine=frequency=1100:duration=0.09:sample_rate=44100' -i $wav -filter_complex '[0:a]volume=0.5,aformat=sample_rates=44100:channel_layouts=mono[a];[1:a]aformat=sample_rates=44100:channel_layouts=mono[b];[a][b]concat=n=2:v=0:a=1[out]' -map '[out]' -b:a 64k $mp3
    } elseif ($track.Key -eq '0002') {
        & $ffmpeg -hide_banner -loglevel error -y -f lavfi -i 'sine=frequency=880:duration=0.12:sample_rate=44100' -f lavfi -i 'sine=frequency=1320:duration=0.18:sample_rate=44100' -i $wav -filter_complex '[0:a]volume=0.5,aformat=sample_rates=44100:channel_layouts=mono[a];[1:a]volume=0.5,aformat=sample_rates=44100:channel_layouts=mono[b];[2:a]aformat=sample_rates=44100:channel_layouts=mono[c];[a][b][c]concat=n=3:v=0:a=1[out]' -map '[out]' -b:a 64k $mp3
    } else {
        & $ffmpeg -hide_banner -loglevel error -y -i $wav -ar 44100 -ac 1 -b:a 64k $mp3
    }
    if ($LASTEXITCODE -ne 0) { throw "Error al generar $mp3" }
    Remove-Item -LiteralPath $wav
}
$voice.Dispose()


