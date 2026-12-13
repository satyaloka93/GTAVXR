# Prepare an optional local MVGA overlay using the player's imported mod and installed GTA Legacy update.
[CmdletBinding()]
param([string]$Launcher,[string]$DataRoot,[switch]$Disable,[switch]$UsePrepared)
$ErrorActionPreference='Stop'
if(!$DataRoot){
    $base=Join-Path $env:LOCALAPPDATA 'GTAVXR'
    $location=Join-Path $base 'suite-location.json'
    $DataRoot=Join-Path $base 'Suite'
    if(Test-Path -LiteralPath $location -PathType Leaf){
        $record=Get-Content -Raw -Encoding UTF8 -LiteralPath $location|ConvertFrom-Json
        if($record.schema -ne 'gtavxr-suite-data-location-v1' -or ![IO.Path]::IsPathRooted($record.path)){
            throw 'Invalid Suite library location. Select the active data folder in Suite first.'
        }
        $DataRoot=$record.path
    }
}
if(!(Test-Path -LiteralPath (Join-Path $DataRoot 'settings.json') -PathType Leaf)){
    throw "Suite library unavailable at $DataRoot. Check your library drive or open GTAVXR first."
}
$index=Join-Path $DataRoot 'mvga-graphics-v1.json'
if ($Disable) { if(Test-Path -LiteralPath $index){[IO.File]::Delete($index)}; return }
if(!(Test-Path -LiteralPath (Join-Path $DataRoot 'mods\mvga-2-65-vr.json') -PathType Leaf)){
    throw 'Run GTAVXR-MVGA-Setup.exe or use Mods > Add mod to import the original MVGA 2.65 ZIP in Suite first.'
}
if (!$Launcher) {
    Add-Type -AssemblyName System.Windows.Forms
    $picker=New-Object Windows.Forms.OpenFileDialog
    try {
        $picker.Title='Select the GTAVXR.exe opened by your usual shortcut'
        $picker.Filter='GTAVXR launcher (GTAVXR.exe)|GTAVXR.exe'
        if ($picker.ShowDialog() -ne 'OK') { throw 'No launcher selected.' }
        $Launcher=$picker.FileName
    } finally { $picker.Dispose() }
}
[void][Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $Launcher).ProviderPath)
$suite=[GtavxrSuite.Env]::Product($DataRoot)
$blobs=[GtavxrSuite.Blobs]::new($suite)
$mod=Get-Content -Raw -LiteralPath (Join-Path $DataRoot 'mods\mvga-2-65-vr.json') | ConvertFrom-Json
if (!$UsePrepared) {
    $keys=[GtavxrSuite.Content.GtaKeys]::Load($suite.GameDir)
    $rpf=[GtavxrSuite.Content.RpfArchive]::Open((Join-Path $suite.GameDir 'update\update.rpf'),$keys)
}
$utf8=[Text.UTF8Encoding]::new($false)
function Fields($line) {
    if($line -match '^\s*([\w.]+)\s+([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)(?:\s|$)'){return $Matches[1]}
}
function Merge-Lights($stock,$mvga){
    $retail=@{}
    $stockLines=$stock -split '\r?\n'
    foreach($line in $stockLines){$key=Fields $line; if($key){$retail[$key]=$line}}
    $restore=@('car.defaultlight.day.emissive.on','car.defaultlight.night.emissive.on','car.dashlight.intensity')
    foreach($key in $restore){if(!$retail.ContainsKey($key)){throw "Missing retail lighting field $key"}}
    $seen=@{}
    $result=foreach($line in ($mvga -split '\r?\n')){
        $key=Fields $line
        if($key){$seen[$key]=$true}
        if($restore -contains $key){$retail[$key]}else{$line}
    }
    foreach($line in $stockLines){
        $key=Fields $line
        if($key -and !$seen.ContainsKey($key)){$result+=$line}
    }
    return ($result -join "`r`n")
}
# The shipped native MVGA mount has a fixed span for each of its 31 resources.
# DAT accepts horizontal whitespace between fields; the XML parser accepts trailing whitespace.
function Format-MountedText([string]$text,[int]$size,[switch]$Dat) {
    if($Dat -and $utf8.GetByteCount($text) -gt $size){
        $text=[regex]::Replace($text,'(?m)[ \t]+(?=\r?$)','')
        $text=[regex]::Replace($text,'(?m)^([ \t]*[\w.]+)[ \t]+(?=[-+.0-9])',('$1'+"`t"))
    }
    $remaining=$size-$utf8.GetByteCount($text)
    if($remaining -lt 0){throw "Edited MVGA text exceeds its native $size-byte span."}
    return $text+(' '*$remaining)
}
$expected=[ordered]@{
 'hbaosettings.xml'='2A52B04652DC0F49AE6694DD3C9EDF6E94DC8779302BF60ABA748BCA086356FF'
 'visualsettings.dat'='8CEE86C3092D7A486EC22B72B09F60ED30C5D54E6F727D0153F77611A17AF76B'
 'timecycle/timecycle_mods_1.xml'='C4562078B4F796A41648422840A47FDFA76E00442977CC232B217BCAA35971FE'
}
$temp=[IO.Path]::GetTempFileName()
$overlay=@()
try{
 foreach($rel in $expected.Keys){
    $member="common/data/$rel"
    $file=@($mod.files | Where-Object path -eq "gtavxr_mvga147/$member")
    if($file.Count -ne 1 -or $file[0].sha256 -ne $expected[$rel]){throw "Unexpected MVGA input for $rel"}
    $file=$file[0]
    $blobs.Verify($file.sha256,$file.bytes)
    if ($UsePrepared) {
        if ($rel -eq 'timecycle/timecycle_mods_1.xml') { $overlay+=$file; continue }
        $prepared=Join-Path (Join-Path $PSScriptRoot 'prepared') $rel
        $hash=if ($rel -eq 'hbaosettings.xml') {'25DCAA12AF185F1EACDDDD870DE162BF17CC45C468D6F9938E9648D4E744C0AD'} else {'6359DE6450C093464EA12CBD284C8CD4A2B93E71B4B826EE7E532D6BFA3F62D4'}
        $replacement=$blobs.PutFile($prepared,$file.path)
        if ($replacement.bytes -ne $file.bytes -or $replacement.sha256 -ne $hash) {throw "Unexpected prepared file for $rel"}
        $overlay+=$replacement
        continue
    }
    $entry=$rpf.Find($member)
    if(!$entry){throw "Missing $member in GTA update"}
    $stock=$rpf.Extract($entry)
    $source=$blobs.PathOf($file.sha256)
    switch($rel){
      'hbaosettings.xml' {
        $text=Format-MountedText $utf8.GetString($stock) $file.bytes
        [void]([xml]$text)
        [IO.File]::WriteAllText($temp,$text,$utf8)
      }
      'visualsettings.dat' {
        $text=Merge-Lights $utf8.GetString($stock) ([IO.File]::ReadAllText($source))
        [IO.File]::WriteAllText($temp,(Format-MountedText $text $file.bytes -Dat),$utf8)
      }
      'timecycle/timecycle_mods_1.xml' {
        # The merged modern timecycle exceeds the native resource span. Use MVGA's original.
        [IO.File]::WriteAllBytes($temp,[IO.File]::ReadAllBytes($source))
      }
    }
    if(([IO.FileInfo]$temp).Length -ne $file.bytes){throw "Incompatible native size for $rel"}
    $overlay+=$blobs.PutFile($temp,$file.path)
 }
 [GtavxrSuite.Json]::Atomic($index,[GtavxrSuite.FileRef[]]$overlay)
 $overlay | Format-Table path,bytes,sha256 -AutoSize
}finally{[IO.File]::Delete($temp)}
