#!/usr/bin/env pwsh
# 反复复位设备并抓串口，统计崩溃次数（复位压测）。
#
# 为什么需要它：偶发崩溃（栈溢出、竞态）一次启动看不出来，必须多次复位统计比例。
# 本仓库曾靠它把「约 1/6 启动崩溃」变成「修复后 0/6」，作为修复的量化证据。
#
# 用法：
#   pwsh -File scripts/reboot-soak.ps1 -Tag before-fix -Runs 6 -Seconds 30
#
# 输入：串口（默认 COM4），靠 RTS 脉冲复位（USB-Serial-JTAG 可用）。
# 输出：tmp/logs/<Tag>-run<N>.txt（每轮原始串口日志）和一行汇总。
# 判定：日志含 "Guru Meditation" / "Backtrace:" / "abort()" 即视为崩溃。
# 前置：设备已烧录目标固件；不会烧录，也不会占用 idf.py monitor。
param(
    [string]$Port = 'COM4',
    [int]$Runs = 6,
    [int]$Seconds = 30,
    [string]$Tag = 'soak'
)

$repoRoot = Split-Path -Parent $PSScriptRoot
$logDir = Join-Path $repoRoot 'tmp/logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null

$crashes = 0
for ($i = 1; $i -le $Runs; $i++) {
    $sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
    $sp.ReadTimeout = 200
    $sp.DtrEnable = $false
    $sp.RtsEnable = $true
    $sp.Open()
    Start-Sleep -Milliseconds 150
    $sp.RtsEnable = $false

    $sb = New-Object System.Text.StringBuilder
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) {
        try { [void]$sb.Append($sp.ReadExisting()) } catch {}
        Start-Sleep -Milliseconds 100
    }
    $sp.Close()

    $text = $sb.ToString()
    Set-Content -Path (Join-Path $logDir ("{0}-run{1}.txt" -f $Tag, $i)) -Value $text -Encoding UTF8
    $crashed = $text -match 'Guru Meditation|Backtrace:|abort\(\)'
    $presence = ([regex]::Matches($text, 'Presence (detected|lost)')).Count
    if ($crashed) { $crashes++ }
    Write-Host ("run {0}: crash={1} presence_events={2} bytes={3}" -f $i, $crashed, $presence, $text.Length)
}
Write-Host ("{0}: {1}/{2} runs crashed" -f $Tag, $crashes, $Runs)
exit ($(if ($crashes -gt 0) { 1 } else { 0 }))
