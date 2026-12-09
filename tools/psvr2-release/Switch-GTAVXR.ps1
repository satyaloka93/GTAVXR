[CmdletBinding()]
param([ValidateSet('Menu','Port','Upstream','Status')][string]$Mode='Menu', [string]$Launcher, [string]$UpstreamSource)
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
    # A portable copy remembers the target selected in its own file picker.
    $candidates = @($beside)
    if (Test-Path -LiteralPath $selection -PathType Leaf) {
        $saved = [IO.File]::ReadAllText($selection).Trim()
        if ($saved -and [IO.Path]::IsPathRooted($saved)) { $candidates += $saved }
    }
    foreach ($candidate in ($candidates + $installedLauncher)) {
        if ((Test-Path -LiteralPath $candidate -PathType Leaf) -and (Read-Mode $candidate -SkipUnrecognized)) {
            return $candidate
        }
    }
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object Windows.Forms.OpenFileDialog
    try {
        $dialog.Title = 'Select the GTAVXR 1.0.5 launcher you normally open'
        $dialog.Filter = 'GTAVXR launcher (GTAVXR.exe)|GTAVXR.exe'
        while ($dialog.ShowDialog() -eq 'OK') {
            try { [void](Read-Mode $dialog.FileName) }
            catch {
                [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'Select GTAVXR.exe')
                continue
            }
            try { [IO.File]::WriteAllText($selection,$dialog.FileName) }
            catch { Write-Warning 'Could not remember the launcher path for next time.' }
            return $dialog.FileName
        }
        throw 'No launcher selected.'
    } finally { $dialog.Dispose() }
}

function Read-Mode([string]$Path = $Launcher, [switch]$SkipUnrecognized) {
    $gameExe = [IO.Path]::GetFileName($Path) -in @('GTAVXR_SourceBaseline.exe','GTA5.exe','GTA5_Enhanced.exe')
    $hash = if (!$gameExe) { Read-Hash $Path }
    if ($gameExe -or $hash -eq 'A6776E715859B9299A2951018FE639198FA7B7CCEA5322985B6A06C99ABE390D') {
        if ($SkipUnrecognized) { return }
        throw "You selected the game executable at $Path. Select GTAVXR.exe from the Target field of your usual GTAVXR shortcut. The standard installation is $installedLauncher."
    }
    if ($hash -eq $release.upstream) { return 'Upstream' }
    if ($hash -eq $release.port) { return 'Port' }
    # Both published PSVR2.1 and PSVR2.2 packages produced the same launcher.
    if ($hash -eq 'EF65014ADF53DAE2ECD62364832D422654D5F03CF8F32BF944F392F2B1E04A09') { return 'PSVR2.1/.2' }
    if ($hash -eq '8AFC0975F11ADC88008A95579069CE9E2B301AB2D0BAA50801B3DFF92CDAEDFB') { return 'PSVR2.3' }
    if ($hash -eq '22BF921C2A98B03B772AE8870FA9ACE231CF9F4B746952F741CCC4F55471D46A') { return 'PSVR2.4' }
    if ($hash -eq 'A45DDABB9AFBAD7E0322A049A7004CC187A64E5B8915294570ECAB31D08D71B9') { return 'PSVR2.5' }
    if ($hash -eq '5E71783EE3CA147975262B79674DEC324316D65AE3CF9CAC6F850656B495A9C4') { return 'PSVR2.6 preview' }
    if ($hash -eq '1306EB1D5BBAAB79FB2DAEBD8702C47AF671BB0F0EF1212D33D31338D056851B') { return 'PSVR2.6' }
    if ($hash -eq '2B2ACE452156450D338E30B100B88D13AA5BB13A66861ADBE60C332FA9AF59F3') { return 'DriveV preview' }
    if ($hash -eq $developmentHash) { return 'Development' }
    if (!$SkipUnrecognized) {
        throw "Unrecognized launcher at $Path ($hash). Select upstream 1.0.5, the PSVR2 release or its supported development launcher."
    }
}

function Save-VerifiedCopy([string]$Source,[string]$Destination,[string]$Expected) {
    if (Test-Path -LiteralPath $Destination) { Require-Hash $Destination $Expected; return }
    $stage = $Destination + '.' + [guid]::NewGuid().ToString('N') + '.tmp'
    try {
        [IO.File]::Copy($Source,$stage)
        Require-Hash $stage $Expected
        [IO.File]::Move($stage,$Destination)
    } finally { [IO.File]::Delete($stage) }
}

function Save-Upstream([string]$ActiveMode) {
    if (Test-Path -LiteralPath $backup) { Require-Hash $backup $release.upstream; return }
    if ($ActiveMode -eq 'Upstream') { Save-VerifiedCopy $Launcher $backup $release.upstream; return }
    if ($UpstreamSource) {
        Save-VerifiedCopy (Resolve-Path -LiteralPath $UpstreamSource).ProviderPath $backup $release.upstream
        return
    }
    $candidates = @((Join-Path $env:USERPROFILE 'Downloads\GTAVXR-1.0.5\GTAVXR.exe'),
                    (Join-Path $PSScriptRoot 'GTAVXR.exe'),
                    (Join-Path $env:LOCALAPPDATA 'Programs\GTAVXR\GTAVXR.exe'))
    foreach ($source in $candidates) {
        if ((Test-Path -LiteralPath $source -PathType Leaf) -and (Read-Hash $source) -eq $release.upstream) {
            Save-VerifiedCopy $source $backup $release.upstream
            return
        }
    }
    $download = $backup + '.' + [guid]::NewGuid().ToString('N') + '.tmp'
    try {
        Write-Host 'Getting the official GTAVXR 1.0.5 launcher from LVL-VR on GitHub...'
        Invoke-WebRequest -UseBasicParsing -TimeoutSec 90 -Uri 'https://github.com/LVL-VR/GTAVXR/releases/download/v1.0.5/GTAVXR.exe' -OutFile $download
        Require-Hash $download $release.upstream
        [IO.File]::Move($download,$backup)
    } finally { [IO.File]::Delete($download) }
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

$developmentHash = '11B04AB4FAEAFD1B173065770C6F254A0B3FFE4F7DCC69EBFA0803405516B13E'
$selection = Join-Path $PSScriptRoot 'launcher-path.local.txt'
$installedLauncher = Join-Path $env:LOCALAPPDATA 'Programs\GTAVXR\GTAVXR.exe'
$release = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'release.json') | ConvertFrom-Json
if (!$Launcher) { $Launcher = Pick-Launcher }
$Launcher = (Resolve-Path -LiteralPath $Launcher).ProviderPath
$current = Read-Mode
Write-Host "Launcher: $Launcher"
if ($current -eq 'Port') { Write-Host "Active build: $($release.release)" }
else { Write-Host "Active build: $current" }
if ($Mode -eq 'Menu') {
    Write-Host "1. Use PSVR2 port ($($release.release))"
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
    if ($current -eq $Mode) { Write-Host "Already using $Mode."; return }
    $temp = Join-Path $folder ('.gtavxr-switch-' + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        Save-Upstream $current
        if ($current -eq 'Development') {
            $developmentBackup = Join-Path $folder 'GTAVXR.development-11B04AB4.exe.bak'
            Save-VerifiedCopy $Launcher $developmentBackup $developmentHash
        }
        if ($Mode -eq 'Port') {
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
