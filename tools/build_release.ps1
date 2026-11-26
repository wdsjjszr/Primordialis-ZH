[CmdletBinding()]
param(
    [string]$Compiler = (Get-Command g++ -ErrorAction Stop).Source,
    [string]$Python = (Get-Command python -ErrorAction Stop).Source,
    [string]$EnglishTsv = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    New-Item -ItemType Directory -Path 'build', 'package/fonts', 'package/translations' -Force | Out-Null
    $manifest = Get-Content -LiteralPath 'package/manifest.json' -Raw | ConvertFrom-Json
    $versionDefine = '-DPZH_VERSION=' + $manifest.version_number
    $core = @(
        'src/charset.cpp', 'src/glyph_map.cpp', 'src/legacy_glyph_tokens.cpp',
        'src/font_atlas.cpp', 'src/runtime_helpers.cpp',
        'src/stb_truetype_impl.cpp', 'src/translation_table.cpp'
    )
    $common = @('-std=c++20', '-Wall', '-Wextra', '-Werror', '-Isrc', '-Ithird_party/stb')
    $testNames = @(
        'charset_test', 'glyph_map_test', 'legacy_glyph_tokens_test',
        'font_atlas_test', 'translation_table_test', 'game_text_model_test',
        'runtime_helpers_test'
    )

    foreach ($name in $testNames) {
        & $Compiler @common @core "tests/$name.cpp" -o "build/$name.exe"
        if ($LASTEXITCODE -ne 0) { throw "Compile failed: $name" }
        & "build/$name.exe"
        if ($LASTEXITCODE -ne 0) { throw "Test failed: $name" }
    }

    & $Compiler @common $versionDefine -O2 -DNDEBUG -s -static -static-libgcc -static-libstdc++ -shared `
        -Ithird_party/Plasmid src/primordialis_zh.cpp @core `
        -o build/PrimordialisZH.dll -luser32 -lopengl32
    if ($LASTEXITCODE -ne 0) { throw 'Release DLL build failed' }

    & $Compiler @common @core tools/font_probe.cpp -o build/font_probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Font probe build failed' }
    & build/font_probe.exe fonts/SourceHanSansSC-Semibold.ttf 24 30 60 120 -- translations/translations_zh_CN.tsv
    if ($LASTEXITCODE -ne 0) { throw 'Font probe failed' }

    $lintArgs = @('tools/tsv_lint.py', '--english', 'translations/translations_en_source.tsv',
                  '--baseline', 'translations/translations_en_source.tsv',
                  '--localized', 'translations/translations_zh_CN.tsv')
    if ($EnglishTsv -and (Test-Path -LiteralPath $EnglishTsv -PathType Leaf)) {
        $lintArgs = @('tools/tsv_lint.py', '--english', $EnglishTsv,
                      '--baseline', 'translations/translations_en_source.tsv',
                      '--localized', 'translations/translations_zh_CN.tsv')
    }
    & $Python -X utf8 @lintArgs
    if ($LASTEXITCODE -ne 0) { throw 'Translation lint failed' }

    Copy-Item -LiteralPath 'build/PrimordialisZH.dll' -Destination 'package/PrimordialisZH.dll' -Force
    Copy-Item -LiteralPath 'translations/translations_zh_CN.tsv' -Destination 'package/translations/translations_zh_CN.tsv' -Force
    Copy-Item -LiteralPath 'fonts/SourceHanSansSC-Semibold.ttf' -Destination 'package/fonts/SourceHanSansSC-Semibold.ttf' -Force
    Copy-Item -LiteralPath 'fonts/LICENSE-SourceHanSans.txt' -Destination 'package/fonts/LICENSE-SourceHanSans.txt' -Force
    Copy-Item -LiteralPath 'CHANGELOG.md' -Destination 'package/CHANGELOG.md' -Force
    pwsh -NoProfile -ExecutionPolicy Bypass -File 'package/primordialis-zh.ps1' status | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Package resource check failed' }
    pwsh -NoProfile -ExecutionPolicy Bypass -File 'tests/test_controller_script.ps1'
    if ($LASTEXITCODE -ne 0) { throw 'Controller script test failed' }

    $archive = "build/PrimordialisZH-$($manifest.version_number).zip"
    Compress-Archive -Path 'package/*' -DestinationPath $archive -Force
    Write-Output "Release package: $((Resolve-Path $archive).Path)"
} finally {
    Pop-Location
}
