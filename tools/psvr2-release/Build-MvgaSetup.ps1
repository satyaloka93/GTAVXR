param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output,[switch]$VisualV)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $Launcher).Hash -ne '4C8EE2FAFDE7CA37A214690AC1160465C5FAAC266D5C9D234C9309CCBD6DDA28'){
    throw 'Build against the published PSVR2.10 GTAVXR.exe.'
}
$variant=if($VisualV){'/define:VISUALV'}else{'/define:MVGA'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo $variant /reference:System.Web.Extensions.dll /optimize+ /platform:x64 /target:winexe /warnaserror+ /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll /reference:System.IO.Compression.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\MvgaSetup.cs" "$PSScriptRoot\MvgaLibrary.cs"
if($LASTEXITCODE){throw 'Graphics installer compilation failed.'}
