param([Parameter(Mandatory)][string]$Package, [Parameter(Mandatory)][string]$Upstream, [Parameter(Mandatory)][string]$TestRoot, [string]$DevelopmentLauncher, [string]$PreviousPort)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($TestRoot)
if(Test-Path -LiteralPath $root){throw 'Use a fresh test directory.'}
[void][IO.Directory]::CreateDirectory($root)
$exe=Join-Path $root 'GTAVXR.exe'
$backup=Join-Path $root 'GTAVXR.upstream-1.0.5.exe.bak'
$script=Join-Path $Package 'Switch-GTAVXR.ps1'
$release=Get-Content -Raw -LiteralPath (Join-Path $Package 'release.json') | ConvertFrom-Json
function CheckHash($expected){if((Get-FileHash -LiteralPath $exe).Hash -ne $expected){throw 'Unexpected active launcher.'}}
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
$freshLauncher=Join-Path $root 'clean install\GTAVXR.exe'
& $script -Mode Install -Launcher $freshLauncher -UpstreamSource $Upstream
if((Get-FileHash -LiteralPath $freshLauncher).Hash -ne $release.port){throw 'Fresh installation mismatch.'}
& $script -Mode Upstream -Launcher $freshLauncher
if((Get-FileHash -LiteralPath $freshLauncher).Hash -ne $release.upstream){throw 'Fresh installation rollback mismatch.'}
& $script -Mode Install -Launcher $freshLauncher
if((Get-FileHash -LiteralPath $freshLauncher).Hash -ne $release.port){throw 'Automatic reinstall mismatch.'}
Write-Host 'PASS clean install, rollback and automatic reinstall.'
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
$unknown=(Get-FileHash -LiteralPath $exe).Hash
$refused=$false
try {& $script -Launcher $exe -Mode Port} catch {$refused=$true}
if(!$refused){throw 'Unknown launcher was accepted.'}
CheckHash $unknown
Write-Host 'PASS two switch round trips, repeat selections, status, corrupt backup and unknown launcher.'

# The old picker could persist the game executable and reject it on every run.
$pickPackage=Join-Path $root 'launcher selection package'
[void][IO.Directory]::CreateDirectory($pickPackage)
$pickScript=Join-Path $pickPackage 'Switch-GTAVXR.ps1'
Copy-Item -LiteralPath $script -Destination $pickScript
Copy-Item -LiteralPath (Join-Path $Package 'release.json') -Destination $pickPackage
$wrong=Join-Path $pickPackage 'GTAVXR_SourceBaseline.exe'
[IO.File]::WriteAllText($wrong,'game executable fixture')
$wrongHash=(Get-FileHash -LiteralPath $wrong).Hash
$refused=$false
try { & $pickScript -Launcher $wrong -Mode Port }
catch { $refused=$_.Exception.Message -like '*selected the game executable*Target*GTAVXR.exe*' }
if(!$refused -or (Get-FileHash -LiteralPath $wrong).Hash -ne $wrongHash -or
   (Test-Path -LiteralPath (Join-Path $pickPackage '.gtavxr-switch.lock'))){
    throw 'Selecting the game executable did not exit with safe recovery instructions.'
}
[IO.File]::WriteAllText((Join-Path $pickPackage 'launcher-path.local.txt'),$wrong)
[IO.File]::WriteAllText((Join-Path $pickPackage 'GTAVXR.exe'),'unsupported adjacent launcher')
$savedLocalAppData=$env:LOCALAPPDATA
try {
    $env:LOCALAPPDATA=Join-Path $root 'profile fixture'
    $defaultLauncher=Join-Path $env:LOCALAPPDATA 'Programs\GTAVXR\GTAVXR.exe'
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $defaultLauncher))
    Copy-Item -LiteralPath $Upstream -Destination $defaultLauncher
    $status=& $pickScript -Mode Status 6>&1
    if("Launcher: $defaultLauncher" -notin @($status | ForEach-Object { $_.ToString() })){
        throw 'The picker did not skip invalid adjacent and cached paths.'
    }
} finally { $env:LOCALAPPDATA=$savedLocalAppData }
Write-Host 'PASS generated game executable rejection and stale launcher selection recovery.'

$startPort=Join-Path $root 'starting port'
[void][IO.Directory]::CreateDirectory($startPort)
$exe=Join-Path $startPort 'GTAVXR.exe'
Copy-Item -LiteralPath $Upstream -Destination $exe
& $script -Launcher $exe -Mode Port
[IO.File]::Move((Join-Path $startPort 'GTAVXR.upstream-1.0.5.exe.bak'),(Join-Path $root 'fixture-backup'))
& $script -Launcher $exe -Mode Upstream -UpstreamSource $Upstream
CheckHash $release.upstream
& $script -Launcher $exe -Mode Port
CheckHash $release.port
Write-Host 'PASS released port without backup -> upstream -> port.'
if ($PreviousPort) {
    $dir=Join-Path $root 'previous release'
    [void][IO.Directory]::CreateDirectory($dir)
    $exe=Join-Path $dir 'GTAVXR.exe'
    foreach ($first in 'Upstream','Port') {
        Copy-Item -LiteralPath $PreviousPort -Destination $exe -Force
        & $script -Launcher $exe -Mode $first -UpstreamSource $Upstream
        if ($first -eq 'Port') {CheckHash $release.port} else {CheckHash $release.upstream}
        & $script -Launcher $exe -Mode Port
        CheckHash $release.port
        & $script -Launcher $exe -Mode Upstream
        CheckHash $release.upstream
        [IO.File]::Delete((Join-Path $dir 'GTAVXR.upstream-1.0.5.exe.bak'))
    }
    Write-Host 'PASS previous public port can upgrade or restore first, including without a backup.'
}
if ($DevelopmentLauncher) {
    $dir=Join-Path $root 'starting development'
    [void][IO.Directory]::CreateDirectory($dir)
    $exe=Join-Path $dir 'GTAVXR.exe'
    Copy-Item -LiteralPath $DevelopmentLauncher -Destination $exe
    $development=(Get-FileHash -LiteralPath $exe).Hash
    $refused=$false
    try { & $script -Launcher $exe -Mode Upstream -UpstreamSource $DevelopmentLauncher } catch { $refused=$true }
    if (!$refused) {throw 'Invalid upstream source accepted.'}
    CheckHash $development
    & $script -Launcher $exe -Mode Upstream -UpstreamSource $Upstream
    CheckHash $release.upstream
    if ((Get-FileHash -LiteralPath (Join-Path $dir 'GTAVXR.development-11B04AB4.exe.bak')).Hash -ne $development) {throw 'Original development copy was lost.'}
    & $script -Launcher $exe -Mode Port
    CheckHash $release.port
    & $script -Launcher $exe -Mode Upstream
    CheckHash $release.upstream
    Write-Host 'PASS development -> upstream -> port -> upstream, verified backup and wrong-source refusal.'
}
