param([Parameter(Mandatory)][string]$Package, [Parameter(Mandatory)][string]$Upstream, [Parameter(Mandatory)][string]$TestRoot)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($TestRoot)
if(Test-Path -LiteralPath $root){throw 'Use a fresh test directory.'}
[void][IO.Directory]::CreateDirectory($root)
$exe=Join-Path $root 'GTAVXR.exe'
$backup=Join-Path $root 'GTAVXR.upstream-1.0.5.exe.bak'
$script=Join-Path $Package 'Switch-GTAVXR.ps1'
$release=Get-Content -Raw (Join-Path $Package 'release.json') | ConvertFrom-Json
function CheckHash($expected){if((Get-FileHash $exe).Hash -ne $expected){throw 'Unexpected active launcher.'}}
Copy-Item -LiteralPath $Upstream -Destination $exe
foreach($mode in @('Port','Port','Status','Upstream','Upstream','Port')){
    & $script -Launcher $exe -Mode $mode
    if($mode -eq 'Upstream'){CheckHash $release.upstream}else{CheckHash $release.port}
}
$compiler="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$harness=Join-Path $root 'Test-PortSession.exe'
& $compiler /nologo /platform:x64 "/reference:$exe" /reference:System.IO.Compression.dll /reference:System.IO.Compression.FileSystem.dll "/out:$harness" (Join-Path $PSScriptRoot 'Test-PortSession.cs')
if($LASTEXITCODE){throw 'Test harness compilation failed.'}
& $harness (Join-Path $root 'test world')
if($LASTEXITCODE){throw 'Port session checks failed.'}
$goodBackup=$backup+'.saved'
[IO.File]::Move($backup,$goodBackup)
[IO.File]::WriteAllText($backup,'unexpected')
$refused=$false
try {& $script -Launcher $exe -Mode Upstream} catch {$refused=$true}
if(!$refused){throw 'Corrupt backup was accepted.'}
CheckHash $release.port
[IO.File]::Delete($backup)
[IO.File]::Move($goodBackup,$backup)
& $script -Launcher $exe -Mode Upstream
CheckHash $release.upstream
[IO.File]::WriteAllText($exe,'unknown build')
$unknown=(Get-FileHash $exe).Hash
$refused=$false
try {& $script -Launcher $exe -Mode Port} catch {$refused=$true}
if(!$refused){throw 'Unknown launcher was accepted.'}
CheckHash $unknown
Write-Host 'PASS two switch round trips, repeat selections, status, corrupt backup and unknown launcher.'
