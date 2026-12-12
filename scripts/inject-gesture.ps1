#!/usr/bin/env pwsh
# Drive the BOX-3 touch panel from the host to exercise gestures, then capture
# what the device actually rendered.
#
# Why: the quick control panel only opens on a real swipe. Waiting for a human
# to touch the screen makes every iteration manual, and a scripted swipe also
# lets the exact same gesture be repeated after a code change. This script is
# the host-side half of that loop.
#
# How the touch is delivered: the panel is a plain GT911 over I2C, which the host
# cannot reach. Instead this script uses the device's own touch injection
# endpoint (see main/standby/snapshot_server.cc) -- POST /touch with a small JSON
# body. The firmware synthesises the LVGL press/press-hold/release sequence, so
# the gesture travels through the same code path as a real finger.
#
# Usage:
#   pwsh -File scripts/inject-gesture.ps1 -Action swipe-down
#   pwsh -File scripts/inject-gesture.ps1 -Action swipe-up -Capture gesture
#   pwsh -File scripts/inject-gesture.ps1 -Action tap -X 100 -Y 150
#
# Exit codes: 0 = gesture accepted and (if requested) frame captured.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('swipe-down', 'swipe-up', 'tap', 'long-press')]
    [string]$Action,
    [string]$Ip,
    [string]$Port,
    [int]$X = 160,
    [int]$Y = 12,
    [int]$FromY = 8,
    [int]$ToY = 150,
    [int]$Steps = 12,
    [int]$StepDelayMs = 25,
    [string]$Capture,
    [switch]$NoCapture
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$captureDir = Join-Path $repoRoot 'tmp/captures'
$logDir = Join-Path $repoRoot 'tmp/logs'
New-Item -ItemType Directory -Force -Path $captureDir, $logDir | Out-Null

# --- Locate the device ------------------------------------------------------
if (-not $Ip) {
    $latest = Get-ChildItem -Path $logDir -Filter '*-serial.txt' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($latest) {
        $m = [regex]::Match((Get-Content -LiteralPath $latest.FullName -Raw), '(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})')
        if ($m.Success) { $Ip = $m.Groups[1].Value }
    }
    if (-not $Ip) { throw 'Pass -Ip: no recent serial log to read the address from.' }
}

$base = "http://${Ip}:8080"
Write-Host "Device: $base"

# --- Build the gesture ------------------------------------------------------
# Each step is a pointer sample. A swipe is a run of small vertical moves with a
# short dwell at each point, which is what a finger produces and what the LVGL
# gesture handler needs in order to see a non-zero velocity.
$points = @()
switch ($Action) {
    'swipe-down' {
        for ($i = 0; $i -le $Steps; $i++) {
            $y = [int]($FromY + ($ToY - $FromY) * $i / $Steps)
            $points += ,@($X, $y)
        }
    }
    'swipe-up' {
        for ($i = 0; $i -le $Steps; $i++) {
            $y = [int]($ToY + ($FromY - $ToY) * $i / $Steps)
            $points += ,@($X, $y)
        }
    }
    'tap' {
        $points += ,@($X, $Y)
    }
    'long-press' {
        $points += ,@($X, $Y)
    }
}

$payload = @{
    action    = $Action
    points    = $points
    delay_ms  = $StepDelayMs
    hold_ms   = if ($Action -eq 'long-press') { 2000 } else { 60 }
} | ConvertTo-Json -Depth 5 -Compress

Write-Host "POST /touch  $payload"

try {
    $response = Invoke-RestMethod -Uri "$base/touch" -Method Post -Body $payload `
        -ContentType 'application/json' -TimeoutSec 10
    Write-Host "  -> $($response | ConvertTo-Json -Compress)"
} catch {
    Write-Warning "Touch injection failed: $($_.Exception.Message)"
    Write-Warning 'The firmware may predate the /touch endpoint, or the panel is closed.'
    exit 1
}

# --- Capture the result -----------------------------------------------------
if (-not $NoCapture) {
    Start-Sleep -Milliseconds 500
    $tag = if ($Capture) { $Capture } else { "gesture-$Action" }
    $file = Join-Path $captureDir ("{0}-{1}.jpg" -f $tag, (Get-Date -Format 'HHmmss'))
    try {
        Invoke-WebRequest -Uri "$base/snapshot.jpg" -TimeoutSec 8 -OutFile $file | Out-Null
        Write-Host ("  frame -> {0} ({1:N0} bytes)" -f (Split-Path -Leaf $file), (Get-Item -LiteralPath $file).Length)
    } catch {
        Write-Warning "Capture failed: $($_.Exception.Message)"
    }
}
