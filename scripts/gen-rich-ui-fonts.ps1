<#
.SYNOPSIS
    Regenerate the checked-in rich-UI LVGL fonts.

.DESCRIPTION
    The rich UI keeps its static fonts in the repository so a build never depends
    on the assets partition. Three fonts are generated:

      rich_ui_font_16.c        CJK + ASCII at 16 px, used for every static label.
      rich_ui_font_12.c        CJK + ASCII at 12 px, hints and quick-panel captions.
      rich_ui_font_clock_48.c  Montserrat digits, the ambient-mode big clock.
      rich_ui_font_clock_28.c  Montserrat digits, temperature and standby clock.

    The 16 px glyph set is derived from the source tree, not hand-maintained:
    every CJK character that appears in the rich-UI sources or in
    `main/assets/lang_config.h` is collected automatically. That way adding a new
    Chinese string cannot silently render as blank boxes on the device.

    Requires Node.js (lv_font_conv is fetched with npx on first use) and the
    Noto Sans CJK SC + Montserrat sources.

.EXAMPLE
    pwsh -File scripts/gen-rich-ui-fonts.ps1
#>
[CmdletBinding()]
param(
    [string]$RepoRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$CjkFont,
    [string]$MontserratFont
)

$ErrorActionPreference = 'Stop'

function Resolve-FirstExisting {
    param([string[]]$Candidates, [string]$What)
    foreach ($candidate in $Candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return (Resolve-Path -LiteralPath $candidate).Path }
    }
    throw "Cannot find $What. Looked in:`n  $($Candidates -join "`n  ")"
}

if (-not $CjkFont) {
    $CjkFont = Resolve-FirstExisting -What 'a Noto Sans CJK SC source font' -Candidates @(
        'C:\Windows\Fonts\NotoSansSC-VF.ttf',
        (Join-Path $RepoRoot 'managed_components/78__xiaozhi-fonts/source/Noto_Sans_SC/static/NotoSansSC-Regular.ttf'),
        'C:\Windows\Fonts\msyh.ttc',
        '/usr/share/fonts/opentype/noto/NotoSansCJKsc-Regular.otf'
    )
}

if (-not $MontserratFont) {
    $MontserratFont = Resolve-FirstExisting -What 'the Montserrat source font' -Candidates @(
        (Join-Path $RepoRoot 'managed_components/lvgl__lvgl/scripts/built_in_font/Montserrat-Medium.ttf'),
        'C:\Windows\Fonts\Montserrat-Medium.ttf'
    )
}

$outDir = Join-Path $RepoRoot 'main/display/rich_ui'
$workDir = Join-Path $RepoRoot 'tmp/fontgen'
New-Item -ItemType Directory -Force -Path $workDir | Out-Null

# --- Collect the CJK glyph set from the source tree -------------------------
$scanFiles = @()
$scanFiles += Get-ChildItem -Path (Join-Path $RepoRoot 'main/display/rich_ui') -Filter '*.cc' -File
$scanFiles += Get-ChildItem -Path (Join-Path $RepoRoot 'main/display/rich_ui') -Filter '*.h' -File
$scanFiles += Get-ChildItem -Path (Join-Path $RepoRoot 'main/standby') -Filter '*.cc' -File -ErrorAction SilentlyContinue
$scanFiles += Get-ChildItem -Path (Join-Path $RepoRoot 'main/standby') -Filter '*.h' -File -ErrorAction SilentlyContinue
$scanFiles += Get-Item -LiteralPath (Join-Path $RepoRoot 'main/assets/lang_config.h')

$chars = New-Object 'System.Collections.Generic.SortedSet[int]'
# 只收集「字符串字面量」里的字符，不收注释。
# 为什么：仓库规定新增注释一律用中文，如果连注释里的汉字也收进字库，字形数会从
# 约 300 涨到 900 以上，16 px 与 12 px 两个字体一共多出约 250 KB 固件体积，
# 而这些字永远不会显示在屏幕上。
# 用一个交替正则同时匹配「字符字面量 / 字符串 / 行注释 / 块注释」，按出现顺序消费，
# 这样字符串里的 // （例如 URL）不会被误当成注释，'"' 也不会被误当成字符串起点。
$tokenPattern = [regex]::new(
    "'(?:\\.|[^'\\\r\n])'|`"(?:\\.|[^`"\\\r\n])*`"|//[^\r\n]*|/\*[\s\S]*?\*/")

foreach ($file in $scanFiles) {
    $raw = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8
    $literals = New-Object System.Text.StringBuilder
    foreach ($match in $tokenPattern.Matches($raw)) {
        if ($match.Value.StartsWith('"')) { [void]$literals.Append($match.Value) }
    }
    $text = $literals.ToString()
    foreach ($ch in $text.ToCharArray()) {
        $code = [int][char]$ch
        # ASCII printable, Latin-1 supplement (degree sign), CJK punctuation and CJK ideographs.
        $wanted = ($code -ge 0x20 -and $code -le 0x7E) -or
                  ($code -ge 0xA0 -and $code -le 0xFF) -or
                  ($code -ge 0x2000 -and $code -le 0x206F) -or
                  ($code -ge 0x3000 -and $code -le 0x303F) -or
                  ($code -ge 0x4E00 -and $code -le 0x9FFF) -or
                  ($code -ge 0xFF00 -and $code -le 0xFFEF)
        if ($wanted) { [void]$chars.Add($code) }
    }
}

# Symbols the UI formats at runtime but never spells out in a literal.
foreach ($ch in '°/-%.:'.ToCharArray()) { [void]$chars.Add([int][char]$ch) }

$symbolString = -join ($chars | ForEach-Object { [char]$_ })
$symbolFile = Join-Path $workDir 'rich-ui-symbols.txt'
# One glyph per line keeps the argument list short and avoids shell quoting issues.
Set-Content -LiteralPath $symbolFile -Value ($chars | ForEach-Object { [char]$_ }) -Encoding UTF8
Write-Host ("Collected {0} glyphs for the 16 px font" -f $chars.Count)

# --- Generate ---------------------------------------------------------------
$env:PYTHONUTF8 = '1'

function Invoke-FontConv {
    param([string[]]$Arguments, [string]$OutputName)
    $target = Join-Path $workDir $OutputName
    Write-Host "lv_font_conv -> $OutputName"
    & npx --yes lv_font_conv @Arguments -o $target
    if ($LASTEXITCODE -ne 0) { throw "lv_font_conv failed for $OutputName" }
    if (-not (Test-Path -LiteralPath $target)) { throw "lv_font_conv produced no output for $OutputName" }
    return $target
}

$font16 = Invoke-FontConv -OutputName 'rich_ui_font_16.c' -Arguments @(
    '--font', $CjkFont,
    '--size', '16', '--bpp', '4', '--format', 'lvgl',
    '--symbols', $symbolString,
    '--no-compress', '--no-prefilter',
    '--lv-font-name', 'rich_ui_font_16'
)

$font12 = Invoke-FontConv -OutputName 'rich_ui_font_12.c' -Arguments @(
    '--font', $CjkFont,
    '--size', '12', '--bpp', '4', '--format', 'lvgl',
    '--symbols', $symbolString,
    '--no-compress', '--no-prefilter',
    '--lv-font-name', 'rich_ui_font_12'
)

$clock48 = Invoke-FontConv -OutputName 'rich_ui_font_clock_48.c' -Arguments @(
    '--font', $MontserratFont,
    '--size', '48', '--bpp', '4', '--format', 'lvgl',
    '--symbols', '0123456789:',
    '--no-compress', '--no-prefilter',
    '--lv-font-name', 'rich_ui_font_clock_48'
)

$clock28 = Invoke-FontConv -OutputName 'rich_ui_font_clock_28.c' -Arguments @(
    '--font', $MontserratFont,
    '--size', '28', '--bpp', '4', '--format', 'lvgl',
    '--symbols', '0123456789:°C.-/ ',
    '--no-compress', '--no-prefilter',
    '--lv-font-name', 'rich_ui_font_clock_28'
)

# --- Install with the provenance header ------------------------------------
$header = @(
    '/*******************************************************************************',
    ' * Generated by scripts/gen-rich-ui-fonts.ps1 -- do not edit by hand.',
    ' *',
    ' * Source font: {0}',
    ' * Size: {1} px, Bpp: 4, no compression, no prefilter.',
    ' * See docs/rich-ui/font-notice.md for licensing.',
    ' ******************************************************************************/',
    ''
) -join "`n"

function Install-Font {
    param([string]$Generated, [string]$Destination, [string]$SourceFont, [string]$Size)
    $body = Get-Content -LiteralPath $Generated -Raw -Encoding UTF8
    $prefix = ($header -f $SourceFont, $Size)
    Set-Content -LiteralPath $Destination -Value ($prefix + $body) -Encoding UTF8 -NoNewline
    $bytes = (Get-Item -LiteralPath $Destination).Length
    Write-Host ("  {0}  {1:N0} bytes" -f (Split-Path -Leaf $Destination), $bytes)
}

Install-Font -Generated $font16  -Destination (Join-Path $outDir 'rich_ui_font_16.c')       -SourceFont (Split-Path -Leaf $CjkFont)        -Size '16'
Install-Font -Generated $font12  -Destination (Join-Path $outDir 'rich_ui_font_12.c')       -SourceFont (Split-Path -Leaf $CjkFont)        -Size '12'
Install-Font -Generated $clock48 -Destination (Join-Path $outDir 'rich_ui_font_clock_48.c') -SourceFont (Split-Path -Leaf $MontserratFont) -Size '48'
Install-Font -Generated $clock28 -Destination (Join-Path $outDir 'rich_ui_font_clock_28.c') -SourceFont (Split-Path -Leaf $MontserratFont) -Size '28'

Write-Host 'Done. Rebuild and check that no static label renders as a blank box.'
