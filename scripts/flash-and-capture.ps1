#!/usr/bin/env pwsh
# Flash the current build to a BOX-3 and capture runtime evidence.
#
# Why this exists: validating this UI needs three artifacts per run -- the serial
# log (for crashes, LVGL assertions and state transitions), a set of screenshots
# (for layout), and the firmware hash (to prove which source produced them).
# Doing that by hand is error prone, so this script does all three and writes
# them into <repo>/tmp/ where the evidence stays auditable.
#
# Usage:
#   pwsh -File scripts/flash-and-capture.ps1
#   pwsh -File scripts/flash-and-capture.ps1 -Port COM4 -Frames 6 -Tag after-fix
#   pwsh -File scripts/flash-and-capture.ps1 -NoFlash      # just re-capture
#
# Exit codes: 0 = flashed and evidence collected, 1 = something failed.

[CmdletBinding()]
param(
    [string]$Port,
    [string]$Ip,
    [int]$Frames = 4,
    [int]$IntervalMs = 1200,
    [int]$BootWaitSec = 25,
    [string]$Tag = (Get-Date -Format "MMdd-HHmmss"),
    [switch]$NoFlash,
    [switch]$NoMonitor
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$tmpDir = Join-Path $repoRoot 'tmp'
$captureDir = Join-Path $tmpDir 'captures'
$logDir = Join-Path $tmpDir 'logs'
New-Item -ItemType Directory -Force -Path $captureDir, $logDir | Out-Null

function Write-Step([string]$Message) { Write-Host "`n=== $Message" -ForegroundColor Cyan }
function Write-Ok([string]$Message) { Write-Host "  OK   $Message" -ForegroundColor Green }
function Write-Warn2([string]$Message) { Write-Host "  WARN $Message" -ForegroundColor Yellow }

# --- Resolve the serial port ------------------------------------------------
if (-not $Port) {
    $ports = [System.IO.Ports.SerialPort]::GetPortNames()
    if ($ports.Count -eq 0) { throw 'No serial ports found. Connect the board or pass -Port.' }
    # The BOX-3 exposes a single USB CDC port; prefer the highest-numbered one
    # when several exist, since the hub usually enumerates first.
    $Port = ($ports | Sort-Object { [int]($_ -replace '\D', '') })[-1]
    Write-Warn2 "No -Port given; guessing $Port from [$($ports -join ', ')]"
}

# --- Firmware identity ------------------------------------------------------
Write-Step 'Firmware identity'
$binPath = Join-Path $repoRoot 'build/xiaozhi.bin'
if (Test-Path -LiteralPath $binPath) {
    $bin = Get-Item -LiteralPath $binPath
    $hash = (Get-FileHash -LiteralPath $binPath -Algorithm SHA256).Hash
    Write-Ok ("build/xiaozhi.bin  {0:N0} bytes  mtime {1:yyyy-MM-dd HH:mm:ss}" -f $bin.Length, $bin.LastWriteTime)
    Write-Ok "sha256 $hash"
    Set-Content -LiteralPath (Join-Path $logDir "$Tag-firmware.txt") -Value @(
        "path=$binPath",
        "bytes=$($bin.Length)",
        "mtime=$($bin.LastWriteTime.ToString('o'))",
        "sha256=$hash"
    )
} else {
    throw "No firmware at $binPath. Build first (idf.py build)."
}

# --- Flash ------------------------------------------------------------------
if (-not $NoFlash) {
    Write-Step "Flashing to $Port"
    # export.ps1 must run in this process so idf.py sees ESP_IDF_VERSION etc.
    $env:PYTHONUTF8 = '1'
    . 'C:\esp\esp-idf\export.ps1' *> $null
    & idf.py -p $Port flash 2>&1 | Tee-Object -FilePath (Join-Path $logDir "$Tag-flash.txt") |
        Select-Object -Last 12 | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "idf.py flash failed with exit code $LASTEXITCODE" }
    Write-Ok 'flash completed'
}

# --- Serial capture ---------------------------------------------------------
$serialLog = Join-Path $logDir "$Tag-serial.txt"
if (-not $NoMonitor) {
    Write-Step "Capturing $BootWaitSec s of serial output from $Port"
    # Read the port directly instead of running `idf.py monitor`: monitor is
    # interactive and needs a TTY, which a scripted run does not have.
    $sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
    $sp.ReadTimeout = 500
    $sp.DtrEnable = $false
    $sp.RtsEnable = $false
    try {
        $sp.Open()
        $sb = New-Object System.Text.StringBuilder
        $deadline = (Get-Date).AddSeconds($BootWaitSec)
        while ((Get-Date) -lt $deadline) {
            try {
                $chunk = $sp.ReadExisting()
                if ($chunk) { [void]$sb.Append($chunk) }
            } catch { }
            Start-Sleep -Milliseconds 120
        }
        $text = $sb.ToString()
        Set-Content -LiteralPath $serialLog -Value $text -Encoding UTF8
        Write-Ok ("serial log {0:N0} bytes -> {1}" -f $text.Length, $serialLog)

        # Surface the signals that actually matter for this UI.
        $patterns = @{
            'touch init'   = 'GT911|TT21100|touch input registered'
            'crash/assert' = 'Guru Meditation|assert failed|abort\(\)|Stack canary|Backtrace'
            'LVGL error'   = 'lv_.*assert|LVGL.*error'
            'wifi/ip'      = 'got ip|IP address|Network connected'
            'weather'      = 'Weather updated|Weather failed'
            'scene'        = 'Entering ambient mode'
        }
        foreach ($key in $patterns.Keys) {
            $hits = Select-String -InputObject $text -Pattern $patterns[$key] -AllMatches
            if ($hits) { Write-Ok ("log contains {0}" -f $key) }
        }
        if ($text -match 'Guru Meditation|assert failed|abort\(\)') {
            Write-Warn2 'CRASH MARKERS IN LOG -- inspect the serial capture'
        }
    } finally {
        if ($sp.IsOpen) { $sp.Close() }
        $sp.Dispose()
    }
}

# --- Resolve the device IP --------------------------------------------------
if (-not $Ip) {
    Write-Step 'Locating the device on the LAN'
    if (Test-Path -LiteralPath $serialLog) {
        $serialText = Get-Content -LiteralPath $serialLog -Raw
        $match = [regex]::Match($serialText, '(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})')
        if ($match.Success) {
            $Ip = $match.Groups[1].Value
            Write-Ok "IP from serial log: $Ip"
        }
    }
    if (-not $Ip) {
        # Fall back to probing ARP entries for the snapshot endpoint.
        foreach ($line in (arp -a)) {
            $m = [regex]::Match($line, '(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})')
            if (-not $m.Success) { continue }
            $candidate = $m.Groups[1].Value
            if ($candidate -match '\.255$|^224\.|^239\.') { continue }
            $client = New-Object System.Net.Sockets.TcpClient
            try {
                $task = $client.ConnectAsync($candidate, 8080)
                if ($task.Wait(250) -and $client.Connected) {
                    $Ip = $candidate
                    break
                }
            } catch { } finally { $client.Dispose() }
        }
        if ($Ip) { Write-Ok "IP from port scan: $Ip" } else { Write-Warn2 'Could not find the device; pass -Ip' }
    }
}

# --- Screenshots ------------------------------------------------------------
if ($Ip) {
    Write-Step "Capturing $Frames frame(s) from http://${Ip}:8080/snapshot.jpg"
    $saved = @()
    for ($i = 1; $i -le $Frames; $i++) {
        $file = Join-Path $captureDir ("{0}-{1:D2}.jpg" -f $Tag, $i)
        try {
            Invoke-WebRequest -Uri "http://${Ip}:8080/snapshot.jpg" -TimeoutSec 8 -OutFile $file | Out-Null
            $len = (Get-Item -LiteralPath $file).Length
            if ($len -gt 0) {
                $saved += $file
                Write-Ok ("frame {0} -> {1} ({2:N0} bytes)" -f $i, (Split-Path -Leaf $file), $len)
            }
        } catch {
            Write-Warn2 ("frame {0} failed: {1}" -f $i, $_.Exception.Message)
        }
        if ($i -lt $Frames) { Start-Sleep -Milliseconds $IntervalMs }
    }
    if ($saved.Count -eq 0) { Write-Warn2 'No frames captured' }
}

Write-Host ''
Write-Ok "evidence in $tmpDir (tag $Tag)"
