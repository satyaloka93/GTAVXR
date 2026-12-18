param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output,[switch]$VisualV)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $Launcher).Hash -ne 'AB114A405E9882E60EF725BCC01B656374D4E24ABF310A04179D2CC4F4C7B255'){
    throw 'Build against the published PSVR2.12 GTAVXR.exe.'
}
$variant=if($VisualV){'/define:VISUALV'}else{'/define:MVGA'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo $variant /reference:System.Web.Extensions.dll /optimize+ /platform:x64 /target:winexe /warnaserror+ /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll /reference:System.IO.Compression.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\MvgaSetup.cs" "$PSScriptRoot\MvgaLibrary.cs"
if($LASTEXITCODE){throw 'Graphics installer compilation failed.'}
