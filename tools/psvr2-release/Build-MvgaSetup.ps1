param([Parameter(Mandatory)][string]$Launcher,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $Launcher).Hash -ne '0886078639FFA927A8BE4EC895A09485724D1C03B533A865ABFFCBC14EED4DDF'){
    throw 'Build against the published PSVR2.8 GTAVXR.exe.'
}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /platform:x64 /target:winexe /warnaserror+ /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll /reference:System.IO.Compression.dll "/reference:$Launcher" "/out:$Output" "$PSScriptRoot\MvgaSetup.cs" "$PSScriptRoot\MvgaLibrary.cs"
if($LASTEXITCODE){throw 'MVGA installer compilation failed.'}
