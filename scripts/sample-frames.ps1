#!/usr/bin/env pwsh
# 连续抓取 BOX-3 的 /state 与 /snapshot.jpg，用帧大小判断是否出现整屏淡入/闪烁。
#
# 判据（见 docs/rich-ui/11-debug-toolchain.md §6.1）：正常对话帧约 11-13 KB，
# 一旦某帧整个视图被淡成透明，JPEG 会骤降到约 4 KB。输出里出现
# 「正常 -> 骤降 -> 正常」的锯齿即为整屏闪烁证据。
#
# 用法：
#   pwsh -File scripts/sample-frames.ps1 -Ip 192.168.31.59 -Tap -Count 20 -Tag chat
#   -Tap 先向 (160,150) 注入一次点击（待机时会开始一轮对话）；不带则只采样。
#
# 输入：设备 IP（snapshot_server 默认 8080）。
# 输出：tmp/captures/<tag>/seq-<n>.jpg，并在终端打印 scene 与字节数。

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Ip,
    [int]$Port = 8080,
    [int]$Count = 14,
    [int]$IntervalMs = 300,
    [string]$Tag = "frames",
    [switch]$Tap
)

$ErrorActionPreference = "Stop"
$base = "http://${Ip}:${Port}"
$repoRoot = Split-Path -Parent $PSScriptRoot
$outDir = Join-Path $repoRoot "tmp/captures/$Tag"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

if ($Tap) {
    $body = '{"action":"tap","points":[[160,150]],"hold_ms":80}'
    Invoke-RestMethod -Method Post -Uri "$base/touch" -Body $body -ContentType "application/json" | Out-Null
    Write-Host "tap injected"
}

for ($i = 1; $i -le $Count; $i++) {
    Start-Sleep -Milliseconds $IntervalMs
    $file = Join-Path $outDir ("seq-{0:D2}.jpg" -f $i)
    $scene = "?"
    try {
        $state = Invoke-RestMethod -Uri "$base/state" -TimeoutSec 5
        $scene = $state.scene
        Invoke-WebRequest -Uri "$base/snapshot.jpg" -TimeoutSec 8 -OutFile $file | Out-Null
        "{0,2}  scene={1,-3} bytes={2}" -f $i, $scene, (Get-Item $file).Length
    } catch {
        "{0,2}  FAILED: {1}" -f $i, $_.Exception.Message
    }
}
