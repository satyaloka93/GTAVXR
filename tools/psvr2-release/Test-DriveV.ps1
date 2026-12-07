# Import the Legacy OIV in an isolated Suite library and verify the handling data GTA would mount.
param([Parameter(Mandatory)][string]$Launcher, [Parameter(Mandatory)][string]$InstallOiv,
      [Parameter(Mandatory)][string]$GameDir, [Parameter(Mandatory)][string]$TestRoot, [string]$SecondArchive)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $TestRoot){throw 'Choose a fresh test directory.'}
$root=[IO.Directory]::CreateDirectory($TestRoot).FullName
[void][Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $Launcher).Path)
$envData=[GtavxrSuite.Env]::Product($root)
$s=$envData.LoadSettings()
$s.game_dir=(Resolve-Path -LiteralPath $GameDir).Path
$envData.SaveSettings($s)
$archive=(Resolve-Path -LiteralPath $InstallOiv).Path
$sources=[GtavxrSuite.ContentSources]::new($envData)
$importer=[GtavxrSuite.Importers]::new($envData)
$mod=$importer.ImportArchive($archive)
if($mod.name -ne 'DriveV' -or $mod.version -ne '7.5'){throw 'Expected the original Legacy 7.5 installer.'}
if ($SecondArchive) {
    $repeat=$importer.ImportArchive((Resolve-Path -LiteralPath $SecondArchive).Path)
    if ($repeat.id -ne $mod.id) {throw 'Reimport created a second DriveV card.'}
}
if (([GtavxrSuite.Library]::new($envData)).Mods().Count -ne 1) {throw 'Unexpected extra mod cards.'}
$spec=@{id='suite';game_dir=$s.game_dir;sources=@(@{id=$mod.id;name=$mod.name;kind='oiv';root=$sources.Tree($mod)})}
$specFile=Join-Path $root 'spec.json'
$spec | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 -LiteralPath $specFile
$out=Join-Path $root 'build'
[void][GtavxrSuite.Content.ContentCli]::Run($specFile,$out)
$report=Get-Content -Raw -LiteralPath (Join-Path $out 'build-report.json') | ConvertFrom-Json
if($report.status -ne 'PROFILE_BUILT' -or $report.files -ne 4 -or $report.merged.Count -ne 4){throw 'Expected four mounted handling tables.'}
$base=@($report.merged | Where-Object target -eq 'common/data/handling.meta' | Where-Object archive -eq 'update/update.rpf')[0]
[xml]$xml=Get-Content -Raw -LiteralPath (Join-Path (Join-Path $out 'files') $base.out)
$bati=$xml.SelectSingleNode("//HandlingData/Item[handlingName='BATI']")
$adder=$xml.SelectSingleNode("//HandlingData/Item[handlingName='ADDER']")
if([double]$bati.fInitialDriveForce.value -ne 0.514 -or [double]$bati.fBrakeForce.value -ne 0.8 -or
   [double]$bati.SubHandlingData.SelectSingleNode("Item[@type='CBikeHandlingData']").fMaxBankAngle.value -ne 40 -or
   [double]$adder.fSteeringLock.value -ne 40.2){throw 'DriveV physics did not reach the mounted files.'}
# An unrelated handling document must still use the conservative merge for shared vehicle records.
$retail='<CHandlingDataMgr><HandlingData><Item type="CHandlingData"><handlingName>BATI</handlingName><fBrakeForce value="1.4"/><fCollisionDamageMult value="1"/></Item></HandlingData></CHandlingDataMgr>'
$other=$retail.Replace('value="1.4"','value="0.8"').Replace('value="1"','value="2"')
$list=[Collections.Generic.List[Collections.Generic.KeyValuePair[string,byte[]]]]::new()
$list.Add([Collections.Generic.KeyValuePair[string,byte[]]]::new((Join-Path $root 'handling.meta'),[Text.Encoding]::UTF8.GetBytes($other)))
$rows=[Collections.Generic.List[Collections.Generic.Dictionary[string,object]]]::new()
$node=[GtavxrSuite.Content.XmlMerge]::MergeXml([Text.Encoding]::UTF8.GetBytes($retail),$list,$rows)
[xml]$check=[Text.Encoding]::UTF8.GetString($node.ToXml())
$item=$check.CHandlingDataMgr.HandlingData.Item
if([double]$item.fBrakeForce.value -ne 1.4 -or [double]$item.fCollisionDamageMult.value -ne 2){throw 'Unrelated source changed merge policy.'}
Write-Output 'PASS DriveV OIV import, four mounted handling tables, bike/car physics, unrelated handling merge.'
