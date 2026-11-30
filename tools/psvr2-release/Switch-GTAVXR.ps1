[CmdletBinding()]
param([ValidateSet('Menu','Port','Upstream','Status')][string]$Mode='Menu', [string]$Launcher)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Read-Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }
function Require-Hash([string]$Path, [string]$Expected) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf) -or (Read-Hash $Path) -ne $Expected) {
        throw "File missing or SHA-256 mismatch: $Path"
    }
}

function Pick-Launcher {
    $beside = Join-Path $PSScriptRoot 'GTAVXR.exe'
    $installed = Join-Path $env:LOCALAPPDATA 'Programs\GTAVXR\GTAVXR.exe'
    foreach ($candidate in @($beside,$installed)) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
    }
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object Windows.Forms.OpenFileDialog
    try {
        $dialog.Title = 'Select the GTAVXR 1.0.5 launcher you normally open'
        $dialog.Filter = 'GTAVXR launcher (GTAVXR.exe)|GTAVXR.exe'
        if ($dialog.ShowDialog() -ne 'OK') { throw 'No launcher selected.' }
        return $dialog.FileName
    } finally { $dialog.Dispose() }
}

function Read-Mode {
    $hash = Read-Hash $Launcher
    if ($hash -eq $release.upstream) { return 'Upstream' }
    if ($hash -eq $release.port) { return 'Port' }
    throw "Unrecognized GTAVXR.exe ($hash). Select the official GTAVXR 1.0.5 launcher or this PSVR2 release."
}

function Build-Port([string]$Source, [string]$Output) {
    $delta = Join-Path $PSScriptRoot 'GTAVXR-PSVR2.delta'
    Require-Hash $delta $release.delta
    if (!('GtavxrDeltaDecoder' -as [type])) {
        Add-Type @'
using System.Runtime.InteropServices;
public class GtavxrDeltaDecoder {
    [DllImport("msdelta.dll", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    public static extern bool ApplyDeltaW(long flags, string source, string delta, string target);
}
'@
    }
    if (![GtavxrDeltaDecoder]::ApplyDeltaW(0,$Source,$delta,$Output)) {
        throw (New-Object ComponentModel.Win32Exception)
    }
    Require-Hash $Output $release.port
}

$release = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'release.json') | ConvertFrom-Json
if (!$Launcher) { $Launcher = Pick-Launcher }
$Launcher = (Resolve-Path -LiteralPath $Launcher).ProviderPath
$current = Read-Mode
Write-Host "Launcher: $Launcher"
Write-Host "Active build: $current"
if ($Mode -eq 'Menu') {
    Write-Host '1. Use PSVR2 port'
    Write-Host '2. Restore upstream 1.0.5'
    Write-Host '3. Exit'
    switch (Read-Host 'Choose 1, 2 or 3') {
        '1' { $Mode='Port' }
        '2' { $Mode='Upstream' }
        '3' { return }
        default { throw 'Unknown choice.' }
    }
}
if ($Mode -eq 'Status') { return }
$folder = Split-Path -Parent $Launcher
$backup = Join-Path $folder 'GTAVXR.upstream-1.0.5.exe.bak'
$lockPath = Join-Path $folder '.gtavxr-switch.lock'
$lock = [IO.File]::Open($lockPath,'OpenOrCreate','ReadWrite','None')
try {
    $current = Read-Mode
    if ($current -eq 'Port') { Require-Hash $backup $release.upstream }
    if ($current -eq $Mode) { Write-Host "Already using $Mode."; return }
    $temp = Join-Path $folder ('.gtavxr-switch-' + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        if ($Mode -eq 'Port') {
            if (!(Test-Path -LiteralPath $backup)) {
                [IO.File]::Copy($Launcher,$temp)
                Require-Hash $temp $release.upstream
                [IO.File]::Move($temp,$backup)
            }
            Require-Hash $backup $release.upstream
            Build-Port $backup $temp
            $expected = $release.port
        } else {
            [IO.File]::Copy($backup,$temp)
            $expected = $release.upstream
        }
        Require-Hash $temp $expected
        if ((Read-Mode) -ne $current) { throw 'The launcher changed while switching.' }
        # File.Replace commits a single verified file atomically on the launcher volume.
        $previous = $temp + '.previous'
        [IO.File]::Replace($temp,$Launcher,$previous)
        Require-Hash $Launcher $expected
        [IO.File]::Delete($previous)
        Write-Host "$Mode is active. Open your usual GTAVXR shortcut to play."
    } finally { [IO.File]::Delete($temp) }
} finally { $lock.Dispose() }
