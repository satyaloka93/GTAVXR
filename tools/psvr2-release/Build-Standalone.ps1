param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
$m=Get-Content -LiteralPath (Join-Path $Package 'release.json') -Raw | ConvertFrom-Json
$delta=Join-Path $Package 'GTAVXR-PSVR2.delta'
if($m.release -ne '1.0.5-psvr2.8' -or $m.port -ne '0886078639FFA927A8BE4EC895A09485724D1C03B533A865ABFFCBC14EED4DDF' -or
   (Get-FileHash $delta).Hash -ne $m.delta){throw 'Expected verified PSVR2.8 package.'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /platform:x64 "/out:$Output" "/resource:$delta,GTAVXR-PSVR2.delta" "/resource:$Package\release.json,release.json" "/resource:$PSScriptRoot\Switch-GTAVXR.ps1,Switch-GTAVXR.ps1" "$PSScriptRoot\StandaloneSetup.cs"
if($LASTEXITCODE){throw 'Standalone compilation failed.'}
