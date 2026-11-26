[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$scriptSource = Join-Path $root 'package\primordialis-zh.ps1'

$fixture = Join-Path ([System.IO.Path]::GetTempPath()) ("pzh_modctl_test_" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path (Join-Path $fixture 'fonts') -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $fixture 'translations') -Force | Out-Null

try {
    Copy-Item -LiteralPath $scriptSource -Destination (Join-Path $fixture 'primordialis-zh.ps1') -Force
    '{"name":"PrimordialisZH","version_number":"0.0.0"}' | Set-Content -LiteralPath (Join-Path $fixture 'manifest.json') -Encoding utf8
    'dummy-dll' | Set-Content -LiteralPath (Join-Path $fixture 'PrimordialisZH.dll') -Encoding ascii
    'dummy-font' | Set-Content -LiteralPath (Join-Path $fixture 'fonts\SourceHanSansSC-Semibold.ttf') -Encoding ascii
    "language`tzh_CN`n" | Set-Content -LiteralPath (Join-Path $fixture 'translations\translations_zh_CN.tsv') -Encoding utf8

    $fixtureScript = Join-Path $fixture 'primordialis-zh.ps1'

    function Assert-StatusEnabled([string]$ShellExe, [string[]]$ShellArgs, [string]$Label) {
        $output = & $ShellExe @ShellArgs 2>&1
        if ($LASTEXITCODE -ne 0) {
            throw "$Label failed (exit $LASTEXITCODE): $output"
        }
        $joined = ($output | Out-String)
        if ($joined -notmatch '\benabled\b' -or $joined -notmatch '\bTrue\b' -or $joined -match '\bFalse\b') {
            throw "$Label returned unexpected status:`n$joined"
        }
    }

    # Test all three invocation modes on pwsh, plus Windows PowerShell 5.1 if installed.
    Assert-StatusEnabled 'pwsh' @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $fixtureScript, 'status') 'pwsh -File'
    Assert-StatusEnabled 'pwsh' @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-Command', "& '$fixtureScript' status") 'pwsh -Command'
    Assert-StatusEnabled 'pwsh' @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $scriptSource, 'status', '-ModDirectory', $fixture) 'pwsh -ModDirectory'

    $winPs = Get-Command 'powershell.exe' -ErrorAction SilentlyContinue
    if ($winPs) {
        Assert-StatusEnabled $winPs.Source @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $fixtureScript, 'status') 'powershell 5.1 -File'
        Assert-StatusEnabled $winPs.Source @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-Command', "& '$fixtureScript' status") 'powershell 5.1 -Command'
        Assert-StatusEnabled $winPs.Source @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $scriptSource, 'status', '-ModDirectory', $fixture) 'powershell 5.1 -ModDirectory'
    }

    # Test disable -> enable -> restore -> enable lifecycle.
    $state = (& pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $fixtureScript disable | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $state -ne 'disabled') {
        throw "disable expected 'disabled', got '$state'"
    }
    $state = (& pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $fixtureScript enable | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $state -ne 'enabled') {
        throw "enable expected 'enabled', got '$state'"
    }
    $state = (& pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $fixtureScript restore | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $state -ne 'disabled') {
        throw "restore expected 'disabled', got '$state'"
    }
    $state = (& pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $fixtureScript enable | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $state -ne 'enabled') {
        throw "re-enable expected 'enabled', got '$state'"
    }

    Write-Output 'Controller script checks passed'
} finally {
    if (Test-Path -LiteralPath $fixture) {
        Remove-Item -LiteralPath $fixture -Recurse -Force
    }
}
