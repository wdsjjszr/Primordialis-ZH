[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('status', 'enable', 'disable', 'restore')]
    [string]$Action = 'status',

    [string]$ModDirectory
)

$ErrorActionPreference = 'Stop'
if (-not $ModDirectory) {
    $ModDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
}
$modRoot = (Resolve-Path -LiteralPath $ModDirectory).Path
$manifestPath = Join-Path $modRoot 'manifest.json'
$enabledDll = Join-Path $modRoot 'PrimordialisZH.dll'
$disabledDll = Join-Path $modRoot 'PrimordialisZH.dll.disabled'
$requiredFiles = @(
    'fonts\SourceHanSansSC-Semibold.ttf',
    'translations\translations_zh_CN.tsv'
)

if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "PrimordialisZH manifest was not found in '$modRoot'."
}
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.name -ne 'PrimordialisZH') {
    throw "'$modRoot' is not the PrimordialisZH mod directory."
}

function Assert-GameStopped {
    $running = Get-Process -Name primordialis, primordialis_avx, primordialis_sse3 -ErrorAction SilentlyContinue
    if ($running) {
        throw 'Close Primordialis before changing the mod DLL state.'
    }
}

function Get-ModState {
    if ((Test-Path -LiteralPath $enabledDll -PathType Leaf) -and
        (Test-Path -LiteralPath $disabledDll -PathType Leaf)) {
        return 'conflict'
    }
    if (Test-Path -LiteralPath $enabledDll -PathType Leaf) {
        return 'enabled'
    }
    if (Test-Path -LiteralPath $disabledDll -PathType Leaf) {
        return 'disabled'
    }
    return 'not-installed'
}

switch ($Action) {
    'status' {
        $missing = @($requiredFiles | Where-Object {
            -not (Test-Path -LiteralPath (Join-Path $modRoot $_) -PathType Leaf)
        })
        [PSCustomObject]@{
            ModDirectory = $modRoot
            State = Get-ModState
            ResourcesPresent = ($missing.Count -eq 0)
            MissingResources = $missing
        }
    }
    'enable' {
        Assert-GameStopped
        if ((Get-ModState) -eq 'conflict') {
            throw 'Both enabled and disabled DLL files exist; resolve the duplicate before enabling.'
        }
        foreach ($file in $requiredFiles) {
            if (-not (Test-Path -LiteralPath (Join-Path $modRoot $file) -PathType Leaf)) {
                throw "Required runtime resource is missing: $file"
            }
        }
        if (Test-Path -LiteralPath $disabledDll -PathType Leaf) {
            Move-Item -LiteralPath $disabledDll -Destination $enabledDll -ErrorAction Stop
        } elseif (-not (Test-Path -LiteralPath $enabledDll -PathType Leaf)) {
            throw 'PrimordialisZH.dll was not found.'
        }
        Get-ModState
    }
    { $_ -in 'disable', 'restore' } {
        Assert-GameStopped
        if ((Get-ModState) -eq 'conflict') {
            throw 'Both enabled and disabled DLL files exist; resolve the duplicate before restoring.'
        }
        if (Test-Path -LiteralPath $enabledDll -PathType Leaf) {
            Move-Item -LiteralPath $enabledDll -Destination $disabledDll -ErrorAction Stop
        }
        Get-ModState
    }
}
