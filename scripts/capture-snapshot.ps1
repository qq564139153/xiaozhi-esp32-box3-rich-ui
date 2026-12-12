#!/usr/bin/env pwsh
# Capture 320x240 snapshots from a running BOX-3 into the project's tmp/ folder.
#
# Usage:
#   ./scripts/capture-snapshot.ps1 -Ip 192.168.31.59 -Count 4 -Tag dialog
#
# Files land in <repo>/tmp/captures/<tag>-<n>.jpg. Never write into
# %TEMP%: project-local artifacts are what keeps captures auditable and lets
# them be promoted into docs/ when they prove a defect.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Ip,
    [int]$Port = 8080,
    [int]$Count = 1,
    [int]$IntervalMs = 800,
    [string]$Tag = "snap"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$outDir = Join-Path $repoRoot "tmp/captures"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$uri = "http://${Ip}:${Port}/snapshot.jpg"
Write-Host "Capturing $Count frame(s) from $uri -> $outDir"

$saved = @()
for ($i = 1; $i -le $Count; $i++) {
    $stamp = Get-Date -Format "HHmmss"
    $file = Join-Path $outDir ("{0}-{1}-{2}.jpg" -f $Tag, $stamp, $i)
    try {
        Invoke-WebRequest -Uri $uri -TimeoutSec 8 -OutFile $file | Out-Null
        $len = (Get-Item $file).Length
        if ($len -eq 0) { throw "empty response" }
        $saved += [pscustomobject]@{ Index = $i; Path = $file; Bytes = $len }
        Write-Host ("  [{0}/{1}] {2} ({3} bytes)" -f $i, $Count, (Split-Path -Leaf $file), $len)
    } catch {
        Write-Warning ("  [{0}/{1}] failed: {2}" -f $i, $Count, $_.Exception.Message)
        Write-Warning "  The device IP changes between boots; re-check with: arp -a"
    }
    if ($i -lt $Count) { Start-Sleep -Milliseconds $IntervalMs }
}

if ($saved.Count -eq 0) { throw "No frames captured from $uri" }
$saved | Format-Table -AutoSize
