<#
rpcs3-test.ps1 - TEEpy Blobs in RPCS3 starten (Autotest-Bau) und auf "AUTOTEST FERTIG" warten.

usage: powershell -File tools\rpcs3-test.ps1 -Rpcs3 <RPCS3-Ordner> [-Build build-autotest165] [-AppId TEEB00090] [-TimeoutMin 10]
       (oder den RPCS3-Ordner in der Umgebungsvariablen RPCS3_DIR)

Damit die Bildschirmfotos nicht schwarz sind, braucht RPCS3 fuer TEEB00090 "Write Color Buffers":
<RPCS3-Ordner>\config\custom_configs\config_TEEB00090.yml mit
  Video:
    Write Color Buffers: true

1. Laeuft ein RPCS3, das dieses Skript nicht gestartet hat (andere Sitzung testet): Abbruch (exit 2).
2. Legt <RPCS3-Ordner>\dev_hdd0\game\<AppId> aus <Build>\pkg neu an (eigener Ordner, sonst nichts wird beruehrt).
3. Startet RPCS3 --no-gui mit USRDIR\EBOOT.BIN, wartet auf "AUTOTEST FERTIG" im TTY.log, beendet RPCS3,
   kopiert TTY-Auszug und Bildschirmfotos (shot_*.ppm) nach <Projekt>\test-results\.
#>
param(
  [string]$Rpcs3 = $env:RPCS3_DIR,
  [string]$Build = 'build-autotest165',
  [string]$AppId = 'TEEB00090',
  [int]$TimeoutMin = 10,
  [switch]$Keep   # Spielordner behalten (Spielstand bleibt), nur die Paketdateien ueberschreiben
)
$ErrorActionPreference = 'Stop'
if (-not $Rpcs3 -or -not (Test-Path (Join-Path $Rpcs3 'rpcs3.exe'))) { throw 'RPCS3-Ordner fehlt: -Rpcs3 <Ordner> oder RPCS3_DIR setzen' }
$proj = Split-Path -Parent $PSScriptRoot
$game = Join-Path $Rpcs3 "dev_hdd0\game\$AppId"
$tty = Join-Path $Rpcs3 'log\TTY.log'
$pidFile = Join-Path $PSScriptRoot '.rpcs3-pid'
$results = Join-Path $proj 'test-results'

$mine = if (Test-Path $pidFile) { [int](Get-Content $pidFile) } else { -1 }
foreach ($p in @(Get-Process rpcs3 -ErrorAction SilentlyContinue)) {
  if ($p.Id -ne $mine) { "RPCS3 $($p.Id) laeuft und wurde nicht von diesem Skript gestartet - andere Sitzung testet."; exit 2 }
  Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(10000)
}

$src = Join-Path $proj "$Build\pkg"
if (-not (Test-Path (Join-Path $src 'USRDIR\EBOOT.BIN'))) { throw "kein Bau in $src" }
if ($Keep -and (Test-Path $game)) {
  Copy-Item -Recurse -Force (Join-Path $src '*') $game
} else {
  if (Test-Path $game) { Remove-Item -Recurse -Force $game }
  Copy-Item -Recurse $src $game
}
"Spielordner $game angelegt"

$ttyStart = if (Test-Path $tty) { (Get-Item $tty).Length } else { 0 }
$t0 = Get-Date
$p = Start-Process -FilePath (Join-Path $Rpcs3 'rpcs3.exe') -ArgumentList '--no-gui', ('"' + (Join-Path $game 'USRDIR\EBOOT.BIN') + '"') -WorkingDirectory $Rpcs3 -PassThru
Set-Content -Path $pidFile -Value $p.Id
"rpcs3 gestartet, pid $($p.Id)"
$done = $false
$text = ''
while (((Get-Date) - $t0).TotalMinutes -lt $TimeoutMin) {
  Start-Sleep -Seconds 3
  if ($p.HasExited) { "rpcs3 beendet (Code $($p.ExitCode))"; break }
  if (Test-Path $tty) {
    $fs = [System.IO.File]::Open($tty, 'Open', 'Read', 'ReadWrite,Delete')
    try {
      if ($fs.Length -lt $ttyStart) { $ttyStart = 0 }
      [void]$fs.Seek($ttyStart, 'Begin'); $buf = New-Object byte[] ($fs.Length - $ttyStart); [void]$fs.Read($buf, 0, $buf.Length)
      $text = [System.Text.Encoding]::UTF8.GetString($buf)
    } finally { $fs.Close() }
    if ($text -match 'AUTOTEST FERTIG') { $done = $true; break }
  }
}
Start-Sleep -Seconds 2
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(10000) }
Remove-Item $pidFile -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $results | Out-Null
Set-Content -Path (Join-Path $results 'tty.txt') -Value $text -Encoding utf8
Get-ChildItem (Join-Path $game 'USRDIR') -Filter 'shot_*.ppm' | ForEach-Object { Copy-Item $_.FullName $results -Force }
Get-ChildItem (Join-Path $game 'USRDIR') -Filter 'anim_*.ppm' | ForEach-Object { Copy-Item $_.FullName $results -Force }
"fertig: $done nach $([int]((Get-Date) - $t0).TotalSeconds) s"
