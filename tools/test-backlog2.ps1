# Freeze one candidate, install it in Isolde-Test, and exercise the available
# production journeys before evaluating the complete Backlog 2 acceptance gate.
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$')]
    [string]$RunId,
    [string]$Python = 'python',
    [string[]]$Cases,
    [switch]$ReuseInstalled,
    [switch]$ReportOnly
)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Use PowerShell 7.' }
if ($ReuseInstalled -and $ReportOnly) { throw 'Choose either ReuseInstalled or ReportOnly.' }
$repository = Split-Path $PSScriptRoot -Parent
$evidence = Join-Path $repository "build/vm-oracle/$RunId"
$runner = Join-Path $PSScriptRoot 'vm-test.ps1'
$gate = Join-Path $PSScriptRoot 'backlog2-acceptance.py'
$exporter = Join-Path $PSScriptRoot 'export-backlog2-receipts.py'
$pythonCommand = (Get-Command $Python -CommandType Application).Source
if ((Get-Item -LiteralPath $pythonCommand).Length -eq 0) {
    throw 'Python resolves to an app alias. Pass the installed executable using -Python.'
}
& $pythonCommand -B -c 'import sys; sys.exit(0 if sys.version_info >= (3, 9) else 1)'
if ($LASTEXITCODE) { throw 'Backlog 2 acceptance requires Python 3.9 or newer.' }

$runError = $null
if (!$ReportOnly) {
    $journeys = @(
        'pastel', 'lounge', 'studio', 'studio-designs', 'themes', 'theme-hierarchy', 'themefaults', 'studio-search',
        'history', 'episode-return', 'local-search', 'movieart', 'audio-display', 'sources', 'kodi-import',
        'playlists', 'playlist-shelf', 'playlist-playback',
        'guide-lifecycle', 'guide-features', 'guide-reopen', 'music-transport'
    )
    try {
        # Failed prerequisites prevent deployment or visual input. The visual
        # runner collects independent failures after verified restoration.
        if (!$ReuseInstalled) {
            & $runner Test -RunId $RunId -Suite all
            & $runner Deploy -RunId $RunId
        }
        # Visual checks the installed release against the original passing payload.
        & $runner Visual -RunId $RunId -Installed -Cases $(if($Cases.Count){$Cases}else{$journeys}) -ReplayGuideFixtures
    } catch {
        $runError = $_.Exception.Message
        Write-Warning $runError
    }
}

if (!(Test-Path -LiteralPath $evidence -PathType Container)) {
    throw "No VM evidence for $RunId."
}
$result = & $pythonCommand -B $exporter $evidence
$gateExitCode = $LASTEXITCODE
$report = Join-Path $evidence 'backlog2-acceptance.json'
$result | Set-Content -LiteralPath $report -Encoding utf8
Write-Host "BACKLOG2_REPORT=$report"
if ($gateExitCode -ne 0 -or $runError) {
    throw "Backlog 2 acceptance failed. See $report and the VM attempt logs."
}
