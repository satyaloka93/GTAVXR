param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
$m=Get-Content -LiteralPath (Join-Path $Package 'release.json') -Raw | ConvertFrom-Json
$delta=Join-Path $Package 'GTAVXR-PSVR2.delta'
if($m.release -ne '1.0.5-psvr2.11' -or $m.port -ne '9A91AB4EF50ADBDA3242EDB9E62E1331E54F3AEC486B6155058E8A1C73AD1904' -or
   (Get-FileHash $delta).Hash -ne $m.delta){throw 'Expected verified PSVR2.11 package.'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /platform:x64 "/out:$Output" "/resource:$delta,GTAVXR-PSVR2.delta" "/resource:$Package\release.json,release.json" "/resource:$PSScriptRoot\Switch-GTAVXR.ps1,Switch-GTAVXR.ps1" "$PSScriptRoot\StandaloneSetup.cs"
if($LASTEXITCODE){throw 'Standalone compilation failed.'}
