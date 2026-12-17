param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output,[switch]$VisualV)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $Launcher).Hash -ne '9A91AB4EF50ADBDA3242EDB9E62E1331E54F3AEC486B6155058E8A1C73AD1904'){
    throw 'Build against the published PSVR2.11 GTAVXR.exe.'
}
$variant=if($VisualV){'/define:VISUALV'}else{'/define:MVGA'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo $variant /reference:System.Web.Extensions.dll /optimize+ /platform:x64 /target:winexe /warnaserror+ /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll /reference:System.IO.Compression.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\MvgaSetup.cs" "$PSScriptRoot\MvgaLibrary.cs"
if($LASTEXITCODE){throw 'Graphics installer compilation failed.'}
