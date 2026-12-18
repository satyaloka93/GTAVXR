# The installed version manifest and matching base files are read only. Use a fresh isolated profile.
param([Parameter(Mandatory)][string]$Setup,[Parameter(Mandatory)][string]$Launcher,
      [Parameter(Mandatory)][string]$SourceLibrary,[Parameter(Mandatory)][string]$Zip,
      [Parameter(Mandatory)][string]$Fresh,[string]$PreviousZip,[ValidateSet(31,55)][int]$Expected=55)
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
$inputs=(Get-Content -Raw -LiteralPath "$target\$version"|ConvertFrom-Json).files|Where-Object { $_.path -like 'common/shaders/win32_50/*147_*.fxc' -or $_.path -eq 'GTAVXR_SourceBaseline.exe' }
foreach($f in $inputs){
    $rel='blobs\'+$f.sha256.Substring(0,2)+'\'+$f.sha256
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName("$target\$rel"))
    [IO.File]::Copy("$SourceLibrary\$rel","$target\$rel")
}
foreach($id in 'trial','untouched'){
    Write-Record "$target\profiles\$id\profile.json" @{schema='gtavxr-suite2-profile-v1';id=$id;name="Profile $id";mods=@('existing','mvga-2-65-vr','visualv-1-630-vr');version='gtavxr-1-0-5';user=@()}
}
$other="$target\profiles\untouched\profile.json"
$original=(Get-FileHash -LiteralPath $other).Hash
$card="$target\mods\visualv-1-630-original.json"
$trial="$target\profiles\trial\profile.json"
function Verify-Selection($expected) {
    $actual=(Get-Content -Raw -LiteralPath $trial|ConvertFrom-Json).mods -join ','
    if($actual -ne $expected -or (Get-FileHash -LiteralPath $other).Hash -ne $original){throw "Unexpected profile change $actual"}
}
$bad="$Fresh\wrong.zip"
[IO.File]::WriteAllText($bad,'invalid')
Test-Command @('--status')
Test-Command @('--install','--zip',$bad) $true
Test-Command @('--install','--zip',$Zip,'--profile','absent') $true
Verify-Selection 'existing,mvga-2-65-vr,visualv-1-630-vr'
if(Test-Path -LiteralPath $card){throw 'Imported unsupported archive'}
if($PreviousZip){
    Test-Command @('--install','--zip',$PreviousZip)
    if((Get-Content -Raw -LiteralPath $card|ConvertFrom-Json).files.Count -ne 31){throw 'Expected original card'}
    $before=(Get-FileHash -LiteralPath $card).Hash
    Test-Command @('--install','--zip',$bad) $true
    if((Get-FileHash -LiteralPath $card).Hash -ne $before){throw 'Rejected upgrade changed card'}
}
Test-Command @('--install','--zip',$Zip)
Verify-Selection 'existing,visualv-1-630-original'
$files=(Get-Content -Raw -LiteralPath $card|ConvertFrom-Json).files
if($files.Count -ne $Expected){throw 'Incomplete import'}
foreach($f in $files){
    $file="$target\blobs\"+$f.sha256.Substring(0,2)+'\'+$f.sha256
    if((Get-FileHash -LiteralPath $file).Hash -ne $f.sha256){throw "Bad stored file $($f.path)"}
}
Test-Command @('--install')
Test-Command @('--restore')
Test-Command @('--restore')
Verify-Selection 'existing'
Test-Command @('--install')
Verify-Selection 'existing,visualv-1-630-original'
if((Get-Content -Raw -LiteralPath $card|ConvertFrom-Json).files.Count -ne $Expected){throw 'Re-enable changed pack'}
Write-Output "PASS $Zip, $Expected files verified, repeat, disable, re-enable, other profile unchanged"
