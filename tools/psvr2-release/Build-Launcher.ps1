# Build from the official launcher so its licensed retail content reader and original payload stay local.
param([Parameter(Mandatory)][string]$Upstream, [Parameter(Mandatory)][string]$Bridge,
      [Parameter(Mandatory)][string]$Trainer, [Parameter(Mandatory)][string]$Rider,
      [Parameter(Mandatory)][string]$Output,
      [string]$Ildasm="${env:ProgramFiles(x86)}\Microsoft SDKs\Windows\v10.0A\bin\NETFX 4.8 Tools\x64\ildasm.exe")
$ErrorActionPreference='Stop'
$framework="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
$root=(Resolve-Path "$PSScriptRoot\..\..").ProviderPath
$stock=(Resolve-Path -LiteralPath $Upstream).ProviderPath
if((Get-FileHash -LiteralPath $stock).Hash -ne '83469B72C10F2D35F9F6025C4E31C75AE7632E413165B46343749DE5A31FFF7C'){throw 'Expected upstream 1.0.5.'}
if(Test-Path -LiteralPath $Output){throw 'Choose a fresh output folder.'}
$lab=[IO.Directory]::CreateDirectory($Output).FullName
$payload=@{'gtavxr_native_openxr.dll'=$Bridge;'gtavxr_trainer.dll'=$Trainer;'GtavxrPsvr2Crouch.dll'=$Rider}
foreach($name in $payload.Keys){Copy-Item -LiteralPath $payload[$name] -Destination (Join-Path $lab "GtavxrSuite.Psvr2.$name")}
Push-Location $lab
try{
    & $Ildasm $stock /utf8 /nobar "/out:$lab\stock.il"
    if($LASTEXITCODE){throw 'Could not read upstream resources.'}
    & "$framework\csc.exe" /nologo /target:library /optimize+ /reference:System.IO.Compression.dll /reference:System.IO.Compression.FileSystem.dll "/reference:$stock" "/out:$lab\helper.dll" "$root\code\suite\src\Engine\Psvr2Release.cs" "$root\code\suite\src\Content\DriveV75.cs" "$root\code\suite\src\Engine\MgReceiverContent.cs"
    if($LASTEXITCODE){throw 'Suite helper compilation failed.'}
    & $Ildasm "$lab\helper.dll" /utf8 /nobar "/out:$lab\helper.il"
    if($LASTEXITCODE){throw 'Could not read the fork helper.'}
    & python "$PSScriptRoot\assemble-overlay.py" $lab
    if($LASTEXITCODE){throw 'The source overlay did not match upstream.'}
    & "$framework\ilasm.exe" /nologo /quiet /x64 /PE64 /exe /resource:stock.res /output:GTAVXR.exe port.il
    if($LASTEXITCODE){throw 'Launcher assembly failed.'}
    & (Join-Path (Split-Path $Ildasm) 'PEVerify.exe') "$lab\GTAVXR.exe" /nologo
    if($LASTEXITCODE){throw 'Launcher verification failed.'}
} finally { Pop-Location }
& "$PSScriptRoot\New-LauncherDelta.ps1" -Upstream $stock -Port "$lab\GTAVXR.exe" -OutputDir "$lab\package"
Copy-Item -Path "$PSScriptRoot\Switch-GTAVXR.bat","$PSScriptRoot\Install-GTAVXR.bat" -Destination "$lab\package"

& "$PSScriptRoot\New-PortableSwitcher.ps1" -Package "$lab\package"
