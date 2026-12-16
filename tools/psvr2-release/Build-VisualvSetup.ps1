param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
# Builds the VisualV native-card tool against a GTAVXR.exe that carries the native graphics recipe (PSVR2.9 or a compatible local build).
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /platform:x64 /target:exe /warnaserror+ /reference:System.Web.Extensions.dll /reference:System.IO.Compression.dll /reference:System.IO.Compression.FileSystem.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\VisualvSetup.cs"
if($LASTEXITCODE){throw 'VisualV setup compilation failed.'}
