param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output,[switch]$VisualV)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $Launcher).Hash -ne '9CA79A8292A032241C1BF5EED37A6E9010AA03530707C37576DA4EB0D1ACB319'){
    throw 'Build against the published PSVR2.9 GTAVXR.exe.'
}
$variant=if($VisualV){'/define:VISUALV'}else{'/define:MVGA'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo $variant /reference:System.Web.Extensions.dll /optimize+ /platform:x64 /target:winexe /warnaserror+ /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll /reference:System.IO.Compression.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\MvgaSetup.cs" "$PSScriptRoot\MvgaLibrary.cs"
if($LASTEXITCODE){throw 'Graphics installer compilation failed.'}
