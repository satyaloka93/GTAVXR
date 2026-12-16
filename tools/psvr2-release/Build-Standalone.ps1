param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
$m=Get-Content -LiteralPath (Join-Path $Package 'release.json') -Raw | ConvertFrom-Json
$delta=Join-Path $Package 'GTAVXR-PSVR2.delta'
if($m.release -ne '1.0.5-psvr2.10' -or $m.port -ne '4C8EE2FAFDE7CA37A214690AC1160465C5FAAC266D5C9D234C9309CCBD6DDA28' -or
   (Get-FileHash $delta).Hash -ne $m.delta){throw 'Expected verified PSVR2.10 package.'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /platform:x64 "/out:$Output" "/resource:$delta,GTAVXR-PSVR2.delta" "/resource:$Package\release.json,release.json" "/resource:$PSScriptRoot\Switch-GTAVXR.ps1,Switch-GTAVXR.ps1" "$PSScriptRoot\StandaloneSetup.cs"
if($LASTEXITCODE){throw 'Standalone compilation failed.'}
