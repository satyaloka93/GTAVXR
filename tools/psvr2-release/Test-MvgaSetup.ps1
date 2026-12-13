# The installed version manifest and five base shaders are read only. Use a fresh isolated profile.
param([Parameter(Mandatory)][string]$Setup,[Parameter(Mandatory)][string]$Launcher,
      [Parameter(Mandatory)][string]$SourceLibrary,[Parameter(Mandatory)][string]$Zip,
      [Parameter(Mandatory)][string]$Fresh)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Fresh){throw 'Select a new test folder'}
$target=Join-Path $Fresh 'Moved Suite [test]'
$version='versions\gtavxr-1-0-5.json'
function Write-Record($file,$record){
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
    [IO.File]::WriteAllText($file,($record|ConvertTo-Json -Depth 10),[Text.UTF8Encoding]::new($false))
}
function Test-Command([string[]]$Options,[bool]$MustFail=$false){
    $result=& $Setup --launcher $Launcher --library $target @Options | Out-String
    if(($LASTEXITCODE -ne 0) -ne $MustFail){throw "Unexpected result $LASTEXITCODE $Options $result"}
    if(!$MustFail){Write-Host $result.Trim()}
}
$settings=Get-Content -LiteralPath (Join-Path $SourceLibrary 'settings.json') -Raw|ConvertFrom-Json
Write-Record "$target\settings.json" @{schema='gtavxr-suite2-settings-v1';game_dir=$settings.game_dir;selected_profile='trial';first_run_done=$true}
[void][IO.Directory]::CreateDirectory("$target\versions")
[IO.File]::Copy("$SourceLibrary\$version","$target\$version")
$inputs=(Get-Content -Raw -LiteralPath "$target\$version"|ConvertFrom-Json).files|Where-Object path -like 'common/shaders/win32_50/*147_*.fxc'
foreach($f in $inputs){
    $rel='blobs\'+$f.sha256.Substring(0,2)+'\'+$f.sha256
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName("$target\$rel"))
    [IO.File]::Copy("$SourceLibrary\$rel","$target\$rel")
}
foreach($id in 'trial','untouched'){
    Write-Record "$target\profiles\$id\profile.json" @{schema='gtavxr-suite2-profile-v1';id=$id;name="Profile $id";mods=@('existing');version='gtavxr-1-0-5';user=@()}
}
$other="$target\profiles\untouched\profile.json"
$original=(Get-FileHash -LiteralPath $other).Hash
$idx="$target\mvga-graphics-v1.json"
$card="$target\mods\mvga-2-65-vr.json"
$bad="$Fresh\wrong.zip"
[IO.File]::WriteAllText($bad,'wrong archive')
Test-Command @('--status')
Test-Command @('--install','--zip',$bad) $true
Test-Command @('--install','--zip',$Zip,'--profile','absent') $true
if((Test-Path -LiteralPath $idx) -or (Test-Path -LiteralPath $card)){throw 'Failed validation changed install'}
Test-Command @('--install','--zip',$Zip)
$files=(Get-Content -Raw -LiteralPath $card|ConvertFrom-Json).files
if($files.Count -ne 31){throw 'Incomplete import'}
$initial=(Get-FileHash -LiteralPath $idx).Hash
$refs=Get-Content -Raw -LiteralPath $idx|ConvertFrom-Json
if(($refs.bytes -join ',') -ne '628,43930,411818'){throw 'Invalid native lengths'}
foreach($f in @($files)+@($refs)){
    $file="$target\blobs\"+$f.sha256.Substring(0,2)+'\'+$f.sha256
    if((Get-FileHash -LiteralPath $file).Hash -ne $f.sha256){throw "Bad stored file $($f.path)"}
}
$refs|Format-Table path,sha256 -AutoSize|Out-String -Width 180|Write-Host
Test-Command @('--install')
if((Get-FileHash -LiteralPath $idx).Hash -ne $initial){throw 'Repeat changed output'}
Test-Command @('--restore')
Test-Command @('--restore')
if((Test-Path -LiteralPath $idx) -or !(Test-Path -LiteralPath $card)){throw 'Invalid rollback'}
$p=Get-Content -Raw -LiteralPath "$target\profiles\trial\profile.json"|ConvertFrom-Json
if(($p.mods -join ',') -ne 'existing,mvga-2-65-vr' -or (Get-FileHash -LiteralPath $other).Hash -ne $original){throw 'Profile changed unexpectedly'}
Test-Command @('--install')
if((Get-FileHash -LiteralPath $idx).Hash -ne $initial){throw 'Restore and reapply mismatch'}
Write-Output 'PASS: wrong ZIP and profile rejected, 31 imports, three overlays, repeat, rollback, reapply, other profile unchanged'
