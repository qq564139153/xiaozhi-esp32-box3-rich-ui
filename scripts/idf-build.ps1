#!/usr/bin/env pwsh
# 在全新 pwsh 进程里运行 idf.py（默认 build），并先给 PATH 去重。
#
# 为什么需要它：在同一个 PowerShell 会话里反复执行 export.ps1，PATH 会越来越长。
# 一旦超过 cmd.exe 的 8191 字符上限，ninja 通过 cmd.exe 调用的 'python' 会找不到，
# 报 "'python' is not recognized as an internal or external command"。
# 这个错误只在「重新生成资源」时才暴露（改了 Kconfig/sdkconfig 之后），
# 平时增量编译不触发，所以很容易误判成代码问题。
#
# 用法：
#   pwsh -NoProfile -File scripts/idf-build.ps1            # idf.py build
#   pwsh -NoProfile -File scripts/idf-build.ps1 reconfigure
#
# 输入：IDF 位于 C:\esp\esp-idf（与 docs/rich-ui/08-progress.md 一致）。
# 输出：只打印尺寸/错误摘要；完整日志在 build/log/。退出码即 idf.py 的退出码。
param([string]$Action = 'build')

function Compress-Path {
    $env:PATH = (($env:PATH -split ';' | Where-Object { $_ } | Select-Object -Unique) -join ';')
}

$env:PYTHONUTF8 = '1'
Compress-Path
. C:\esp\esp-idf\export.ps1 *> $null
Compress-Path
Write-Host ("PATH length: " + $env:PATH.Length)

Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    idf.py $Action 2>&1 |
        Select-String -Pattern 'binary size|FAILED|not recognized|error:' |
        Select-Object -Last 6
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
